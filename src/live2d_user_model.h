#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/variant/variant.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/variant/variant.h"
#endif

#include "rendering/live2d_renderer.h"

#include <CubismFramework.hpp>
#include <CubismModelSettingJson.hpp>
#include <Effect/CubismBreath.hpp>
#include <Effect/CubismEyeBlink.hpp>
#include <Effect/CubismLook.hpp>
#include <Effect/CubismPose.hpp>
#include <Id/CubismId.hpp>
#include <Math/CubismModelMatrix.hpp>
#include <Math/CubismTargetPoint.hpp>
#include <Model/CubismMoc.hpp>
#include <Model/CubismModel.hpp>
#include <Model/CubismModelUserData.hpp>
#include <Physics/CubismPhysics.hpp>

class Live2DModelSettings;

class Live2DUserModel {
public:
	struct CanvasInfo {
		Vector2 size_in_pixels;
		Vector2 origin_in_pixels;
		float pixels_per_unit = 1.0f;

		float width() const { return size_in_pixels.x / pixels_per_unit; }
		float height() const { return size_in_pixels.y / pixels_per_unit; }
	};

	// CubismExpressionMotion::ExpressionParameter
	struct ExpressionParameter {
		String parameter_id;
		String blend_type;
		float value = 0.0f;
	};

private:
	// CubismMotionQueueEntry + ACubismMotion
	struct ExpressionState {
		StringName name;
		Vector<ExpressionParameter> params;

		float fade_weight = 0.0f; // CubismExpressionMotionManager::_fadeWeights

		float fade_in_seconds = 0.001f; // ACubismMotion::_fadeInSeconds
		float fade_out_seconds = 0.001f; // ACubismMotion::_fadeOutSeconds

		float fade_in_start_time = 0.0f; // CubismMotionQueueEntry::_fadeInStartTimeSeconds
		float fade_out_end_time = -1.0f; // CubismMotionQueueEntry::_endTimeSeconds

		bool is_triggered_fade_out = false; // CubismMotionQueueEntry::_IsTriggeredFadeOut

		void update_fade_weight(float p_time_seconds); // ACubismMotion::UpdateFadeWeight

		void start_fade_out(float p_time_seconds); // CubismMotionQueueEntry::StartFadeout
	};

	// CubismExpressionMotionManager::ExpressionParameterValue
	struct ExpressionParameterValue {
		String parameter_id;
		float additive_value = 0.0f;
		float multiply_value = 1.0f;
		float overwrite_value = 0.0f;
	};

	float expression_time_seconds = 0.0f; // CubismExpressionMotionManager::_userTimeSeconds
	ExpressionState current_expression_state;
	ExpressionState previous_expression_state;

	//==============================================================================

	Live2DRenderer *renderer = nullptr;

	CanvasInfo canvas_info;

	bool using_masking = false;
	bool using_masking_for_offscreen = false;

	bool initialized = false;

	//==============================================================================

	Csm::CubismModelSettingJson *setting_json = nullptr;

	Csm::CubismMoc *moc = nullptr;
	Csm::CubismModel *model = nullptr;
	Csm::CubismModelMatrix *model_matrix = nullptr;

	const Csm::CubismId *id_param_angle_x = nullptr;
	const Csm::CubismId *id_param_angle_y = nullptr;
	const Csm::CubismId *id_param_angle_z = nullptr;
	const Csm::CubismId *id_param_body_angle_x = nullptr;
	const Csm::CubismId *id_param_eye_ball_x = nullptr;
	const Csm::CubismId *id_param_eye_ball_y = nullptr;

	Csm::CubismTargetPoint *drag_manager = nullptr;

	Csm::CubismEyeBlink *eye_blink = nullptr;
	Csm::CubismLook *look = nullptr;
	Csm::CubismBreath *breath = nullptr;
	Csm::CubismPhysics *physics = nullptr;
	Csm::CubismPose *pose = nullptr;

	bool eye_blink_enabled = true;
	bool look_enabled = true;
	bool breath_enabled = true;

	float eye_blink_scale = 1.0f;
	Vector<const Csm::CubismId *> eye_blink_ids;

	float lip_sync_scale = 1.0f;
	float lip_sync_value = 0.0f;
	float lip_sync_weight = 0.8f;
	Vector<const Csm::CubismId *> lip_sync_ids;

	Csm::CubismModelUserData *model_user_data = nullptr;

	void _load_model(const uint8_t *p_buffer, int64_t p_size);
	void _load_pose(const uint8_t *p_buffer, int64_t p_size);
	void _load_physics(const uint8_t *p_buffer, int64_t p_size);
	void _load_user_data(const uint8_t *p_buffer, int64_t p_size);

	void _update_expression(float p_delta_time); // CubismExpressionMotionManager::UpdateMotion

public:
	Live2DUserModel();
	virtual ~Live2DUserModel();

	bool is_initialized() const { return initialized; }

	void load_setting_json(const String &p_json_path);
	Csm::CubismModelSettingJson *get_setting_json() const;

	void release_model();
	void setup_model(const String &p_base_dir, const PackedByteArray &p_moc_data);

	bool is_using_masking() const;
	bool is_using_masking_for_offscreen() const;
	bool is_blend_mode_enabled() const;

	int32_t get_model_offscreen_count() const;
	CanvasInfo get_model_canvas_info() const;

	void set_dragging(float p_x, float p_y);

	bool hit_test(const String &p_hit_area_name, const Vector2 &p_local_position) const;

	void apply_model_settings(const Live2DModelSettings &p_settings);

	void update_model_parameters(float p_delta_time, bool p_motion_updated);

	void update_model_state();

	//==============================================================================

	void delete_renderer();
	void create_renderer(const Live2DRenderContext &p_context);

	void update_mask_size(const Vector2i &p_size);

	void set_mvp_matrix(Csm::CubismMatrix44 &p_matrix);

	void update_masks();

	void pre_draw();
	void draw();
	void post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const RID &p_root_viewport_rid);

	Rect2 get_local_rect() const;

	//==============================================================================

	void set_model_opacity(float p_opacity);
	float get_model_opacity() const;

	void set_model_eye_blink_scale(float p_scale);
	float get_model_eye_blink_scale() const;

	void set_model_lip_sync_scale(float p_scale);
	float get_model_lip_sync_scale() const;

	void set_model_lip_sync_value(float p_value);
	float get_model_lip_sync_value() const;

	void set_model_lip_sync_weight(float p_weight);
	float get_model_lip_sync_weight() const;

	//==============================================================================

	void get_model_parameter_ids(PackedStringArray &r_parameter_ids) const;

	void set_model_parameter_value(const String &p_parameter_id, float p_value, float p_weight = 1.0f);
	float get_model_parameter_value(const String &p_parameter_id) const;

	bool get_model_parameter_range(const String &p_parameter_id, float &r_min, float &r_max) const;
	float get_model_parameter_default_value(const String &p_parameter_id) const;

	void get_model_part_ids(PackedStringArray &r_out_ids) const;
	void set_model_part_visible(const String &p_part_id, bool p_visible);
	void set_model_part_opacity(const String &p_part_id, float p_value);
	float get_model_part_opacity(const String &p_part_id) const;

	//==============================================================================

	StringName get_current_expression_name() const;
	void start_expression(const StringName &p_name, const Vector<ExpressionParameter> &p_params, float p_fade_in, float p_fade_out);
	void stop_expression();
};
