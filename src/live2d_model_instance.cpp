#include "live2d_model_instance.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/animation_library.hpp>
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/audio_server.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_method_pointer.h"
#include "scene/animation/animation_player.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/texture.h"
#include "servers/audio/audio_stream.h"
#include "servers/audio_server.h"
#endif

#include "live2d_expression.h"
#include "live2d_motion.h"

#include <CubismModelSettingJson.hpp>
#include <Math/CubismModelMatrix.hpp>

namespace {

String _get_rel_dir(const char *p_cstr) {
	if (!p_cstr || p_cstr[0] == '\0') {
		return String();
	}
	String s = String::utf8(p_cstr);
	s = s.replace("\\", "/");
	while (s.begins_with("../")) {
		s = s.substr(3);
	}
	if (s.begins_with("./")) {
		s = s.substr(2);
	}
	return s;
}

bool _part_id_in_pose_group(const Vector<PackedStringArray> &p_pose_groups, const String &p_part_id, int32_t *r_group_index = nullptr, int32_t *r_member_index = nullptr) {
	for (int32_t gi = 0; gi < p_pose_groups.size(); ++gi) {
		const PackedStringArray &g = p_pose_groups[gi];
		for (int32_t mi = 0; mi < g.size(); ++mi) {
			if (g[mi] == p_part_id) {
				if (r_group_index) {
					*r_group_index = gi;
				}
				if (r_member_index) {
					*r_member_index = mi;
				}
				return true;
			}
		}
	}
	return false;
}
} //namespace

void Live2DModelInstance::_update_model_properties() {
	parameter_ids.clear();
	part_ids.clear();

	if (!user_model || !user_model->is_initialized()) {
		notify_property_list_changed();
		return;
	}

	user_model->get_model_parameter_ids(parameter_ids);
	user_model->get_model_part_ids(part_ids);

	notify_property_list_changed();
}

void Live2DModelInstance::_ensure_model_setup() {
	if (!model_setup_pending) {
		return;
	}

	ERR_FAIL_COND(!user_model);

	user_model->load_setting_json(model_entry_path);

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	if (!setting) {
		ERR_PRINT(vformat("[GDLive2D] Failed to load model setting: %s", model_entry_path));
		return;
	}

	const String model_dir = model_entry_path.get_base_dir();

	_setup_moc_file(model_dir);
	ERR_FAIL_COND(!moc_file.is_valid());

	_setup_textures(model_dir);
	ERR_FAIL_COND(textures.is_empty());

	user_model->setup_model(model_dir, moc_file->get_data());
	if (!user_model->is_initialized()) {
		ERR_PRINT(vformat("[GDLive2D] Failed to initialize model: %s", model_entry_path));
		return;
	}

	_apply_model_settings();

	_setup_motion_sounds(model_dir);

	_setup_pose_groups(model_dir);

	_update_model_properties();

	_create_renderer();

	model_setup_pending = false;
}

void Live2DModelInstance::_setup_pose_groups(const String &p_model_dir) {
	pose_groups.clear();

	if (!user_model) {
		return;
	}

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	if (!setting) {
		return;
	}

	const String pose_file = String::utf8(setting->GetPoseFileName());
	if (pose_file.is_empty()) {
		return;
	}

	const String pose_content = FileAccess::get_file_as_string(p_model_dir.path_join(pose_file));
	if (pose_content.is_empty()) {
		return;
	}

	const Variant parsed = JSON::parse_string(pose_content);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return;
	}
	const Dictionary pose_dict = parsed;

	const Array groups = pose_dict.get("Groups", Array());
	for (int32_t gi = 0; gi < groups.size(); ++gi) {
		if (groups[gi].get_type() != Variant::ARRAY) {
			continue;
		}
		const Array group = groups[gi];
		if (group.size() < 2) {
			continue;
		}
		PackedStringArray linked_parts;
		for (int32_t pi = 0; pi < group.size(); ++pi) {
			if (group[pi].get_type() != Variant::DICTIONARY) {
				continue;
			}
			const Dictionary part = group[pi];
			const String part_id = part.get("Id", "");
			if (!part_id.is_empty()) {
				linked_parts.push_back(part_id);
			}
		}
		if (linked_parts.size() < 2) {
			continue;
		}
		pose_groups.push_back(linked_parts);
	}
}

