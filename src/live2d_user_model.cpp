#include "live2d_user_model.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/file_access.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/io/file_access.h"
#endif

#include "live2d_model_settings.h"

#include <CubismDefaultParameterId.hpp>
#include <CubismModelSettingJson.hpp>
#include <Id/CubismIdManager.hpp>
#include <Math/CubismMath.hpp>

Live2DUserModel::Live2DUserModel() {
	id_param_angle_x = Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamAngleX);
	id_param_angle_y = Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamAngleY);
	id_param_angle_z = Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamAngleZ);
	id_param_body_angle_x = Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamBodyAngleX);
	id_param_eye_ball_x = Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamEyeBallX);
	id_param_eye_ball_y = Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamEyeBallY);

	drag_manager = CSM_NEW Csm::CubismTargetPoint();
}

Live2DUserModel::~Live2DUserModel() {
	delete_renderer();
	release_model();

	if (setting_json) {
		CSM_DELETE(setting_json);
		setting_json = nullptr;
	}

	CSM_DELETE(drag_manager);
	drag_manager = nullptr;
}

void Live2DUserModel::_load_model(const uint8_t *p_buffer, int64_t p_size) {
	moc = Csm::CubismMoc::Create(p_buffer, p_size, true);

	if (!moc) {
		CubismLogError("Failed to CubismMoc::Create().");
		return;
	}

	model = moc->CreateModel();

	if (!model) {
		CubismLogError("Failed to CreateModel().");
		return;
	}
}

void Live2DUserModel::_load_pose(const uint8_t *p_buffer, int64_t p_size) {
	pose = Csm::CubismPose::Create(p_buffer, p_size);
	if (!pose) {
		CubismLogError("Failed to CubismPose::Create().");
	}
}

void Live2DUserModel::_load_physics(const uint8_t *p_buffer, int64_t p_size) {
	physics = Csm::CubismPhysics::Create(p_buffer, p_size);
	if (!physics) {
		CubismLogError("Failed to CubismPhysics::Create().");
	}
}

void Live2DUserModel::_load_user_data(const uint8_t *p_buffer, int64_t p_size) {
	if (!p_buffer) {
		CubismLogError("Failed to CubismModelUserData::Create().");
		return;
	}

	model_user_data = Csm::CubismModelUserData::Create(p_buffer, p_size);
}

void Live2DUserModel::apply_model_settings(const Live2DModelSettings &p_settings) {
	ERR_FAIL_COND(!model);

	eye_blink_enabled = p_settings.get_eye_blink_enabled();
	look_enabled = p_settings.get_look_enabled();
	breath_enabled = p_settings.get_breath_enabled();
	if (eye_blink) {
		eye_blink->SetBlinkingInterval(p_settings.get_eye_blink_interval());
		eye_blink->SetBlinkingSettings(p_settings.get_eye_blink_closing(), p_settings.get_eye_blink_closed(), p_settings.get_eye_blink_opening());
	}

	if (look) {
		Csm::csmVector<Csm::CubismLook::LookParameterData> look_parameters;
		auto add_look_parameter = [this, &look_parameters](const Csm::CubismId *p_id, float p_factor_x, float p_factor_y, float p_factor_xy) {
			if (p_id && model->GetParameterIndex(p_id) != -1) {
				look_parameters.PushBack(Csm::CubismLook::LookParameterData(p_id, p_factor_x, p_factor_y, p_factor_xy));
			}
		};
		const Vector3 angle_factor = p_settings.get_look_angle();
		const Vector2 eye_ball_factor = p_settings.get_look_eye_ball();
		add_look_parameter(id_param_angle_x, angle_factor.x, 0.0f, 0.0f);
		add_look_parameter(id_param_angle_y, 0.0f, angle_factor.y, 0.0f);
		add_look_parameter(id_param_angle_z, 0.0f, 0.0f, angle_factor.z);
		add_look_parameter(id_param_body_angle_x, p_settings.get_look_body_angle_x(), 0.0f, 0.0f);
		add_look_parameter(id_param_eye_ball_x, eye_ball_factor.x, 0.0f, 0.0f);
		add_look_parameter(id_param_eye_ball_y, 0.0f, eye_ball_factor.y, 0.0f);
		look->SetParameters(look_parameters);
	}

	if (breath) {
		Csm::csmVector<Csm::CubismBreath::BreathParameterData> breath_parameters;
		auto add_parameter = [this, &breath_parameters](const Csm::CubismId *p_id, float p_offset, float p_peak, float p_cycle, float p_weight) {
			if (p_id && model->GetParameterIndex(p_id) != -1) {
				breath_parameters.PushBack(Csm::CubismBreath::BreathParameterData(p_id, p_offset, p_peak, p_cycle, p_weight));
			}
		};
		const Vector3 angle_offset = p_settings.get_breath_angle_offset();
		const Vector3 angle_peak = p_settings.get_breath_angle_peak();
		const Vector3 angle_cycle = p_settings.get_breath_angle_cycle();
		const Vector3 angle_weight = p_settings.get_breath_angle_weight();
		add_parameter(id_param_angle_x, angle_offset.x, angle_peak.x, angle_cycle.x, angle_weight.x);
		add_parameter(id_param_angle_y, angle_offset.y, angle_peak.y, angle_cycle.y, angle_weight.y);
		add_parameter(id_param_angle_z, angle_offset.z, angle_peak.z, angle_cycle.z, angle_weight.z);
		add_parameter(id_param_body_angle_x, p_settings.get_breath_body_angle_x_offset(), p_settings.get_breath_body_angle_x_peak(), p_settings.get_breath_body_angle_x_cycle(), p_settings.get_breath_body_angle_x_weight());
		add_parameter(Csm::CubismFramework::GetIdManager()->GetId(Csm::DefaultParameterId::ParamBreath), p_settings.get_breath_breath_offset(), p_settings.get_breath_breath_peak(), p_settings.get_breath_breath_cycle(), p_settings.get_breath_breath_weight());
		breath->SetParameters(breath_parameters);
	}
}

