#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/node_path.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "scene/animation/animation_player.h"
#include "scene/main/node.h"
#endif

#include "live2d_user_model.h"

class Live2DModelInstance;
class Live2DExpression;

class Live2DModelController : public Node {
	GDCLASS(Live2DModelController, Node);

private:
	NodePath model_path;
	PackedStringArray loop_groups = { "Idle" };
	bool motion_sound_enabled = true;

	Live2DModelInstance *_get_model() const;

	Vector<Live2DUserModel::ExpressionParameter> _parse_expression_parameters(const Ref<Live2DExpression> &p_expression) const;

protected:
	static void _bind_methods();
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;
	void _get_property_list(List<PropertyInfo> *p_list) const;

public:
	void set_model_path(const NodePath &p_model_path);
	NodePath get_model_path() const;

	void set_loop_groups(const PackedStringArray &p_groups);
	PackedStringArray get_loop_groups() const;

	void set_motion_sound_enabled(bool p_enabled);
	bool get_motion_sound_enabled() const;

	void play_expression(const StringName &p_name);
	void stop_expression();

	void play_motion(const StringName &p_name, double p_custom_blend = -1.0);
	void stop_motion();
};
