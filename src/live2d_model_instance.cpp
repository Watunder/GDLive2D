#include "live2d_model_instance.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/animation_library.hpp>
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/classes/world2d.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "scene/animation/animation_player.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/texture.h"
#include "scene/resources/world_2d.h"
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

void _set_viewport_update_mode(SubViewport *p_viewport, bool p_active) {
	if (!p_viewport) {
		return;
	}
	const SubViewport::UpdateMode mode = p_active ? SubViewport::UPDATE_ALWAYS : SubViewport::UPDATE_DISABLED;
	if (p_viewport->get_update_mode() != mode) {
		p_viewport->set_update_mode(mode);
	}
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

	if (!user_model || !user_model->get_model()) {
		notify_property_list_changed();
		return;
	}

	user_model->get_model_parameter_ids(parameter_ids);
	user_model->get_model_part_ids(part_ids);

	notify_property_list_changed();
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

void Live2DModelInstance::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PROCESS: {
			ERR_BREAK(!user_model);

			const bool viewport_active = is_visible_in_tree() && !Math::is_zero_approx(get_modulate().a);
			if (user_model->is_blend_mode_enabled() || !offscreen_viewports.is_empty()) {
				_sync_viewport_configs();
			}
			if (user_model->is_blend_mode_enabled()) {
				_set_viewport_update_mode(blend_viewport, viewport_active);
			}
			for (SubViewport *mask_viewport : drwable_mask_viewports) {
				_set_viewport_update_mode(mask_viewport, viewport_active && user_model->is_using_masking());
			}
			for (SubViewport *mask_viewport : offscreen_mask_viewports) {
				_set_viewport_update_mode(mask_viewport, viewport_active && user_model->is_using_masking_for_offscreen());
			}

			const float delta = get_process_delta_time();
			user_model->update(delta);

			user_model->update_masks();

			queue_redraw();
		} break;

		case NOTIFICATION_DRAW: {
			ERR_BREAK(!user_model);

			Csm::CubismMatrix44 projection;
			_update_projection(projection);
			user_model->set_mvp_matrix(projection);

			user_model->pre_draw();
			user_model->draw();

			const Csm::CubismModel *model = user_model->get_model();
			const bool has_offscreens = model && model->GetOffscreenCount() > 0;
			if (user_model->is_blend_mode_enabled() || has_offscreens) {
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

		default:
			break;
	}
}

void Live2DModelInstance::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_model_entry", "model_entry"), &Live2DModelInstance::set_model_entry);
	ClassDB::bind_method(D_METHOD("get_model_entry"), &Live2DModelInstance::get_model_entry);

	ClassDB::bind_method(D_METHOD("get_moc_file"), &Live2DModelInstance::get_moc_file);
	ClassDB::bind_method(D_METHOD("get_textures"), &Live2DModelInstance::get_textures);

	ClassDB::bind_method(D_METHOD("set_mask_size", "size"), &Live2DModelInstance::set_mask_size);
	ClassDB::bind_method(D_METHOD("get_mask_size"), &Live2DModelInstance::get_mask_size);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "model_entry", PROPERTY_HINT_FILE, "*.model3.json"), "set_model_entry", "get_model_entry");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "mask_size", PROPERTY_HINT_NONE, "suffix:px"), "set_mask_size", "get_mask_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "moc_file", PROPERTY_HINT_RESOURCE_TYPE, "Live2DMocFile", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "", "get_moc_file");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "textures", PROPERTY_HINT_ARRAY_TYPE, "Texture2D", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "", "get_textures");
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

	PackedByteArray moc_data = moc_file->get_data();
	user_model->load_model_from_moc3(moc_data);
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

void Live2DModelInstance::_update_animation_player(const String &p_model_dir) {
	ERR_FAIL_COND(!user_model);

	for (int32_t i = get_child_count() - 1; i >= 0; --i) {
		Node *child = get_child(i);
		if (Object::cast_to<AnimationPlayer>(child)) {
			animation_player = Object::cast_to<AnimationPlayer>(child);
		}
	}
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
	animation_player->set_autoplay(String());
}

Size2 Live2DModelInstance::_get_screen_size() {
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

	if (!Math::is_zero_approx(canvas_info.pixels_per_unit) && !screen_size.is_zero_approx()) {
		float canvas_width = canvas_info.size_in_pixels.x / canvas_info.pixels_per_unit;
		float canvas_height = canvas_info.size_in_pixels.y / canvas_info.pixels_per_unit;
		if (!Math::is_zero_approx(canvas_width) && !Math::is_zero_approx(canvas_height)) {
			const float scale_x = screen_size.x / canvas_width;
			const float scale_y = screen_size.y / canvas_height;
			model_scale = MAX(MAX(scale_x, scale_y), 1.0f);
		}
	}

	r_projection.Scale(model_scale, model_scale);
}