void Live2DUserModel::load_setting_json(const String &p_json_path) {
	const PackedByteArray json_buffer = FileAccess::get_file_as_bytes(p_json_path);
	if (json_buffer.is_empty()) {
		return;
	}

	if (setting_json) {
		CSM_DELETE(setting_json);
		setting_json = nullptr;
	}

	setting_json = CSM_NEW Csm::CubismModelSettingJson(json_buffer.ptr(), json_buffer.size());
}

Csm::CubismModelSettingJson *Live2DUserModel::get_setting_json() const {
	return setting_json;
}

void Live2DUserModel::release_model() {
	initialized = false;

	expression_time_seconds = 0.0f;
	current_expression_state = ExpressionState{};
	previous_expression_state = ExpressionState{};

	eye_blink_scale = 1.0f;
	eye_blink_ids.clear();

	lip_sync_scale = 1.0f;
	lip_sync_value = 0.0f;
	lip_sync_ids.clear();

	if (pose) {
		Csm::CubismPose::Delete(pose);
		pose = nullptr;
	}
	if (physics) {
		Csm::CubismPhysics::Delete(physics);
		physics = nullptr;
	}
	if (breath) {
		Csm::CubismBreath::Delete(breath);
		breath = nullptr;
	}
	if (look) {
		Csm::CubismLook::Delete(look);
		look = nullptr;
	}
	if (eye_blink) {
		Csm::CubismEyeBlink::Delete(eye_blink);
		eye_blink = nullptr;
	}

	if (model_user_data) {
		Csm::CubismModelUserData::Delete(model_user_data);
		model_user_data = nullptr;
	}

	if (model_matrix) {
		CSM_DELETE(model_matrix);
		model_matrix = nullptr;
	}

	if (moc) {
		if (model) {
			moc->DeleteModel(model);
			model = nullptr;
		}

		Csm::CubismMoc::Delete(moc);
		moc = nullptr;
	}
}

