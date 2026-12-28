#include "live2d_model_controller.h"

#include "live2d_expression.h"
#include "live2d_model_instance.h"
#include "live2d_motion.h"
#include "live2d_user_model.h"

namespace {
// Animation::is_greater_or_equal_approx
bool _is_greater_or_equal_approx(double p_a, double p_b) {
	return p_a > p_b || Math::is_equal_approx(p_a, p_b);
}

// Motion names are prefixed by their group name.
bool _is_in_groups(const StringName &p_name, const PackedStringArray &p_groups) {
	for (String group : p_groups) {
		if (String(p_name).begins_with(group + "_")) {
			return true;
		}
	}
	return false;
}
} //namespace

void Live2DModelController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_model_path", "model_path"), &Live2DModelController::set_model_path);
	ClassDB::bind_method(D_METHOD("get_model_path"), &Live2DModelController::get_model_path);

	ClassDB::bind_method(D_METHOD("set_loop_groups", "groups"), &Live2DModelController::set_loop_groups);
	ClassDB::bind_method(D_METHOD("get_loop_groups"), &Live2DModelController::get_loop_groups);

	ClassDB::bind_method(D_METHOD("set_motion_sound_enabled", "enabled"), &Live2DModelController::set_motion_sound_enabled);
	ClassDB::bind_method(D_METHOD("get_motion_sound_enabled"), &Live2DModelController::get_motion_sound_enabled);

	ClassDB::bind_method(D_METHOD("play_expression", "name"), &Live2DModelController::play_expression);
	ClassDB::bind_method(D_METHOD("stop_expression"), &Live2DModelController::stop_expression);

	ClassDB::bind_method(D_METHOD("play_motion", "name", "custom_blend"), &Live2DModelController::play_motion, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("stop_motion"), &Live2DModelController::stop_motion);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "model_path"), "set_model_path", "get_model_path");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "loop_groups"), "set_loop_groups", "get_loop_groups");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "motion_sound_enabled"), "set_motion_sound_enabled", "get_motion_sound_enabled");
}

bool Live2DModelController::_set(const StringName &p_name, const Variant &p_value) {
	const String key = p_name;

	if (key == "current_expression") {
		const StringName expression_name = p_value;
		if (expression_name.is_empty()) {
			stop_expression();
		} else {
			play_expression(expression_name);
		}
		return true;
	}

	if (key == "current_motion") {
		const StringName motion_name = p_value;
		if (motion_name.is_empty()) {
			stop_motion();
		} else {
			play_motion(motion_name);
		}
		return true;
	}

	return false;
}

bool Live2DModelController::_get(const StringName &p_name, Variant &r_ret) const {
	const String key = p_name;

	if (key == "current_expression") {
		Live2DModelInstance *model = _get_model();
		if (model && model->user_model) {
			r_ret = model->user_model->get_current_expression_name();
			return true;
		}
		r_ret = StringName();
		return true;
	}

	if (key == "current_motion") {
		Live2DModelInstance *model = _get_model();
		if (model && model->animation_player && model->animation_player->is_playing()) {
			r_ret = StringName(model->animation_player->get_current_animation());
			return true;
		}
		r_ret = StringName();
		return true;
	}

	return false;
}

void Live2DModelController::_get_property_list(List<PropertyInfo> *p_list) const {
	String expression_names;
	String motion_names;

	Live2DModelInstance *model = _get_model();
	if (model && model->animation_player) {
#ifdef GDEXTENSION
		const PackedStringArray list = model->animation_player->get_animation_list();
#elif defined(GODOT_MODULE)
		List<StringName> list;
		model->animation_player->get_animation_list(&list);
#endif

		Vector<String> animation_names;
		for (const StringName &E : list) {
			animation_names.push_back(E);
		}

		for (const String &animation_name : animation_names) {
			const Ref<Animation> animation = model->animation_player->get_animation(animation_name);
			if (animation.is_null()) {
				continue;
			}

			if (Ref<Live2DExpression>(animation).is_valid()) {
				if (!animation_name.is_empty()) {
					expression_names += ",";
				}
				expression_names += animation_name;
			}
			if (Ref<Live2DMotion>(animation).is_valid()) {
				if (!animation_name.is_empty()) {
					motion_names += ",";
				}
				motion_names += animation_name;
			}
		}
	}

	p_list->push_back(PropertyInfo(Variant::STRING_NAME, "current_expression", PROPERTY_HINT_ENUM, expression_names, PROPERTY_USAGE_EDITOR));
	p_list->push_back(PropertyInfo(Variant::STRING_NAME, "current_motion", PROPERTY_HINT_ENUM, motion_names, PROPERTY_USAGE_EDITOR));
}

void Live2DModelController::set_model_path(const NodePath &p_model_path) {
	if (model_path == p_model_path) {
		return;
	}
	model_path = p_model_path;

	notify_property_list_changed();
}