void Live2DModelInstance::_setup_motion_sounds(const String &p_model_dir) {
	motion_sounds.clear();

	if (!user_model) {
		return;
	}

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	if (!setting) {
		return;
	}

	for (Csm::csmInt32 i = 0; i < setting->GetMotionGroupCount(); ++i) {
		const Csm::csmChar *group = setting->GetMotionGroupName(i);
		const String group_name = String::utf8(group);
		for (Csm::csmInt32 j = 0; j < setting->GetMotionCount(group); ++j) {
			const String sound_file = String::utf8(setting->GetMotionSoundFileName(group, j));
			if (sound_file.is_empty()) {
				continue;
			}

			const String sound_path = p_model_dir.path_join(sound_file);

#ifdef GDEXTENSION
			Ref<Resource> res = ResourceLoader::get_singleton()->load(sound_path, "AudioStream");
#elif defined(GODOT_MODULE)
			Ref<Resource> res = ResourceLoader::load(sound_path, "AudioStream");
#endif

			const Ref<AudioStream> sound = res;
			if (sound.is_null()) {
				ERR_PRINT(String("[GDLive2D] Failed to load sound file: ") + sound_path);
				continue;
			}

			motion_sounds[vformat("%s_%d", group_name, j)] = sound;
		}
	}
}

void Live2DModelInstance::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PROCESS: {
			ERR_BREAK(!user_model);

			if (!user_model->is_initialized()) {
				break;
			}

			_sync_viewport_configs();

			const float delta = get_process_delta_time();
			const bool motion_updated = animation_player != nullptr && animation_player->is_playing();
			_update_model_lip_sync();
			user_model->update_model_parameters(delta, motion_updated);

			user_model->update_model_state();

			user_model->update_masks();

			queue_redraw();
		} break;

		case NOTIFICATION_DRAW: {
			ERR_BREAK(!user_model);

			if (!user_model->is_initialized()) {
				break;
			}

			Csm::CubismMatrix44 projection;
			_update_projection(projection);
			user_model->set_mvp_matrix(projection);

			user_model->pre_draw();
			user_model->draw();

			if (user_model->is_blend_mode_enabled()) {
				Transform2D local_to_viewport = get_local_to_viewport();
				Rect2 viewport_visible_rect;
				if (is_part_of_edited_scene()) {
					viewport_visible_rect = get_viewport()->get_visible_rect();
				} else {
					viewport_visible_rect = get_viewport_transform().xform(get_viewport()->get_visible_rect());
				}

				user_model->post_draw(local_to_viewport, viewport_visible_rect, get_viewport()->get_viewport_rid());
			}

#if defined(DEBUG_ENABLED) && defined(GDEXTENSION)
			_update_bounds_mesh();
#endif
		} break;

		case NOTIFICATION_ENTER_TREE: {
			_ensure_model_setup();
			_sync_mask_viewport_enabled();

			if (!animation_player && !model_entry_path.is_empty()) {
				animation_player = _find_animation_player();
				if (!animation_player) {
					_update_animation_player(model_entry_path.get_base_dir());
				}
			}
			_update_voice_player();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_stop_motion_sound();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_sync_mask_viewport_enabled();
		} break;

		default:
			break;
	}
}

void Live2DModelInstance::_bind_methods() {
	// HACK: EditorProperty::update_editor_property_status() looks it up by name to display the warning.
	ClassDB::bind_method(D_METHOD("_get_property_warning", "name"), &Live2DModelInstance::_get_property_warning);

	ClassDB::bind_method(D_METHOD("set_model_entry", "model_entry"), &Live2DModelInstance::set_model_entry);
	ClassDB::bind_method(D_METHOD("get_model_entry"), &Live2DModelInstance::get_model_entry);

	ClassDB::bind_method(D_METHOD("set_model_settings", "model_settings"), &Live2DModelInstance::set_model_settings);
	ClassDB::bind_method(D_METHOD("get_model_settings"), &Live2DModelInstance::get_model_settings);

	ClassDB::bind_method(D_METHOD("get_moc_file"), &Live2DModelInstance::get_moc_file);
	ClassDB::bind_method(D_METHOD("get_textures"), &Live2DModelInstance::get_textures);

	ClassDB::bind_method(D_METHOD("set_mask_size", "size"), &Live2DModelInstance::set_mask_size);
	ClassDB::bind_method(D_METHOD("get_mask_size"), &Live2DModelInstance::get_mask_size);

	ClassDB::bind_method(D_METHOD("set_drag_position", "position"), &Live2DModelInstance::set_drag_position);
	ClassDB::bind_method(D_METHOD("get_drag_position"), &Live2DModelInstance::get_drag_position);

	ClassDB::bind_method(D_METHOD("hit_test", "hit_area_name", "local_position"), &Live2DModelInstance::hit_test);

	ClassDB::bind_method(D_METHOD("set_lip_sync_value", "value"), &Live2DModelInstance::set_lip_sync_value);
	ClassDB::bind_method(D_METHOD("get_lip_sync_value"), &Live2DModelInstance::get_lip_sync_value);

	ClassDB::bind_method(D_METHOD("set_lip_sync_weight", "weight"), &Live2DModelInstance::set_lip_sync_weight);
	ClassDB::bind_method(D_METHOD("get_lip_sync_weight"), &Live2DModelInstance::get_lip_sync_weight);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "model_entry", PROPERTY_HINT_FILE_PATH, "*.model3.json"), "set_model_entry", "get_model_entry");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "model_settings", PROPERTY_HINT_RESOURCE_TYPE, "Live2DModelSettings"), "set_model_settings", "get_model_settings");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "mask_size", PROPERTY_HINT_NONE, "suffix:px"), "set_mask_size", "get_mask_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "drag_position", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_drag_position", "get_drag_position");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "moc_file", PROPERTY_HINT_RESOURCE_TYPE, "Live2DMocFile", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "", "get_moc_file");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "textures", PROPERTY_HINT_ARRAY_TYPE, "Texture2D", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "", "get_textures");

	ADD_GROUP("Debug", "debug_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "debug_lip_sync_value", PROPERTY_HINT_RANGE, "0,1,0.01", PROPERTY_USAGE_EDITOR), "set_lip_sync_value", "get_lip_sync_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "debug_lip_sync_weight", PROPERTY_HINT_RANGE, "0,1,0.01", PROPERTY_USAGE_EDITOR), "set_lip_sync_weight", "get_lip_sync_weight");
}