void Live2DUserModel::setup_model(const String &p_base_dir, const PackedByteArray &p_moc_data) {
	delete_renderer();
	release_model();

	_load_model(p_moc_data.ptr(), p_moc_data.size());
	ERR_FAIL_COND(!model);

	Live2D::Cubism::Core::csmVector2 tmp_size_in_pixels{ 0.0f, 0.0f };
	Live2D::Cubism::Core::csmVector2 tmp_origin_in_pixels{ 0.0f, 0.0f };
	Csm::csmFloat32 tmp_pixels_per_unit = 1.0f;

	Live2D::Cubism::Core::csmReadCanvasInfo(model->GetModel(), &tmp_size_in_pixels, &tmp_origin_in_pixels, &tmp_pixels_per_unit);

	canvas_info.size_in_pixels = Vector2(tmp_size_in_pixels.X, tmp_size_in_pixels.Y);
	canvas_info.origin_in_pixels = Vector2(tmp_origin_in_pixels.X, tmp_origin_in_pixels.Y);
	canvas_info.pixels_per_unit = tmp_pixels_per_unit;

	model_matrix = CSM_NEW Csm::CubismModelMatrix(canvas_info.width(), canvas_info.height());
	ERR_FAIL_COND(!model_matrix);

	using_masking = model->IsUsingMasking();
	using_masking_for_offscreen = model->IsUsingMaskingForOffscreen();

	ERR_FAIL_COND(!setting_json);
	{
		const Csm::csmInt32 eye_blink_id_count = setting_json->GetEyeBlinkParameterCount();
		for (Csm::csmInt32 i = 0; i < eye_blink_id_count; ++i) {
			eye_blink_ids.push_back(setting_json->GetEyeBlinkParameterId(i));
		}

		const Csm::csmInt32 lip_sync_id_count = setting_json->GetLipSyncParameterCount();
		for (Csm::csmInt32 i = 0; i < lip_sync_id_count; ++i) {
			lip_sync_ids.push_back(setting_json->GetLipSyncParameterId(i));
		}

		if (eye_blink_id_count > 0) {
			eye_blink = Csm::CubismEyeBlink::Create(setting_json);
			if (!eye_blink) {
				CubismLogError("Failed to CubismEyeBlink::Create().");
			}
		}

		look = Csm::CubismLook::Create();
		if (!look) {
			CubismLogError("Failed to CubismLook::Create().");
		}

		breath = Csm::CubismBreath::Create();
		if (!breath) {
			CubismLogError("Failed to CubismBreath::Create().");
		}
	}
	{
		const String physics_file = String::utf8(setting_json->GetPhysicsFileName());
		if (!physics_file.is_empty()) {
			const PackedByteArray json_buffer = FileAccess::get_file_as_bytes(p_base_dir.path_join(physics_file));
			if (!json_buffer.is_empty()) {
				_load_physics(json_buffer.ptr(), json_buffer.size());
			}
		}
	}
	{
		const String pose_file = String::utf8(setting_json->GetPoseFileName());
		if (!pose_file.is_empty()) {
			const PackedByteArray json_buffer = FileAccess::get_file_as_bytes(p_base_dir.path_join(pose_file));
			if (!json_buffer.is_empty()) {
				_load_pose(json_buffer.ptr(), json_buffer.size());
			}
		}
	}
	{
		const String user_data_file = String::utf8(setting_json->GetUserDataFile());
		if (!user_data_file.is_empty()) {
			const PackedByteArray json_buffer = FileAccess::get_file_as_bytes(p_base_dir.path_join(user_data_file));
			if (!json_buffer.is_empty()) {
				_load_user_data(json_buffer.ptr(), json_buffer.size());
			}
		}
	}

	Csm::csmMap<Csm::csmString, Csm::csmFloat32> layout;
	setting_json->GetLayoutMap(layout);
	model_matrix->SetupFromLayout(layout);

	initialized = true;
}

bool Live2DUserModel::is_using_masking() const {
	ERR_FAIL_COND_V(!model, false);
	return using_masking;
}

bool Live2DUserModel::is_using_masking_for_offscreen() const {
	ERR_FAIL_COND_V(!model, false);
	return using_masking_for_offscreen;
}

bool Live2DUserModel::is_blend_mode_enabled() const {
	ERR_FAIL_COND_V(!model, false);
	return model->IsBlendModeEnabled();
}

int32_t Live2DUserModel::get_model_offscreen_count() const {
	ERR_FAIL_COND_V(!model, -1);
	return model->GetOffscreenCount();
}

Live2DUserModel::CanvasInfo Live2DUserModel::get_model_canvas_info() const {
	return canvas_info;
}

