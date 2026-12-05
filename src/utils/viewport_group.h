#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/variant/variant.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/variant/variant.h"
#include "scene/2d/node_2d.h"
#include "scene/main/viewport.h"
#endif

struct ViewportGroup {
	Vector<SubViewport *> viewports;
	Vector<Node2D *> containers;

	void add_viewport_to_node(Node *p_parent, const String &p_viewport_name, const String &p_container_name, const Vector2i &p_size = Vector2i(2, 2));
	void queue_free_last_viewport();

	void set_viewport_active(bool p_active, SubViewport::UpdateMode p_mode = SubViewport::UpdateMode::UPDATE_ALWAYS);
	void set_viewport_size(const Vector2i &p_size);

	void sync_viewport_configs(Viewport *p_viewport);

	RID get_viewport_rid(int32_t p_index) const { return viewports[p_index]->get_viewport_rid(); }
	RID get_container_rid(int32_t p_index) const { return containers[p_index]->get_canvas_item(); }

	bool is_empty() const { return viewports.is_empty(); }
	int32_t size() const { return viewports.size(); }
};
