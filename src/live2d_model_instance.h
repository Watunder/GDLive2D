#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/mesh_instance2d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/resource_format_loader.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/variant.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/io/resource_loader.h"
#include "core/templates/hash_map.h"
#include "core/variant/variant.h"
#include "scene/2d/mesh_instance_2d.h"
#include "scene/animation/animation_player.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/resources/mesh.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/texture.h"
#include "servers/audio/audio_stream.h"
#endif

#include "live2d_moc_file.h"
#include "live2d_model_settings.h"
#include "live2d_user_model.h"
#include "utils/playback_rms_meter.h"
#include "utils/viewport_group.h"

class Live2DModelController;

class Live2DModelInstance : public MeshInstance2D {
	GDCLASS(Live2DModelInstance, MeshInstance2D);

	friend Live2DModelController;

private:
	Live2DUserModel *user_model = nullptr;

	AnimationPlayer *animation_player = nullptr;

	AudioStreamPlayer *voice_player = nullptr;

	HashMap<StringName, Ref<AudioStream>> motion_sounds;

	PlaybackRmsMeter lip_sync_meter;

	ViewportGroup drawable_mask_group;
	ViewportGroup offscreen_mask_group;

	ViewportGroup blend_group;
	ViewportGroup offscreen_group;

	Ref<Live2DModelSettings> model_settings;

	Vector2i mask_size_override;

	bool setup_pending = false;
	String model_entry_path;
	Vector2 drag_position;

	Ref<Live2DMocFile> moc_file;
	Vector<Ref<Texture2D>> textures;

	PackedStringArray parameter_ids;
	PackedStringArray part_ids;
	Vector<PackedStringArray> pose_groups;

	void _setup_moc_file(const String &p_model_dir);
	void _setup_textures(const String &p_model_dir);
	void _setup_pose_groups(const String &p_model_dir);
	void _setup_motion_sounds(const String &p_model_dir);

	AnimationPlayer *_find_animation_player() const;
	void _update_animation_player(const String &p_model_dir);

	AudioStreamPlayer *_find_voice_player() const;
	void _update_voice_player();

	void _play_motion_sound(const StringName &p_animation_name);
	void _stop_motion_sound();

	void _update_model_lip_sync();

	void _update_model_properties();

	void _apply_model_settings();

	void _ensure_setup();
	bool _build_model();

	Size2 _get_screen_size() const;
	void _update_projection(Csm::CubismMatrix44 &r_projection);

	void _create_renderer();

	void _sync_mask_viewport_enabled();
	void _sync_viewport_configs();

#ifdef DEBUG_ENABLED
#ifdef GDEXTENSION
	Ref<ArrayMesh> bounds_mesh;
	Rect2 last_local_rect;

	void _update_bounds_mesh();
#elif defined(GODOT_MODULE)
	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_use_rect() const override;
#endif
#endif

protected:
	void _notification(int p_what);
	static void _bind_methods();
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;
	void _get_property_list(List<PropertyInfo> *p_list) const;
	void _validate_property(PropertyInfo &p_property) const;

	String _get_property_warning(const StringName &p_name) const;

public:
	void set_model_entry(const String &p_model_entry_path);
	String get_model_entry() const;

	void set_model_settings(const Ref<Live2DModelSettings> &p_model_settings);
	Ref<Live2DModelSettings> get_model_settings() const;

	void set_mask_size(const Vector2i &p_size);
	Vector2i get_mask_size() const;

	void set_drag_position(const Vector2 &p_position);
	Vector2 get_drag_position() const;

	bool hit_test(const String &p_hit_area_name, const Vector2 &p_local_position) const;

	void set_lip_sync_value(float p_value);
	float get_lip_sync_value() const;

	void set_lip_sync_weight(float p_weight);
	float get_lip_sync_weight() const;

	Ref<Live2DMocFile> get_moc_file() const;
	TypedArray<Texture2D> get_textures() const;

	Rect2 get_local_rect() const;
	Transform2D get_local_to_viewport() const;

	static Ref<PackedScene> create_packed_scene(const String &p_model_entry_path);

	Live2DModelInstance();
	~Live2DModelInstance();
};

class ResourceFormatLoaderLive2DModel : public ResourceFormatLoader {
	GDCLASS(ResourceFormatLoaderLive2DModel, ResourceFormatLoader);

protected:
	static void _bind_methods() {}

public:
#ifdef GDEXTENSION
	virtual Variant _load(const String &p_path, const String &p_original_path, bool p_use_sub_threads, int32_t p_cache_mode) const override;
	virtual PackedStringArray _get_recognized_extensions() const override;
	virtual bool _handles_type(const StringName &p_type) const override;
	virtual String _get_resource_type(const String &p_path) const override;
#elif defined(GODOT_MODULE)
	virtual Ref<Resource> load(const String &p_path, const String &p_original_path = "", Error *r_error = nullptr, bool p_use_sub_threads = false, float *r_progress = nullptr, CacheMode p_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *p_extensions) const override;
	virtual bool handles_type(const String &p_type) const override;
	virtual String get_resource_type(const String &p_path) const override;
#endif
};