void Live2DModelInstance::_create_drawable_mask_viewport() {
	SubViewport *viewport = memnew(SubViewport);
	viewport->set_name(vformat("Live2DDrawableMaskViewport%d", drwable_mask_viewports.size()));
	viewport->set_size(Vector2i(Live2DRenderer::DEFAULT_MASK_SIZE, Live2DRenderer::DEFAULT_MASK_SIZE));
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	viewport->set_clear_mode(SubViewport::CLEAR_MODE_ALWAYS);
	viewport->set_transparent_background(true);
	viewport->set_disable_3d(true);

	Ref<World2D> world;
	world.instantiate();
	viewport->set_world_2d(world);
	add_child(viewport, false, Node::INTERNAL_MODE_FRONT);

	Node2D *container = memnew(Node2D);
	container->set_name(vformat("DrawableMaskCanvas%d", drwable_mask_viewports.size()));
	viewport->add_child(container);

	drwable_mask_viewports.push_back(viewport);
	drawable_mask_containers.push_back(container);
}

void Live2DModelInstance::_create_offscreen_mask_viewport() {
	SubViewport *viewport = memnew(SubViewport);
	viewport->set_name(vformat("Live2DOffscreenMaskViewport%d", offscreen_mask_viewports.size()));
	viewport->set_size(get_mask_size());
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	viewport->set_clear_mode(SubViewport::CLEAR_MODE_ALWAYS);
	viewport->set_transparent_background(true);
	viewport->set_disable_3d(true);

	Ref<World2D> world;
	world.instantiate();
	viewport->set_world_2d(world);
	add_child(viewport, false, Node::INTERNAL_MODE_FRONT);

	Node2D *container = memnew(Node2D);
	container->set_name(vformat("OffscreenMaskCanvas%d", offscreen_mask_containers.size()));
	viewport->add_child(container);

	offscreen_mask_viewports.push_back(viewport);
	offscreen_mask_containers.push_back(container);
}

void Live2DModelInstance::_create_offscreen_viewport() {
	SubViewport *viewport = memnew(SubViewport);
	viewport->set_name(vformat("Live2DOffscreenViewport%d", offscreen_viewports.size()));
	viewport->set_size(Vector2i(2, 2));
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	viewport->set_clear_mode(SubViewport::CLEAR_MODE_ALWAYS);
	viewport->set_transparent_background(true);
	viewport->set_disable_3d(true);

	Ref<World2D> world;
	world.instantiate();
	viewport->set_world_2d(world);
	add_child(viewport, false, Node::INTERNAL_MODE_FRONT);

	Node2D *container = memnew(Node2D);
	container->set_name(vformat("OffscreenCanvas%d", offscreen_containers.size()));
	viewport->add_child(container);

	offscreen_viewports.push_back(viewport);
	offscreen_containers.push_back(container);
}

void Live2DModelInstance::_create_renderer() {
	ERR_FAIL_COND(!user_model);
	ERR_FAIL_COND(!user_model->get_model());

	if (user_model->is_using_masking() && drwable_mask_viewports.is_empty()) {
		_create_drawable_mask_viewport();
	}
	if (user_model->is_using_masking_for_offscreen() && offscreen_mask_viewports.is_empty()) {
		_create_offscreen_mask_viewport();
	}
	const int32_t offscreen_count = user_model->get_model()->GetOffscreenCount();
	while (offscreen_viewports.size() < offscreen_count) {
		_create_offscreen_viewport();
	}

	Live2DRenderContext render_context;
	render_context.base_rid = get_canvas_item();
	for (int32_t i = 0; i < drwable_mask_viewports.size(); ++i) {
		render_context.drawable_mask_viewport_rids.push_back(drwable_mask_viewports[i]->get_viewport_rid());
		render_context.drawable_mask_container_rids.push_back(drawable_mask_containers[i]->get_canvas_item());
	}
	for (int32_t i = 0; i < offscreen_count; ++i) {
		render_context.offscreen_viewport_rids.push_back(offscreen_viewports[i]->get_viewport_rid());
		render_context.offscreen_container_rids.push_back(offscreen_containers[i]->get_canvas_item());
	}
	for (int32_t i = 0; i < offscreen_mask_viewports.size(); ++i) {
		render_context.offscreen_mask_viewport_rids.push_back(offscreen_mask_viewports[i]->get_viewport_rid());
		render_context.offscreen_mask_container_rids.push_back(offscreen_mask_containers[i]->get_canvas_item());
	}
	render_context.blend_viewport_rid = blend_viewport->get_viewport_rid();
	render_context.blend_container_rid = blend_container->get_canvas_item();
	for (const Ref<Texture2D> &tex : textures) {
		render_context.texture_rids.push_back(tex->get_rid());
	}

	user_model->create_renderer(render_context);
	user_model->update_mask_size(get_mask_size());
}

