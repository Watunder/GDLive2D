#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/io/resource.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#endif

// Generates a same-value-guarded setter/getter pair for a field.
#define ADD_SETTING(p_type, p_name) \
	void set_##p_name(p_type p_value) { \
		if (p_value == p_name) { \
			return; \
		} \
		p_name = p_value; \
		emit_changed(); \
	} \
	p_type get_##p_name() const { \
		return p_name; \
	}

class Live2DModelSettings : public Resource {
	GDCLASS(Live2DModelSettings, Resource);

private:
	bool eye_blink_enabled = true;
	// Eye blink interval and closing, closed, opening durations, in seconds.
	float eye_blink_interval = 4.0f;
	float eye_blink_closing = 0.1f;
	float eye_blink_closed = 0.05f;
	float eye_blink_opening = 0.15f;

	bool look_enabled = true;
	// Look factor per angle axis, in degrees.
	Vector3 look_angle = Vector3(30.0f, 30.0f, -30.0f);
	float look_body_angle_x = 10.0f;
	Vector2 look_eye_ball = Vector2(1.0f, 1.0f);

	bool breath_enabled = true;
	// Breath offset, peak, cycle and weight per angle axis.
	Vector3 breath_angle_offset;
	Vector3 breath_angle_peak = Vector3(15.0f, 8.0f, 10.0f);
	Vector3 breath_angle_cycle = Vector3(6.5345f, 3.5345f, 5.5345f);
	Vector3 breath_angle_weight = Vector3(0.5f, 0.5f, 0.5f);
	float breath_body_angle_x_offset = 0.0f;
	float breath_body_angle_x_peak = 4.0f;
	float breath_body_angle_x_cycle = 15.5345f;
	float breath_body_angle_x_weight = 0.5f;
	float breath_breath_offset = 0.5f;
	float breath_breath_peak = 0.5f;
	float breath_breath_cycle = 3.2345f;
	float breath_breath_weight = 0.5f;

protected:
	static void _bind_methods();

public:
	ADD_SETTING(bool, eye_blink_enabled)
	ADD_SETTING(float, eye_blink_interval)
	ADD_SETTING(float, eye_blink_closing)
	ADD_SETTING(float, eye_blink_closed)
	ADD_SETTING(float, eye_blink_opening)

	ADD_SETTING(bool, look_enabled)
	ADD_SETTING(Vector3, look_angle)
	ADD_SETTING(float, look_body_angle_x)
	ADD_SETTING(Vector2, look_eye_ball)

	ADD_SETTING(bool, breath_enabled)
	ADD_SETTING(Vector3, breath_angle_offset)
	ADD_SETTING(Vector3, breath_angle_peak)
	ADD_SETTING(Vector3, breath_angle_cycle)
	ADD_SETTING(Vector3, breath_angle_weight)
	ADD_SETTING(float, breath_body_angle_x_offset)
	ADD_SETTING(float, breath_body_angle_x_peak)
	ADD_SETTING(float, breath_body_angle_x_cycle)
	ADD_SETTING(float, breath_body_angle_x_weight)
	ADD_SETTING(float, breath_breath_offset)
	ADD_SETTING(float, breath_breath_peak)
	ADD_SETTING(float, breath_breath_cycle)
	ADD_SETTING(float, breath_breath_weight)
};

#undef ADD_SETTING