void Live2DUserModel::set_dragging(float p_x, float p_y) {
	if (!drag_manager) {
		return;
	}

	drag_manager->Set(CLAMP(p_x, -1.0f, 1.0f), CLAMP(p_y, -1.0f, 1.0f));
}

bool Live2DUserModel::hit_test(const String &p_hit_area_name, const Vector2 &p_local_position) const {
	ERR_FAIL_COND_V(!model, false);
	ERR_FAIL_COND_V(!renderer, false);

	const Csm::csmInt32 count = setting_json->GetHitAreasCount();
	for (Csm::csmInt32 i = 0; i < count; i++) {
		if (setting_json->GetHitAreaName(i) == p_hit_area_name) {
			const int32_t drawable_index = model->GetDrawableIndex(setting_json->GetHitAreaId(i));
			if (drawable_index < 0) {
				return false;
			}

			// Mirror the visibility rules from Live2DRenderer::_render_drawable.
			if (model->GetDrawableVertexCount(drawable_index) <= 0) {
				return false;
			}
			const bool visible = model->GetDrawableDynamicFlagIsVisible(drawable_index);
			if (!visible) {
				return false;
			}
			const float opacity = model->GetDrawableOpacity(drawable_index) * model->GetModelOpacity();
			if (opacity <= 0.0f) {
				return false;
			}

			const Rect2 local_rect = renderer->get_drawable_local_rect(drawable_index);
			return local_rect.has_area() && local_rect.has_point(p_local_position);
		}
	}

	return false;
}

void Live2DUserModel::update_model_parameters(float p_delta_time, bool p_motion_updated) {
	ERR_FAIL_COND(!model);

	// Snapshot the user parameter input before applying effects.
	model->SaveParameters();

	const Csm::csmFloat32 dt = p_delta_time;

	// CubismUpdateOrder_EyeBlink
	if (eye_blink != nullptr && eye_blink_enabled && !p_motion_updated) {
		eye_blink->UpdateParameters(model, dt);
	}
	if (eye_blink != nullptr && eye_blink_scale < 1.0f) {
		for (const Csm::CubismId *id : eye_blink_ids) {
			model->SetParameterValue(id, model->GetParameterValue(id) * eye_blink_scale);
		}
	}
	// CubismUpdateOrder_Expression
	if (true) {
		// Always use the SDK-like expression blending right now.
		_update_expression(p_delta_time);
	}
	// CubismUpdateOrder_Look
	if (look != nullptr) {
		// Keep the drag smoothing current so re-enabling look does not snap.
		drag_manager->Update(dt);
		if (look_enabled) {
			look->UpdateParameters(model, drag_manager->GetX(), drag_manager->GetY());
		}
	}
	// CubismUpdateOrder_Breath
	if (breath != nullptr && breath_enabled) {
		breath->UpdateParameters(model, dt);
	}
	// CubismUpdateOrder_Physics
	if (physics != nullptr) {
		physics->Evaluate(model, dt);
	}
	// CubismUpdateOrder_LipSync
	if (true) {
		// Scalar rms lip-sync only for now.
		for (const Csm::CubismId *id : lip_sync_ids) {
			model->AddParameterValue(id, lip_sync_value * lip_sync_scale, lip_sync_weight);
		}
	}
	// CubismUpdateOrder_Pose
	if (pose != nullptr) {
		pose->UpdateParameters(model, dt);
	}
}

void Live2DUserModel::update_model_state() {
	ERR_FAIL_COND(!model);
	model->Update();

	// Restore the parameter input so effects never accumulate across frames.
	model->LoadParameters();
}

void Live2DUserModel::delete_renderer() {
	if (renderer) {
		memdelete(renderer);
		renderer = nullptr;
	}
}

void Live2DUserModel::create_renderer(const Live2DRenderContext &p_context) {
	ERR_FAIL_COND(!model);

	delete_renderer();

	renderer = memnew(Live2DRenderer(p_context, *model));
	ERR_FAIL_COND(!renderer);
}

void Live2DUserModel::update_mask_size(const Vector2i &p_size) {
	ERR_FAIL_COND(!renderer);
	renderer->update_mask_size(p_size);
}

