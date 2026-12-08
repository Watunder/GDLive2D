#include "viewport_group.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/world2d.hpp>
#elif defined(GODOT_MODULE)
#include "scene/resources/world_2d.h"
#endif

void ViewportGroup::add_viewport_to_node(Node *p_parent, const String &p_viewport_name, const String &p_container_name, const Vector2i &p_size) {
	SubViewport *viewport = memnew(SubViewport);
	viewport->set_name(p_viewport_name);
	viewport->set_size(p_size);
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	viewport->set_clear_mode(SubViewport::CLEAR_MODE_ALWAYS);
	viewport->set_transparent_background(true);
	viewport->set_disable_3d(true);

	Ref<World2D> world;
	world.instantiate();
	viewport->set_world_2d(world);
	p_parent->add_child(viewport, false, Node::INTERNAL_MODE_FRONT);

	Node2D *container = memnew(Node2D);
	container->set_name(p_container_name);
	viewport->add_child(container);

	viewports.push_back(viewport);
	containers.push_back(container);

	config_cache.synced = false;
}

void ViewportGroup::queue_free_last_viewport() {
	ERR_FAIL_COND(viewports.is_empty());

	const int32_t last = viewports.size() - 1;
	SubViewport *viewport = viewports[last];
	Node2D *container = containers[last];

	viewports.remove_at(last);
	containers.remove_at(last);

	config_cache.synced = false;

	if (container) {
		container->queue_free();
	}
	if (viewport) {
		viewport->queue_free();
	}
}

void ViewportGroup::set_viewport_enabled(bool p_enabled, SubViewport::UpdateMode p_mode) {
	const SubViewport::UpdateMode mode = p_enabled ? p_mode : SubViewport::UPDATE_DISABLED;
	for (SubViewport *viewport : viewports) {
		if (viewport && viewport->get_update_mode() != mode) {
			viewport->set_update_mode(mode);
		}
	}
}

void ViewportGroup::set_viewport_size(const Vector2i &p_size) {
	for (SubViewport *viewport : viewports) {
		if (viewport) {
			viewport->set_size(p_size);
		}
	}
}

Vector2i ViewportGroup::get_viewport_size() const {
	ERR_FAIL_COND_V(viewports.is_empty(), Vector2i());
	return viewports[0]->get_size();
}

RID ViewportGroup::get_viewport_rid(int32_t p_index) const {
	ERR_FAIL_INDEX_V(p_index, viewports.size(), RID());
	return viewports[p_index]->get_viewport_rid();
}

RID ViewportGroup::get_container_rid(int32_t p_index) const {
	ERR_FAIL_INDEX_V(p_index, containers.size(), RID());
	return containers[p_index]->get_canvas_item();
}

void ViewportGroup::sync_viewport_configs(Viewport *p_viewport) {
	if (!p_viewport) {
		return;
	}

	const Viewport::MSAA msaa_2d = p_viewport->get_msaa_2d();
	const bool hdr_2d = p_viewport->is_using_hdr_2d();
	const bool snap_2d_transforms = p_viewport->is_snap_2d_transforms_to_pixel_enabled();
	const bool snap_2d_vertices = p_viewport->is_snap_2d_vertices_to_pixel_enabled();
	const Viewport::DefaultCanvasItemTextureFilter default_texture_filter = p_viewport->get_default_canvas_item_texture_filter();

	const bool config_changed =
			msaa_2d != config_cache.msaa_2d ||
			hdr_2d != config_cache.hdr_2d ||
			snap_2d_transforms != config_cache.snap_2d_transforms ||
			snap_2d_vertices != config_cache.snap_2d_vertices ||
			default_texture_filter != config_cache.texture_filter;

	if (!config_changed && config_cache.synced && config_cache.viewport_count == viewports.size()) {
		return;
	}

	for (SubViewport *viewport : viewports) {
		ERR_CONTINUE(!viewport);
		viewport->set_msaa_2d(msaa_2d);
		viewport->set_use_hdr_2d(hdr_2d);
		viewport->set_snap_2d_transforms_to_pixel(snap_2d_transforms);
		viewport->set_snap_2d_vertices_to_pixel(snap_2d_vertices);
		viewport->set_default_canvas_item_texture_filter(default_texture_filter);
	}

	config_cache.msaa_2d = msaa_2d;
	config_cache.hdr_2d = hdr_2d;
	config_cache.snap_2d_transforms = snap_2d_transforms;
	config_cache.snap_2d_vertices = snap_2d_vertices;
	config_cache.texture_filter = default_texture_filter;
	config_cache.viewport_count = viewports.size();
	config_cache.synced = true;
}