NodePath Live2DModelController::get_model_path() const {
	return model_path;
}

void Live2DModelController::set_loop_groups(const PackedStringArray &p_groups) {
	if (loop_groups == p_groups) {
		return;
	}
	loop_groups = p_groups;

	Live2DModelInstance *model = _get_model();
	if (!model || !model->animation_player || !model->animation_player->is_playing()) {
		return;
	}

	const StringName current = model->animation_player->get_current_animation();
	const Ref<Live2DMotion> motion = model->animation_player->get_animation(current);
	if (motion.is_null()) {
		return;
	}

	const bool loop = _is_in_groups(current, loop_groups) && motion->is_loop_allowed();
	motion->set_loop_mode(loop ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
}

void Live2DModelController::set_motion_sound_enabled(bool p_enabled) {
	if (motion_sound_enabled == p_enabled) {
		return;
	}
	motion_sound_enabled = p_enabled;

	if (!motion_sound_enabled) {
		Live2DModelInstance *model = _get_model();
		if (model) {
			model->_stop_motion_sound();
		}
	}
}

bool Live2DModelController::get_motion_sound_enabled() const {
	return motion_sound_enabled;
}

PackedStringArray Live2DModelController::get_loop_groups() const {
	return loop_groups;
}

Live2DModelInstance *Live2DModelController::_get_model() const {
	return Object::cast_to<Live2DModelInstance>(get_node_or_null(model_path));
}

Vector<Live2DUserModel::ExpressionParameter> Live2DModelController::_parse_expression_parameters(const Ref<Live2DExpression> &p_expression) const {
	Vector<Live2DUserModel::ExpressionParameter> params;

	const Dictionary blend_modes = p_expression->get_blend_modes();
	for (int32_t i = 0; i < p_expression->get_track_count(); ++i) {
		if (p_expression->track_get_type(i) != Animation::TYPE_VALUE) {
			continue;
		}

		const String property = String(p_expression->track_get_path(i).get_concatenated_subnames());
		if (!property.begins_with("Parameter/")) {
			continue;
		}
		const String id = property.trim_prefix("Parameter/");
		if (id.is_empty()) {
			continue;
		}

		Live2DUserModel::ExpressionParameter param;
		param.parameter_id = id;
		param.blend_type = blend_modes.get(id, "Add");
		param.value = float(p_expression->track_get_key_value(i, 0));

		params.push_back(param);
	}

	return params;
}

void Live2DModelController::play_expression(const StringName &p_name) {
	Live2DModelInstance *model = _get_model();
	if (!model || !model->user_model) {
		return;
	}

	ERR_FAIL_COND(!model->animation_player);
	const Ref<Animation> animation = model->animation_player->get_animation(p_name);
	if (animation.is_null()) {
		return;
	}

	const Ref<Live2DExpression> expression = animation;
	if (expression.is_null()) {
		ERR_PRINT_ED(vformat("[GDLive2D] Animation '%s' is not a Live2DExpression.", p_name));
		return;
	}

	const auto params = _parse_expression_parameters(expression);
	model->user_model->start_expression(
			p_name,
			params,
			MAX(expression->get_fade_in_time(), 0.001f),
			MAX(expression->get_fade_out_time(), 0.001f));

	notify_property_list_changed();
}

void Live2DModelController::stop_expression() {
	Live2DModelInstance *model = _get_model();
	if (!model || !model->user_model) {
		return;
	}

	model->user_model->stop_expression();

	notify_property_list_changed();
}

void Live2DModelController::play_motion(const StringName &p_name, double p_custom_blend) {
	Live2DModelInstance *model = _get_model();
	if (!model) {
		return;
	}

	ERR_FAIL_COND(!model->animation_player);
	const Ref<Animation> animation = model->animation_player->get_animation(p_name);
	if (animation.is_null()) {
		return;
	}

	const Ref<Live2DMotion> motion = animation;
	if (motion.is_null()) {
		ERR_PRINT_ED(vformat("[GDLive2D] Animation '%s' is not a Live2DMotion.", p_name));
		return;
	}

	const bool loop = _is_in_groups(p_name, loop_groups) && motion->is_loop_allowed();
	motion->set_loop_mode(loop ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);

	const double custom_blend = _is_greater_or_equal_approx(p_custom_blend, 0.0) ? p_custom_blend : motion->get_fade_in_time();
	model->animation_player->play(p_name, custom_blend);

	if (motion_sound_enabled) {
		model->_play_motion_sound(p_name);
	}

	notify_property_list_changed();
}

void Live2DModelController::stop_motion() {
	Live2DModelInstance *model = _get_model();
	if (!model || !model->animation_player) {
		return;
	}

	model->animation_player->stop(true);

	if (motion_sound_enabled) {
		model->_stop_motion_sound();
	}

	notify_property_list_changed();
}