void Live2DUserModel::set_mvp_matrix(Csm::CubismMatrix44 &p_matrix) {
	ERR_FAIL_COND(!model);
	ERR_FAIL_COND(!renderer);

	Csm::CubismMatrix44 mvp(p_matrix);
	mvp.MultiplyByMatrix(model_matrix);

	renderer->set_mvp_matrix(&mvp);
}

void Live2DUserModel::update_masks() {
	ERR_FAIL_COND(!model);
	ERR_FAIL_COND(!renderer);

	renderer->update_masks(*model);
}

void Live2DUserModel::pre_draw() {
	ERR_FAIL_COND(!renderer);
	renderer->pre_draw();
}

void Live2DUserModel::draw() {
	ERR_FAIL_COND(!model);
	ERR_FAIL_COND(!renderer);

	renderer->draw_model(*model);
}

void Live2DUserModel::post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const RID &p_root_viewport_rid) {
	ERR_FAIL_COND(!model);
	ERR_FAIL_COND(!renderer);
	renderer->post_draw(*model, p_local_to_viewport, p_visible_rect, p_root_viewport_rid);
}

Rect2 Live2DUserModel::get_local_rect() const {
	if (!renderer) {
		return Rect2();
	}
	return renderer->get_local_rect();
}

void Live2DUserModel::get_model_parameter_ids(PackedStringArray &r_parameter_ids) const {
	r_parameter_ids.clear();
	if (!model) {
		return;
	}

	const Csm::csmInt32 count = model->GetParameterCount();
	for (Csm::csmInt32 i = 0; i < count; ++i) {
		const Csm::CubismId *id = model->GetParameterId(i);
		if (!id) {
			continue;
		}
		r_parameter_ids.append(String::utf8(id->GetString().GetRawString()));
	}
}

void Live2DUserModel::set_model_parameter_value(const String &p_parameter_id, float p_value, float p_weight) {
	if (!model || p_parameter_id.is_empty()) {
		return;
	}

	const CharString utf8 = p_parameter_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return;
	}

	model->SetParameterValue(id, p_value, CLAMP(p_weight, 0.0f, 1.0f));
}

void Live2DUserModel::set_model_opacity(float p_opacity) {
	if (!model) {
		return;
	}

	model->SetModelOpacity(CLAMP(p_opacity, 0.0f, 1.0f));
}

float Live2DUserModel::get_model_opacity() const {
	if (!model) {
		return 1.0f;
	}

	return model->GetModelOpacity();
}

void Live2DUserModel::set_model_eye_blink_scale(float p_scale) {
	eye_blink_scale = CLAMP(p_scale, 0.0f, 1.0f);
}

float Live2DUserModel::get_model_eye_blink_scale() const {
	return eye_blink_scale;
}

void Live2DUserModel::set_model_lip_sync_scale(float p_scale) {
	lip_sync_scale = CLAMP(p_scale, 0.0f, 1.0f);
}

float Live2DUserModel::get_model_lip_sync_scale() const {
	return lip_sync_scale;
}

void Live2DUserModel::set_model_lip_sync_value(float p_value) {
	lip_sync_value = CLAMP(p_value, 0.0f, 1.0f);
}

float Live2DUserModel::get_model_lip_sync_value() const {
	return lip_sync_value;
}

void Live2DUserModel::set_model_lip_sync_weight(float p_weight) {
	lip_sync_weight = CLAMP(p_weight, 0.0f, 1.0f);
}

float Live2DUserModel::get_model_lip_sync_weight() const {
	return lip_sync_weight;
}

float Live2DUserModel::get_model_parameter_value(const String &p_parameter_id) const {
	if (!model || p_parameter_id.is_empty()) {
		return 0.0f;
	}

	const CharString utf8 = p_parameter_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return 0.0f;
	}

	return model->GetParameterValue(id);
}

bool Live2DUserModel::get_model_parameter_range(const String &p_parameter_id, float &r_min, float &r_max) const {
	if (!model || p_parameter_id.is_empty()) {
		return false;
	}

	const CharString utf8 = p_parameter_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return false;
	}

	const Csm::csmInt32 count = model->GetParameterCount();
	for (Csm::csmInt32 i = 0; i < count; ++i) {
		const Csm::CubismId *pi = model->GetParameterId(i);
		if (pi == id) {
			r_min = model->GetParameterMinimumValue(i);
			r_max = model->GetParameterMaximumValue(i);
			return true;
		}
	}

	return false;
}