void Live2DModelInstance::_setup_moc_file(const String &p_model_dir) {
	ERR_FAIL_COND(!user_model);

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	ERR_FAIL_COND(!setting);

	const String moc_path = p_model_dir.path_join(setting->GetModelFileName());

#ifdef GDEXTENSION
	Ref<Resource> res = ResourceLoader::get_singleton()->load(moc_path, "Live2DMocFile");
#elif defined(GODOT_MODULE)
	Ref<Resource> res = ResourceLoader::load(moc_path, "Live2DMocFile");
#endif

	moc_file = res;
	if (moc_file.is_null()) {
		ERR_PRINT(String("[GDLive2D] Failed to load moc file: ") + moc_path);
		return;
	}
}

void Live2DModelInstance::_setup_textures(const String &p_model_dir) {
	ERR_FAIL_COND(!user_model);

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	ERR_FAIL_COND(!setting);

	const int32_t tex_count = setting->GetTextureCount();
	ERR_FAIL_COND(tex_count <= 0);

	textures.clear();

	for (int32_t i = 0; i < tex_count; ++i) {
		const String rel = _get_rel_dir(setting->GetTextureFileName(i));
		const String tex_path = rel.is_empty() ? String() : p_model_dir.path_join(rel);

#ifdef GDEXTENSION
		Ref<Resource> res = ResourceLoader::get_singleton()->load(tex_path, "Texture2D");
#elif defined(GODOT_MODULE)
		Ref<Resource> res = ResourceLoader::load(tex_path, "Texture2D");
#endif

		const Ref<Texture2D> tex = res;
		if (tex.is_null()) {
			ERR_PRINT("[GDLive2D] Failed to load texture: " + tex_path);
			continue;
		}

		textures.push_back(tex);
	}
}

AnimationPlayer *Live2DModelInstance::_find_animation_player() const {
	const int32_t child_count = get_child_count();
	for (int32_t i = 0; i < child_count; ++i) {
		AnimationPlayer *player = Object::cast_to<AnimationPlayer>(get_child(i));
		if (player) {
			return player;
		}
	}
	return nullptr;
}

void Live2DModelInstance::_update_animation_player(const String &p_model_dir) {
	ERR_FAIL_COND(!user_model);

	animation_player = _find_animation_player();
	if (!animation_player) {
		animation_player = memnew(AnimationPlayer);
		animation_player->set_name("AnimationPlayer");
		add_child(animation_player);
		Node *owner = get_owner();
		if (!owner) {
			owner = this;
		}
		if (is_inside_tree()) {
			SceneTree *tree = get_tree();
			if (tree) {
				Node *edited_scene_root = tree->get_edited_scene_root();
				if (edited_scene_root && (edited_scene_root == this || edited_scene_root->is_ancestor_of(this))) {
					owner = edited_scene_root;
				}
			}
		}
		animation_player->set_owner(owner);
	}
	ERR_FAIL_COND(!animation_player);

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	ERR_FAIL_COND(!setting);

	Ref<AnimationLibrary> library;
	library.instantiate();

	for (Csm::csmInt32 i = 0; i < setting->GetMotionGroupCount(); ++i) {
		const Csm::csmChar *group = setting->GetMotionGroupName(i);
		const String group_name = String::utf8(group);
		for (Csm::csmInt32 j = 0; j < setting->GetMotionCount(group); ++j) {
			const String motion_path = p_model_dir.path_join(String::utf8(setting->GetMotionFileName(group, j)));
			const String animation_name = vformat("%s_%d", group_name, j);

#ifdef GDEXTENSION
			Ref<Resource> res = ResourceLoader::get_singleton()->load(motion_path, "Live2DMotion");
#elif defined(GODOT_MODULE)
			Ref<Resource> res = ResourceLoader::load(motion_path, "Live2DMotion");
#endif

			Ref<Live2DMotion> motion = res;
			if (motion.is_null()) {
				ERR_PRINT(String("[GDLive2D] Failed to load motion file: ") + motion_path);
				continue;
			}

			library->add_animation(animation_name, motion);
		}
	}

	for (Csm::csmInt32 i = 0; i < setting->GetExpressionCount(); ++i) {
		const String expression_path = p_model_dir.path_join(String::utf8(setting->GetExpressionFileName(i)));
		const String expression_name = String::utf8(setting->GetExpressionName(i));
		const String animation_name = expression_name;

#ifdef GDEXTENSION
		Ref<Resource> res = ResourceLoader::get_singleton()->load(expression_path, "Live2DExpression");
#elif defined(GODOT_MODULE)
		Ref<Resource> res = ResourceLoader::load(expression_path, "Live2DExpression");
#endif

		Ref<Live2DExpression> expression = res;
		if (expression.is_null()) {
			ERR_PRINT(String("[GDLive2D] Failed to load expression file: ") + expression_path);
			continue;
		}

		library->add_animation(animation_name, expression);
	}

	if (animation_player->has_animation_library(StringName())) {
		animation_player->remove_animation_library(StringName());
	}

	animation_player->add_animation_library(StringName(), library);
	bool was_active = animation_player->is_active();
	animation_player->set_active(was_active);
	// HACK: Clear the stale autoplay name of the replaced library; setting it while the player is in the scene warns but still applies.
	animation_player->set_autoplay(String());
}

