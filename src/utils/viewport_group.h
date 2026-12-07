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
private:
	struct ConfigCache {
		bool synced = false;
		int32_t viewport_count = 0;

		Viewport::MSAA msaa_2d = Viewport::MSAA_DISABLED;
		bool hdr_2d = false;
		bool snap_2d_transforms = false;
		bool snap_2d_vertices = false;
		Viewport::DefaultCanvasItemTextureFilter texture_filter = Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST;
	};

	ConfigCache config_cache;

	Vector<SubViewport *> viewports;
	Vector<Node2D *> containers;

public:
	void add_viewport_to_node(Node *p_parent, const String &p_viewport_name, const String &p_container_name, const Vector2i &p_size = Vector2i(2, 2));
	void queue_free_last_viewport();

	void set_viewport_enabled(bool p_enabled, SubViewport::UpdateMode p_mode = SubViewport::UpdateMode::UPDATE_ALWAYS);

	void set_viewport_size(const Vector2i &p_size);
	Vector2i get_viewport_size() const;

	RID get_viewport_rid(int32_t p_index) const;
	RID get_container_rid(int32_t p_index) const;

	void sync_viewport_configs(Viewport *p_viewport);

	bool is_empty() const { return viewports.is_empty(); }
	int32_t size() const { return viewports.size(); }
};