void Live2DModelInstance::_sync_viewport_configs() {
	Viewport *viewport = get_viewport();
	ERR_FAIL_COND(!viewport);

	auto sync_viewport = [viewport](SubViewport *p_target) {
		if (!p_target) {
			return;
		}
		if (p_target->get_msaa_2d() != viewport->get_msaa_2d()) {
			p_target->set_msaa_2d(viewport->get_msaa_2d());
		}
		if (p_target->is_using_hdr_2d() != viewport->is_using_hdr_2d()) {
			p_target->set_use_hdr_2d(viewport->is_using_hdr_2d());
		}
		if (p_target->is_snap_2d_transforms_to_pixel_enabled() != viewport->is_snap_2d_transforms_to_pixel_enabled()) {
			p_target->set_snap_2d_transforms_to_pixel(viewport->is_snap_2d_transforms_to_pixel_enabled());
		}
		if (p_target->is_snap_2d_vertices_to_pixel_enabled() != viewport->is_snap_2d_vertices_to_pixel_enabled()) {
			p_target->set_snap_2d_vertices_to_pixel(viewport->is_snap_2d_vertices_to_pixel_enabled());
		}
		if (p_target->get_default_canvas_item_texture_filter() != viewport->get_default_canvas_item_texture_filter()) {
			p_target->set_default_canvas_item_texture_filter(viewport->get_default_canvas_item_texture_filter());
		}
	};

	sync_viewport(blend_viewport);
	for (SubViewport *offscreen_viewport : offscreen_viewports) {
		sync_viewport(offscreen_viewport);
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
	ERR_FAIL_COND(!user_model);

	String path = p_model_entry_path;
	if (path.begins_with("uid://")) {
		path = ResourceUID::get_singleton()->get_id_path(ResourceUID::get_singleton()->text_to_id(path));
	}
	if (path == model_entry_path) {
		return;
	}
	ERR_FAIL_COND(!path.ends_with(".model3.json"));

	user_model->load_setting_json(path);

	Csm::CubismModelSettingJson *setting = user_model->get_setting_json();
	ERR_FAIL_COND(!setting);

	const String model_dir = path.get_base_dir();

	user_model->delete_renderer();

	_setup_moc_file(model_dir);
	ERR_FAIL_COND(!user_model->get_model());

	_setup_textures(model_dir);
	ERR_FAIL_COND(textures.is_empty());

	user_model->setup_configs(model_dir);
	ERR_FAIL_COND(!user_model->is_initialized());

	_setup_pose_groups(model_dir);

	if (is_inside_tree() || is_importing) {
		_update_animation_player(model_dir);
	}

	_update_model_properties();

	_create_renderer();

	set_process(true);

	model_entry_path = path;
}

String Live2DModelInstance::get_model_entry() const {
	return model_entry_path;
}

void Live2DModelInstance::set_mask_size(const Vector2i &p_size) {
	ERR_FAIL_COND(p_size.x <= 0 || p_size.y <= 0);
	for (SubViewport *mask_viewport : drwable_mask_viewports) {
		mask_viewport->set_size(p_size);
	}
	for (SubViewport *mask_viewport : offscreen_mask_viewports) {
		mask_viewport->set_size(p_size);
	}

	ERR_FAIL_COND(!user_model);
	user_model->update_mask_size(p_size);
}

Vector2i Live2DModelInstance::get_mask_size() const {
	if (!drwable_mask_viewports.is_empty()) {
		return drwable_mask_viewports[0]->get_size();
	}
	if (!offscreen_mask_viewports.is_empty()) {
		return offscreen_mask_viewports[0]->get_size();
	}

	return Vector2i(2, 2);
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

	if (parameter_ids.has(key)) {
		const float v = p_value.operator float();
		user_model->set_model_parameter_value(key, v);
		return true;
	}

	if (part_ids.has(key)) {
		int32_t gi = -1;
		int32_t mi = -1;
		if (_part_id_in_pose_group(pose_groups, key, &gi, &mi)) {
			const PackedStringArray &linked_parts = pose_groups[gi];
			const bool part_visible = (p_value.operator float() > 0.0f);
			for (int32_t mj = 0; mj < linked_parts.size(); ++mj) {
				const String part_id = linked_parts[mj];
				user_model->set_model_part_visible(part_id, (mj == mi) ? part_visible : !part_visible);
			}
			return true;
		}

		const float v = CLAMP(p_value.operator float(), 0.0f, 1.0f);
		user_model->set_model_part_opacity(key, v);
		return true;
	}

	if (key == "Opacity") {
		const float v = CLAMP(p_value.operator float(), 0.0f, 1.0f);
		user_model->set_model_opacity(v);
		return true;
	}

	return false;
}

bool Live2DModelInstance::_get(const StringName &p_name, Variant &r_ret) const {
	const String key = p_name;

	if (parameter_ids.has(key)) {
		r_ret = user_model->get_model_parameter_value(key);
		return true;
	}

	if (part_ids.has(key)) {
		if (_part_id_in_pose_group(pose_groups, key)) {
			r_ret = user_model->get_model_parameter_value(key);
		} else {
			r_ret = user_model->get_model_part_opacity(key);
		}
		return true;
	}

	if (key == "Opacity") {
		r_ret = user_model->get_model_opacity();
		return true;
	}

	return false;
}

void Live2DModelInstance::_get_property_list(List<PropertyInfo> *p_list) const {
	p_list->push_back(PropertyInfo(Variant::NIL, "Model", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_GROUP));
	p_list->push_back(PropertyInfo(Variant::FLOAT, "Opacity", PROPERTY_HINT_RANGE, "0.0,1.0,0.001,or_less,or_greater"));

	p_list->push_back(PropertyInfo(Variant::NIL, "Parameter", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_GROUP));
	for (const String &parameter_id : parameter_ids) {
		float min_v = -1.0f;
		float max_v = 1.0f;
		if (user_model) {
			user_model->get_model_parameter_range(parameter_id, min_v, max_v);
		}
		const String hint = vformat("%s,%s,0.001,or_less,or_greater", String::num_real(min_v), String::num_real(max_v));
		p_list->push_back(PropertyInfo(Variant::FLOAT, parameter_id, PROPERTY_HINT_RANGE, hint));
	}

	p_list->push_back(PropertyInfo(Variant::NIL, "PartOpacity", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_GROUP));
	for (const String &part_id : part_ids) {
		p_list->push_back(PropertyInfo(Variant::FLOAT, part_id, PROPERTY_HINT_RANGE, "0.0,1.0,0.001,or_less,or_greater"));
	}
}

void Live2DModelInstance::_validate_property(PropertyInfo &p_property) const {
	static const StringName mesh_name = "mesh";
	static const StringName texture_name = "texture";

	if (p_property.name == mesh_name || p_property.name == texture_name) {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

Live2DModelInstance::Live2DModelInstance(bool p_is_importing) {
	is_importing = p_is_importing;

	user_model = memnew(Live2DUserModel);

	blend_viewport = memnew(SubViewport);
	blend_viewport->set_name("Live2DBlendViewport");
	blend_viewport->set_size(Vector2i(2, 2));
	blend_viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	blend_viewport->set_clear_mode(SubViewport::CLEAR_MODE_ALWAYS);
	blend_viewport->set_transparent_background(true);
	blend_viewport->set_disable_3d(true);

	Ref<World2D> blend_world;
	blend_world.instantiate();
	blend_viewport->set_world_2d(blend_world);
	add_child(blend_viewport, false, Node::INTERNAL_MODE_FRONT);

	blend_container = memnew(Node2D);
	blend_container->set_name("BlendCanvas");
	blend_viewport->add_child(blend_container);
}

Live2DModelInstance::~Live2DModelInstance() {
	if (user_model) {
		memdelete(user_model);
	}
}

Ref<PackedScene> Live2DModelInstance::create_packed_scene(const String &p_model_entry_path) {
	Live2DModelInstance *instance = memnew(Live2DModelInstance(true));
	instance->set_name(p_model_entry_path.get_base_dir().get_file());
	instance->set_model_entry(p_model_entry_path);

	// Refuse to pack hollow scenes
	if (instance->get_model_entry().is_empty()) {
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