AudioStreamPlayer *Live2DModelInstance::_find_voice_player() const {
	const int32_t child_count = get_child_count();
	for (int32_t i = 0; i < child_count; ++i) {
		AudioStreamPlayer *player = Object::cast_to<AudioStreamPlayer>(get_child(i));
		if (player) {
			return player;
		}
	}
	return nullptr;
}

void Live2DModelInstance::_update_voice_player() {
	voice_player = _find_voice_player();
	if (voice_player) {
		return;
	}

	if (!animation_player) {
		return;
	}
	// Reuse the AnimationPlayer owner so both nodes belong to the same scene.
	Node *owner = animation_player->get_owner();

	voice_player = memnew(AudioStreamPlayer);
	voice_player->set_name("VoicePlayer");
	add_child(voice_player);

	if (owner) {
		voice_player->set_owner(owner);
	}
}

void Live2DModelInstance::_play_motion_sound(const StringName &p_animation_name) {
	const Ref<AudioStream> *sound = motion_sounds.getptr(p_animation_name);
	if (!sound || sound->is_null() || !voice_player) {
		return;
	}

	voice_player->set_stream(*sound);
	voice_player->play();
}

void Live2DModelInstance::_stop_motion_sound() {
	if (voice_player) {
		voice_player->stop();
	}
}

void Live2DModelInstance::_update_model_lip_sync() {
	ERR_FAIL_COND(!user_model);

	const bool driving = voice_player && voice_player->is_playing();
	const Ref<AudioStream> playing = driving ? voice_player->get_stream() : Ref<AudioStream>();

	double time = 0.0;
	if (playing.is_valid()) {
		AudioServer *server = AudioServer::get_singleton();
		time = voice_player->get_playback_position() + server->get_time_since_last_mix() - server->get_output_latency();
		time = time > 0.0 ? time : 0.0;
	}

	float rms = 0.0f;
	switch (lip_sync_meter.update(playing, time, rms)) {
		case PlaybackRmsMeter::CLEARED:
			user_model->set_model_lip_sync_value(0.0f);
			break;
		case PlaybackRmsMeter::MEASURED:
			user_model->set_model_lip_sync_value(rms);
			break;
		case PlaybackRmsMeter::IDLE:
			break;
	}
}

Size2 Live2DModelInstance::_get_screen_size() const {
	if (is_part_of_edited_scene() || !is_inside_tree()) {
#ifdef GDEXTENSION
		return Size2(ProjectSettings::get_singleton()->get_setting_with_override("display/window/size/viewport_width"), ProjectSettings::get_singleton()->get_setting_with_override("display/window/size/viewport_height"));
#elif defined(GODOT_MODULE)
		return Size2(GLOBAL_GET_CACHED(real_t, "display/window/size/viewport_width"), GLOBAL_GET_CACHED(real_t, "display/window/size/viewport_height"));
#endif
	}
	return get_viewport_rect().size;
}

void Live2DModelInstance::_update_projection(Csm::CubismMatrix44 &r_projection) {
	ERR_FAIL_COND(!user_model);

	const Live2DUserModel::CanvasInfo canvas_info = user_model->get_model_canvas_info();
	const Vector2 screen_size = _get_screen_size();

	float model_scale = 1.0f;

	if (!screen_size.is_zero_approx()) {
		float canvas_width = canvas_info.width();
		float canvas_height = canvas_info.height();
		if (!Math::is_zero_approx(canvas_width) && !Math::is_zero_approx(canvas_height)) {
			const float scale_x = screen_size.x / canvas_width;
			const float scale_y = screen_size.y / canvas_height;
			model_scale = MAX(MAX(scale_x, scale_y), 1.0f);
		}
	}

	r_projection.Scale(model_scale, model_scale);
}

