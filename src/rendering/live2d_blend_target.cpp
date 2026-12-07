#include "live2d_blend_target.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/rendering_server.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "servers/rendering_server.h"
#endif

#include "live2d_renderer.h"

Live2DBlendTarget::Live2DBlendTarget(const Live2DRenderContext &p_context, const RID &p_output_rid) :
		blend_viewport_rid(p_context.blend_viewport_rid),
		blend_container_rid(p_context.blend_container_rid),
		output_rid(p_output_rid),
		blend_target_valid(blend_viewport_rid.is_valid() && blend_container_rid.is_valid()) {
	if (!blend_target_valid) {
		ERR_PRINT_ED("[GDLive2D] Blend viewport is not configured; custom blending will be skipped.");
	}
}

void Live2DBlendTarget::post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const Rect2 &p_local_rect) {
	if (!blend_target_valid) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();

	const auto deactivate = [&rs, this]() {
		rs->canvas_item_set_visible(output_rid, false);
		rs->viewport_set_size(blend_viewport_rid, 2, 2);
		rs->viewport_set_update_mode(blend_viewport_rid, RenderingServer::VIEWPORT_UPDATE_DISABLED);
	};

	if (!p_local_rect.has_area()) {
		deactivate();
		return;
	}

	Rect2 rect = p_local_to_viewport.xform(p_local_rect).grow(2.0f);
	if (p_visible_rect.has_area()) {
		rect = rect.intersection(p_visible_rect);
	}
	if (!rect.has_area()) {
		deactivate();
		return;
	}

	constexpr float QUANT = 64.0f;
	const Vector2 qmin = (rect.position / QUANT).floor() * QUANT;
	const Vector2 qsize = (rect.get_end() / QUANT).ceil() * QUANT - qmin;
	const Vector2i target_size = Vector2i(qsize);
	if (target_size.x <= 0 || target_size.y <= 0) {
		deactivate();
		return;
	}
	rs->viewport_set_size(blend_viewport_rid, target_size.x, target_size.y);

	rs->canvas_item_set_transform(blend_container_rid, Transform2D(0.0f, -qmin) * p_local_to_viewport);
	rs->canvas_item_set_transform(output_rid, p_local_to_viewport.affine_inverse() * Transform2D(0.0f, qmin));

	const RID texture_rid = rs->viewport_get_texture(blend_viewport_rid);
	if (!texture_rid.is_valid()) {
		return;
	}

	rs->canvas_item_set_visible(output_rid, true);
	rs->canvas_item_clear(output_rid);
	rs->canvas_item_add_texture_rect(output_rid, Rect2(Vector2(), Vector2(target_size)), texture_rid);

	rs->viewport_set_update_mode(blend_viewport_rid, RenderingServer::VIEWPORT_UPDATE_ONCE);
}
