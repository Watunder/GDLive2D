#include "live2d_model_settings.h"

// Binds the setter/getter pair and registers the property with its hint.
#define LIVE2D_BIND_SETTING(p_type, p_name, p_hint_type, p_hint) \
	ClassDB::bind_method(D_METHOD("set_" #p_name, "value"), &Live2DModelSettings::set_##p_name); \
	ClassDB::bind_method(D_METHOD("get_" #p_name), &Live2DModelSettings::get_##p_name); \
	ADD_PROPERTY(PropertyInfo(p_type, #p_name, p_hint_type, p_hint), "set_" #p_name, "get_" #p_name);

void Live2DModelSettings::_bind_methods() {
	ADD_GROUP("EyeBlink", "eye_blink_");
	LIVE2D_BIND_SETTING(Variant::BOOL, eye_blink_enabled, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::FLOAT, eye_blink_interval, PROPERTY_HINT_RANGE, "0.0,20.0,0.01,or_greater,suffix:s")
	LIVE2D_BIND_SETTING(Variant::FLOAT, eye_blink_closing, PROPERTY_HINT_RANGE, "0.01,2.0,0.01,or_greater,suffix:s")
	LIVE2D_BIND_SETTING(Variant::FLOAT, eye_blink_closed, PROPERTY_HINT_RANGE, "0.01,2.0,0.01,or_greater,suffix:s")
	LIVE2D_BIND_SETTING(Variant::FLOAT, eye_blink_opening, PROPERTY_HINT_RANGE, "0.01,2.0,0.01,or_greater,suffix:s")

	ADD_GROUP("Look", "look_");
	LIVE2D_BIND_SETTING(Variant::BOOL, look_enabled, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::VECTOR3, look_angle, PROPERTY_HINT_RANGE, "-180,180,0.1,or_less,or_greater,suffix:°")
	LIVE2D_BIND_SETTING(Variant::FLOAT, look_body_angle_x, PROPERTY_HINT_RANGE, "-180,180,0.1,or_less,or_greater,suffix:°")
	LIVE2D_BIND_SETTING(Variant::VECTOR2, look_eye_ball, PROPERTY_HINT_RANGE, "-2,2,0.01,or_less,or_greater")

	ADD_GROUP("Breath", "breath_");
	LIVE2D_BIND_SETTING(Variant::BOOL, breath_enabled, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::VECTOR3, breath_angle_offset, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::VECTOR3, breath_angle_peak, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::VECTOR3, breath_angle_cycle, PROPERTY_HINT_RANGE, "0.01,30.0,0.01,or_greater,suffix:s")
	LIVE2D_BIND_SETTING(Variant::VECTOR3, breath_angle_weight, PROPERTY_HINT_RANGE, "0.0,1.0,0.01,or_less,or_greater")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_body_angle_x_offset, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_body_angle_x_peak, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_body_angle_x_cycle, PROPERTY_HINT_RANGE, "0.01,30.0,0.01,or_greater,suffix:s")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_body_angle_x_weight, PROPERTY_HINT_RANGE, "0.0,1.0,0.01,or_less,or_greater")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_breath_offset, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_breath_peak, PROPERTY_HINT_NONE, "")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_breath_cycle, PROPERTY_HINT_RANGE, "0.01,30.0,0.01,or_greater,suffix:s")
	LIVE2D_BIND_SETTING(Variant::FLOAT, breath_breath_weight, PROPERTY_HINT_RANGE, "0.0,1.0,0.01,or_less,or_greater")
}

#undef LIVE2D_BIND_SETTING