void Live2DModelInstance::_create_renderer() {
	ERR_FAIL_COND(!user_model);
	ERR_FAIL_COND(!user_model->is_initialized());

	Vector2i mask_size = get_mask_size();
	if (user_model->is_using_masking()) {
		if (drawable_mask_group.is_empty()) {
			drawable_mask_group.add_viewport_to_node(this, "DrawableMaskViewport", "DrawableMaskCanvas", mask_size);
		}
	} else if (!drawable_mask_group.is_empty()) {
		drawable_mask_group.queue_free_last_viewport();
	}
	if (user_model->is_using_masking_for_offscreen()) {
		if (offscreen_mask_group.is_empty()) {
			offscreen_mask_group.add_viewport_to_node(this, "OffscreenMaskViewport", "OffscreenMaskCanvas", mask_size);
		}
	} else if (!offscreen_mask_group.is_empty()) {
		offscreen_mask_group.queue_free_last_viewport();
	}

	if (user_model->is_blend_mode_enabled()) {
		if (blend_group.is_empty()) {
			blend_group.add_viewport_to_node(this, "BlendViewport", "BlendCanvas");
		}
	} else if (!blend_group.is_empty()) {
		blend_group.queue_free_last_viewport();
	}
	const int32_t offscreen_count = user_model->get_model_offscreen_count();
	while (offscreen_group.size() > offscreen_count) {
		offscreen_group.queue_free_last_viewport();
	}
	while (offscreen_group.size() < offscreen_count) {
		const int32_t index = offscreen_group.size();
		offscreen_group.add_viewport_to_node(this, vformat("OffscreenViewport%d", index), vformat("OffscreenCanvas%d", index));
	}

	Live2DRenderContext render_context;
	render_context.base_rid = get_canvas_item();

	for (int32_t i = 0; i < drawable_mask_group.size(); ++i) {
		render_context.drawable_mask_viewport_rids.push_back(drawable_mask_group.get_viewport_rid(i));
		render_context.drawable_mask_container_rids.push_back(drawable_mask_group.get_container_rid(i));
	}
	for (int32_t i = 0; i < offscreen_mask_group.size(); ++i) {
		render_context.offscreen_mask_viewport_rids.push_back(offscreen_mask_group.get_viewport_rid(i));
		render_context.offscreen_mask_container_rids.push_back(offscreen_mask_group.get_container_rid(i));
	}

	if (!blend_group.is_empty()) {
		render_context.blend_viewport_rid = blend_group.get_viewport_rid(0);
		render_context.blend_container_rid = blend_group.get_container_rid(0);
	}
	for (int32_t i = 0; i < offscreen_group.size(); ++i) {
		render_context.offscreen_viewport_rids.push_back(offscreen_group.get_viewport_rid(i));
		render_context.offscreen_container_rids.push_back(offscreen_group.get_container_rid(i));
	}

	for (const Ref<Texture2D> &tex : textures) {
		render_context.texture_rids.push_back(tex->get_rid());
	}

	user_model->create_renderer(render_context);
	user_model->update_mask_size(mask_size);
	_sync_mask_viewport_enabled();
}

void Live2DModelInstance::_sync_mask_viewport_enabled() {
	const bool enabled = is_visible_in_tree();
	drawable_mask_group.set_viewport_enabled(enabled);
	offscreen_mask_group.set_viewport_enabled(enabled);
}

void Live2DModelInstance::_sync_viewport_configs() {
	Viewport *viewport = get_viewport();
	ERR_FAIL_COND(!viewport);

	if (user_model->is_blend_mode_enabled()) {
		blend_group.sync_viewport_configs(viewport);
	}
	if (user_model->is_using_masking()) {
		drawable_mask_group.sync_viewport_configs(viewport);
	}
	if (user_model->is_using_masking_for_offscreen()) {
		offscreen_mask_group.sync_viewport_configs(viewport);
	}
	if (user_model->get_model_offscreen_count() > 0) {
		offscreen_group.sync_viewport_configs(viewport);
	}
}