float Live2DUserModel::get_model_parameter_default_value(const String &p_parameter_id) const {
	if (!model || p_parameter_id.is_empty()) {
		return 0.0f;
	}

	const CharString utf8 = p_parameter_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return 0.0f;
	}

	const Csm::csmInt32 count = model->GetParameterCount();
	for (Csm::csmInt32 i = 0; i < count; ++i) {
		const Csm::CubismId *pi = model->GetParameterId(i);
		if (pi == id) {
			return model->GetParameterDefaultValue(i);
		}
	}

	return 0.0f;
}

void Live2DUserModel::get_model_part_ids(PackedStringArray &r_out_ids) const {
	r_out_ids.clear();
	if (!model) {
		return;
	}

	const Csm::csmInt32 count = model->GetPartCount();
	for (Csm::csmInt32 i = 0; i < count; ++i) {
		const Csm::CubismId *id = model->GetPartId(static_cast<Csm::csmUint32>(i));
		if (!id) {
			continue;
		}
		r_out_ids.append(String::utf8(id->GetString().GetRawString()));
	}
}

void Live2DUserModel::set_model_part_visible(const String &p_part_id, bool p_visible) {
	if (!model || p_part_id.is_empty()) {
		return;
	}

	const CharString utf8 = p_part_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return;
	}

	const Csm::csmInt32 parameter_index = model->GetParameterIndex(id);
	if (parameter_index == -1) {
		return;
	}

	model->SetParameterValue(parameter_index, p_visible ? 1.0f : 0.0f);
}

void Live2DUserModel::set_model_part_opacity(const String &p_part_id, float p_value) {
	if (!model || p_part_id.is_empty()) {
		return;
	}

	const CharString utf8 = p_part_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return;
	}

	model->SetPartOpacity(id, p_value);
}

float Live2DUserModel::get_model_part_opacity(const String &p_part_id) const {
	if (!model || p_part_id.is_empty()) {
		return 0.0f;
	}

	const CharString utf8 = p_part_id.utf8();
	const Csm::CubismId *id = Csm::CubismFramework::GetIdManager()->GetId(utf8.get_data());
	if (!id) {
		return 0.0f;
	}

	return model->GetPartOpacity(id);
}

void Live2DUserModel::ExpressionState::update_fade_weight(float p_time_seconds) {
	if (params.is_empty()) {
		fade_weight = 0.0f;
		return;
	}

	if (is_triggered_fade_out) {
		start_fade_out(p_time_seconds);
	}

	const float fade_in = fade_in_seconds == 0.0f
			? 1.0f
			: Csm::CubismMath::GetEasingSine((p_time_seconds - fade_in_start_time) / fade_in_seconds);

	const float fade_out = (fade_out_seconds == 0.0f || fade_out_end_time < 0.0f)
			? 1.0f
			: Csm::CubismMath::GetEasingSine((fade_out_end_time - p_time_seconds) / fade_out_seconds);

	fade_weight = fade_in * fade_out;
}

void Live2DUserModel::ExpressionState::start_fade_out(float p_time_seconds) {
	is_triggered_fade_out = true;

	const float end_time = p_time_seconds + fade_out_seconds;
	if (fade_out_end_time < 0.0f || end_time < fade_out_end_time) {
		fade_out_end_time = end_time;
	}
}

