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
}

void ViewportGroup::queue_free_last_viewport() {
	ERR_FAIL_COND(viewports.is_empty());
	const int32_t last = viewports.size() - 1;
	SubViewport *viewport = viewports[last];
	Node2D *container = containers[last];
	viewports.remove_at(last);
	containers.remove_at(last);
	if (container) {
		container->queue_free();
	}
	if (viewport) {
		viewport->queue_free();
	}
}

void ViewportGroup::set_viewport_active(bool p_active, SubViewport::UpdateMode p_mode) {
	const SubViewport::UpdateMode mode = p_active ? p_mode : SubViewport::UPDATE_DISABLED;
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

void ViewportGroup::sync_viewport_configs(Viewport *p_viewport) {
	if (!p_viewport) {
		return;
	}
	for (SubViewport *viewport : viewports) {
		if (!viewport) {
			continue;
		}
		if (viewport->get_msaa_2d() != p_viewport->get_msaa_2d()) {
			viewport->set_msaa_2d(p_viewport->get_msaa_2d());
		}
		if (viewport->is_using_hdr_2d() != p_viewport->is_using_hdr_2d()) {
			viewport->set_use_hdr_2d(p_viewport->is_using_hdr_2d());
		}
		if (viewport->is_snap_2d_transforms_to_pixel_enabled() != p_viewport->is_snap_2d_transforms_to_pixel_enabled()) {
			viewport->set_snap_2d_transforms_to_pixel(p_viewport->is_snap_2d_transforms_to_pixel_enabled());
		}
		if (viewport->is_snap_2d_vertices_to_pixel_enabled() != p_viewport->is_snap_2d_vertices_to_pixel_enabled()) {
			viewport->set_snap_2d_vertices_to_pixel(p_viewport->is_snap_2d_vertices_to_pixel_enabled());
		}
		if (viewport->get_default_canvas_item_texture_filter() != p_viewport->get_default_canvas_item_texture_filter()) {
			viewport->set_default_canvas_item_texture_filter(p_viewport->get_default_canvas_item_texture_filter());
		}
	}
}