#ifdef DEBUG_ENABLED
#ifdef GDEXTENSION
void Live2DModelInstance::_update_bounds_mesh() {
	if (!Engine::get_singleton()->is_editor_hint() && !Engine::get_singleton()->is_embedded_in_editor()) {
		return;
	}

	const Rect2 rect = get_local_rect();
	if (rect == last_local_rect) {
		return;
	}
	last_local_rect = rect;

	if (!bounds_mesh.is_valid()) {
		bounds_mesh.instantiate();
		set_mesh(bounds_mesh);
	}

	bounds_mesh->clear_surfaces();
	if (!rect.has_area()) {
		return;
	}

	const Vector2 &pos = rect.position;
	const Vector2 &size = rect.size;

	PackedVector2Array vertices;
	vertices.resize(6);
	Vector2 *vtx_w = vertices.ptrw();
	vtx_w[0] = pos;
	vtx_w[1] = pos + Vector2(size.x, 0.0f);
	vtx_w[2] = pos + size;
	vtx_w[3] = pos;
	vtx_w[4] = pos + size;
	vtx_w[5] = pos + Vector2(0.0f, size.y);

	PackedColorArray colors;
	colors.resize(6);
	Color *color_w = colors.ptrw();
	for (int i = 0; i < 6; ++i) {
		color_w[i] = Color(1.0f, 1.0f, 1.0f, 0.0f);
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_COLOR] = colors;

	bounds_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
}
#elif defined(GODOT_MODULE)
Rect2 Live2DModelInstance::_edit_get_rect() const {
	return get_local_rect();
}

bool Live2DModelInstance::_edit_use_rect() const {
	return true;
}
#endif
#endif

void Live2DModelInstance::set_model_entry(const String &p_model_entry_path) {
	ERR_FAIL_COND(!p_model_entry_path.ends_with(".model3.json"));

	if (p_model_entry_path == model_entry_path && user_model->is_initialized()) {
		return;
	}

	model_setup_pending = true;
	model_entry_path = p_model_entry_path;

	if (is_inside_tree()) {
		_stop_motion_sound();
		_ensure_model_setup();
		_update_animation_player(model_entry_path.get_base_dir());
		_update_voice_player();
	}

	set_process(true);
}

String Live2DModelInstance::get_model_entry() const {
	return model_entry_path;
}

void Live2DModelInstance::set_model_settings(const Ref<Live2DModelSettings> &p_model_settings) {
	if (model_settings == p_model_settings) {
		return;
	}

	if (model_settings.is_valid()) {
		model_settings->disconnect("changed", callable_mp(this, &Live2DModelInstance::_apply_model_settings));
	}

	model_settings = p_model_settings;

	if (model_settings.is_valid()) {
		model_settings->connect("changed", callable_mp(this, &Live2DModelInstance::_apply_model_settings));
	}

	_apply_model_settings();
}

Ref<Live2DModelSettings> Live2DModelInstance::get_model_settings() const {
	return model_settings;
}

void Live2DModelInstance::_apply_model_settings() {
	if (!user_model || !user_model->is_initialized()) {
		return;
	}

	Ref<Live2DModelSettings> settings = model_settings;
	if (settings.is_null()) {
		settings.instantiate();
	}
	user_model->apply_model_settings(*settings.ptr());
}

void Live2DModelInstance::set_mask_size(const Vector2i &p_size) {
	ERR_FAIL_COND(p_size.x <= 0 || p_size.y <= 0);

	configured_mask_size = p_size;

	if (!user_model || !user_model->is_initialized()) {
		return;
	}

	if (drawable_mask_group.is_empty() && offscreen_mask_group.is_empty()) {
		WARN_PRINT("[GDLive2D] Setting mask_size has no effect on a model without clipping masks.");
	}

	drawable_mask_group.set_viewport_size(configured_mask_size);
	offscreen_mask_group.set_viewport_size(configured_mask_size);

	user_model->update_mask_size(configured_mask_size);
}

Vector2i Live2DModelInstance::get_mask_size() const {
	if (!drawable_mask_group.is_empty()) {
		return drawable_mask_group.get_viewport_size();
	}
	if (!offscreen_mask_group.is_empty()) {
		return offscreen_mask_group.get_viewport_size();
	}

	if (configured_mask_size != Vector2i()) {
		return configured_mask_size;
	}

	return Vector2i(Live2DRenderer::DEFAULT_MASK_SIZE, Live2DRenderer::DEFAULT_MASK_SIZE);
}

void Live2DModelInstance::set_drag_position(const Vector2 &p_position) {
	drag_position = p_position;

	if (user_model) {
		user_model->set_dragging(p_position.x, p_position.y);
	}
}

Vector2 Live2DModelInstance::get_drag_position() const {
	return drag_position;
}

bool Live2DModelInstance::hit_test(const String &p_hit_area_name, const Vector2 &p_local_position) const {
	if (!user_model || !user_model->is_initialized()) {
		return false;
	}
	if (!is_visible_in_tree()) {
		return false;
	}

	return user_model->hit_test(p_hit_area_name, p_local_position);
}

void Live2DModelInstance::set_lip_sync_value(float p_value) {
	if (!user_model) {
		return;
	}
	user_model->set_model_lip_sync_value(p_value);
}