void Live2DUserModel::_update_expression(float p_delta_time) {
	expression_time_seconds += p_delta_time;

	if (current_expression_state.params.is_empty() && previous_expression_state.params.is_empty()) {
		return;
	}

	previous_expression_state.update_fade_weight(expression_time_seconds);
	current_expression_state.update_fade_weight(expression_time_seconds);

	Vector<ExpressionParameterValue> parameter_values;

	// CubismExpressionMotion::CalculateExpressionParameters
	auto make_parameter_value = [this](const ExpressionParameter &p_param) {
		ExpressionParameterValue value;
		value.parameter_id = p_param.parameter_id;
		value.overwrite_value = get_model_parameter_value(p_param.parameter_id);

		if (p_param.blend_type == "Multiply") {
			value.multiply_value = p_param.value;
		} else if (p_param.blend_type == "Overwrite") {
			value.overwrite_value = p_param.value;
		} else {
			value.additive_value = p_param.value;
		}
		return value;
	};

	if (previous_expression_state.fade_weight > 0.0f) {
		for (const ExpressionParameter &param : previous_expression_state.params) {
			parameter_values.push_back(make_parameter_value(param));
		}
	}

	if (current_expression_state.fade_weight > 0.0f) {
		const float fade_weight = current_expression_state.fade_weight;
		Vector<String> current_parameter_ids;

		for (const ExpressionParameter &param : current_expression_state.params) {
			current_parameter_ids.push_back(param.parameter_id);

			const ExpressionParameterValue new_value = make_parameter_value(param);

			int index = -1;
			for (int i = 0; i < parameter_values.size(); ++i) {
				if (parameter_values[i].parameter_id == param.parameter_id) {
					index = i;
					break;
				}
			}

			if (index < 0) {
				parameter_values.push_back(new_value);
				continue;
			}

			ExpressionParameterValue *values = parameter_values.ptrw();
			values[index].additive_value = Math::lerp(values[index].additive_value, new_value.additive_value, fade_weight);
			values[index].multiply_value = Math::lerp(values[index].multiply_value, new_value.multiply_value, fade_weight);
			values[index].overwrite_value = Math::lerp(values[index].overwrite_value, new_value.overwrite_value, fade_weight);
		}

		for (int i = 0; i < parameter_values.size(); ++i) {
			if (current_parameter_ids.find(parameter_values[i].parameter_id) >= 0) {
				continue;
			}

			ExpressionParameterValue *values = parameter_values.ptrw();
			const float model_value = get_model_parameter_value(values[i].parameter_id);
			values[i].additive_value = Math::lerp(values[i].additive_value, 0.0f, fade_weight);
			values[i].multiply_value = Math::lerp(values[i].multiply_value, 1.0f, fade_weight);
			values[i].overwrite_value = Math::lerp(values[i].overwrite_value, model_value, fade_weight);
		}
	}

	const float expression_weight = MIN(previous_expression_state.fade_weight + current_expression_state.fade_weight, 1.0f);

	for (const ExpressionParameterValue &value : parameter_values) {
		const float final_value = (value.overwrite_value + value.additive_value) * value.multiply_value;
		set_model_parameter_value(value.parameter_id, final_value, expression_weight);
	}

	if (!previous_expression_state.params.is_empty() && previous_expression_state.fade_weight <= 0.0f) {
		previous_expression_state = ExpressionState{};
	}
}

StringName Live2DUserModel::get_current_expression_name() const {
	return current_expression_state.name;
}

void Live2DUserModel::start_expression(const StringName &p_name, const Vector<ExpressionParameter> &p_params, float p_fade_in, float p_fade_out) {
	if (current_expression_state.name == p_name) {
		current_expression_state.fade_weight = 0.0f;
		current_expression_state.fade_in_start_time = expression_time_seconds;
		current_expression_state.fade_out_end_time = -1.0f;
		current_expression_state.is_triggered_fade_out = false;
		return;
	}

	if (!previous_expression_state.params.is_empty() && previous_expression_state.name == p_name) {
		previous_expression_state = ExpressionState{};
	}

	if (!current_expression_state.params.is_empty()) {
		current_expression_state.start_fade_out(expression_time_seconds);
		previous_expression_state = current_expression_state;
	}

	current_expression_state = ExpressionState{};
	current_expression_state.name = p_name;
	current_expression_state.params = p_params;
	current_expression_state.fade_weight = 0.0f;
	current_expression_state.fade_in_seconds = MAX(p_fade_in, 0.001f);
	current_expression_state.fade_out_seconds = MAX(p_fade_out, 0.001f);
	current_expression_state.fade_in_start_time = expression_time_seconds;
}

void Live2DUserModel::stop_expression() {
	if (!current_expression_state.params.is_empty()) {
		current_expression_state.start_fade_out(expression_time_seconds);
		previous_expression_state = current_expression_state;
		current_expression_state = ExpressionState{};
	}
}