float Live2DModelInstance::get_lip_sync_value() const {
	if (!user_model) {
		return 0.0f;
	}
	return user_model->get_model_lip_sync_value();
}

void Live2DModelInstance::set_lip_sync_weight(float p_weight) {
	if (!user_model) {
		return;
	}
	user_model->set_model_lip_sync_weight(p_weight);
}

float Live2DModelInstance::get_lip_sync_weight() const {
	if (!user_model) {
		return 0.0f;
	}
	return user_model->get_model_lip_sync_weight();
}

Rect2 Live2DModelInstance::get_local_rect() const {
	if (!user_model) {
		return Rect2();
	}
	return user_model->get_local_rect();
}

Transform2D Live2DModelInstance::get_local_to_viewport() const {
	return get_viewport_transform() * get_global_transform();
}

Ref<Live2DMocFile> Live2DModelInstance::get_moc_file() const {
	return moc_file;
}

TypedArray<Texture2D> Live2DModelInstance::get_textures() const {
	TypedArray<Texture2D> ret;
	for (int64_t i = 0; i < textures.size(); ++i) {
		ret.push_back(textures[i]);
	}
	return ret;
}

bool Live2DModelInstance::_set(const StringName &p_name, const Variant &p_value) {
	const String key = p_name;

	if (key.begins_with("Model/")) {
		const String id = key.trim_prefix("Model/");
		if (id == "Opacity") {
			user_model->set_model_opacity(static_cast<float>(p_value));
			return true;
		}
		if (id == "EyeBlink") {
			user_model->set_model_eye_blink_scale(static_cast<float>(p_value));
			return true;
		}
		if (id == "LipSync") {
			user_model->set_model_lip_sync_scale(static_cast<float>(p_value));
			return true;
		}

		return false;
	}

	if (key.begins_with("Parameter/")) {
		const String parameter_id = key.trim_prefix("Parameter/");
		if (!parameter_ids.has(parameter_id)) {
			return false;
		}

		user_model->set_model_parameter_value(parameter_id, static_cast<float>(p_value));
		return true;
	}

	if (key.begins_with("PartOpacity/")) {
		const String part_id = key.trim_prefix("PartOpacity/");
		if (!part_ids.has(part_id)) {
			return false;
		}

		const float v = CLAMP(static_cast<float>(p_value), 0.0f, 1.0f);

		int32_t group_index = -1;
		int32_t member_index = -1;
		if (_part_id_in_pose_group(pose_groups, part_id, &group_index, &member_index)) {
			const PackedStringArray &linked_parts = pose_groups[group_index];
			const bool part_visible = (v > 0.0f);
			for (int32_t i = 0; i < linked_parts.size(); ++i) {
				user_model->set_model_part_visible(linked_parts[i], (i == member_index) ? part_visible : !part_visible);
			}
		} else {
			user_model->set_model_part_opacity(part_id, v);
		}

		return true;
	}

	return false;
}

bool Live2DModelInstance::_get(const StringName &p_name, Variant &r_ret) const {
	const String key = p_name;

	if (key.begins_with("Model/")) {
		const String id = key.trim_prefix("Model/");
		if (id == "Opacity") {
			r_ret = user_model->get_model_opacity();
			return true;
		}
		if (id == "EyeBlink") {
			r_ret = user_model->get_model_eye_blink_scale();
			return true;
		}
		if (id == "LipSync") {
			r_ret = user_model->get_model_lip_sync_scale();
			return true;
		}

		return false;
	}

	if (key.begins_with("Parameter/")) {
		const String parameter_id = key.trim_prefix("Parameter/");
		if (!parameter_ids.has(parameter_id)) {
			return false;
		}

		r_ret = user_model->get_model_parameter_value(parameter_id);
		return true;
	}

	if (key.begins_with("PartOpacity/")) {
		const String part_id = key.trim_prefix("PartOpacity/");
		if (!part_ids.has(part_id)) {
			return false;
		}

		if (_part_id_in_pose_group(pose_groups, part_id)) {
			r_ret = user_model->get_model_parameter_value(part_id);
		} else {
			r_ret = user_model->get_model_part_opacity(part_id);
		}
		return true;
	}

	return false;
}

void Live2DModelInstance::_get_property_list(List<PropertyInfo> *p_list) const {
	p_list->push_back(PropertyInfo(Variant::NIL, "Model", PROPERTY_HINT_NONE, "Model/", PROPERTY_USAGE_GROUP));
	p_list->push_back(PropertyInfo(Variant::FLOAT, "Model/Opacity", PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_EDITOR));
	p_list->push_back(PropertyInfo(Variant::FLOAT, "Model/EyeBlink", PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_EDITOR));
	p_list->push_back(PropertyInfo(Variant::FLOAT, "Model/LipSync", PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_EDITOR));

	p_list->push_back(PropertyInfo(Variant::NIL, "Parameter", PROPERTY_HINT_NONE, "Parameter/", PROPERTY_USAGE_GROUP));
	for (const String &parameter_id : parameter_ids) {
		float min_v = -1.0f;
		float max_v = 1.0f;
		if (user_model) {
			user_model->get_model_parameter_range(parameter_id, min_v, max_v);
		}
		const String hint = vformat("%s,%s,0.001,or_less,or_greater", String::num_real(min_v), String::num_real(max_v));
		p_list->push_back(PropertyInfo(Variant::FLOAT, vformat("Parameter/%s", parameter_id), PROPERTY_HINT_RANGE, hint, PROPERTY_USAGE_EDITOR));
	}

	p_list->push_back(PropertyInfo(Variant::NIL, "PartOpacity", PROPERTY_HINT_NONE, "PartOpacity/", PROPERTY_USAGE_GROUP));
	for (const String &part_id : part_ids) {
		p_list->push_back(PropertyInfo(Variant::FLOAT, vformat("PartOpacity/%s", part_id), PROPERTY_HINT_RANGE, "0.0,1.0,0.001", PROPERTY_USAGE_EDITOR));
	}
}

void Live2DModelInstance::_validate_property(PropertyInfo &p_property) const {
	static const StringName mesh_name = "mesh";
	static const StringName texture_name = "texture";

	if (p_property.name == mesh_name || p_property.name == texture_name) {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

String Live2DModelInstance::_get_property_warning(const StringName &p_name) const {
	const String key = p_name;

	if (key.begins_with("debug_") || key.begins_with("Model/") || key.begins_with("Parameter/") || key.begins_with("PartOpacity/")) {
		return "Runtime value is not saved with the scene.";
	}

	return String();
}

Live2DModelInstance::Live2DModelInstance() {
	user_model = memnew(Live2DUserModel);
}

Live2DModelInstance::~Live2DModelInstance() {
	if (user_model) {
		memdelete(user_model);
	}
}

Ref<PackedScene> Live2DModelInstance::create_packed_scene(const String &p_model_entry_path) {
	Live2DModelInstance *instance = memnew(Live2DModelInstance);
	instance->set_name(p_model_entry_path.get_base_dir().get_file());

	// Pack the animation player and the voice player.
	if (p_model_entry_path.ends_with(".model3.json")) {
		instance->user_model->load_setting_json(p_model_entry_path);
		if (!instance->user_model->get_setting_json()) {
			memdelete(instance);
			ERR_PRINT(vformat("[GDLive2D] Failed to load model setting: %s", p_model_entry_path));
			return Ref<PackedScene>();
		}

		instance->_update_animation_player(p_model_entry_path.get_base_dir());
		instance->_update_voice_player();
		instance->model_entry_path = p_model_entry_path;
	}

	// Refuse to pack hollow scenes.
	if (instance->model_entry_path.is_empty()) {
		memdelete(instance);
		ERR_PRINT(String("[GDLive2D] Failed to pack scene for: ") + p_model_entry_path);
		return Ref<PackedScene>();
	}

	Ref<PackedScene> packed;
	packed.instantiate();

	const Error pack_err = packed->pack(instance);
	memdelete(instance);

	if (pack_err != OK) {
		ERR_PRINT(String("[GDLive2D] Failed to pack scene for: ") + p_model_entry_path);
		return Ref<PackedScene>();
	}

	return packed;
}

#ifdef GDEXTENSION
Variant ResourceFormatLoaderLive2DModel::_load(const String &p_path, const String &p_original_path, bool p_use_sub_threads, int32_t p_cache_mode) const {
	return Live2DModelInstance::create_packed_scene(p_path);
}

PackedStringArray ResourceFormatLoaderLive2DModel::_get_recognized_extensions() const {
	PackedStringArray extensions;
	extensions.push_back("model3.json");
	return extensions;
}

bool ResourceFormatLoaderLive2DModel::_handles_type(const StringName &p_type) const {
	return ClassDB::is_parent_class(p_type, "PackedScene");
}

String ResourceFormatLoaderLive2DModel::_get_resource_type(const String &p_path) const {
	if (p_path.ends_with(".model3.json")) {
		return "PackedScene";
	}
	return "";
}
#elif defined(GODOT_MODULE)
Ref<Resource> ResourceFormatLoaderLive2DModel::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	if (r_error) {
		*r_error = ERR_FILE_UNRECOGNIZED;
	}

	return Live2DModelInstance::create_packed_scene(p_path);
}

void ResourceFormatLoaderLive2DModel::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("model3.json");
}

bool ResourceFormatLoaderLive2DModel::handles_type(const String &p_type) const {
	return ClassDB::is_parent_class(p_type, "PackedScene");
}

String ResourceFormatLoaderLive2DModel::get_resource_type(const String &p_path) const {
	if (p_path.ends_with(".model3.json")) {
		return "PackedScene";
	}
	return "";
}
#endif
