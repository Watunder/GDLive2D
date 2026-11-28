#include "live2d_blend_target.h"

#include "live2d_renderer.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/rendering_server.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "servers/rendering_server.h"
#endif

Live2DBlendTarget::Live2DBlendTarget(const Live2DRenderContext &p_context, const RID &p_output_rid) :
		blend_viewport_rid(p_context.blend_viewport_rid),
		blend_container_rid(p_context.blend_container_rid),
		output_rid(p_output_rid) {
}

bool Live2DBlendTarget::_has_target() const {
	ERR_FAIL_COND_V(!blend_viewport_rid.is_valid(), false);
	ERR_FAIL_COND_V(!blend_container_rid.is_valid(), false);
	return true;
}

void Live2DBlendTarget::post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const Rect2 &p_local_rect) {
	if (!_has_target()) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();

	if (!p_local_rect.has_area()) {
		rs->canvas_item_set_visible(output_rid, false);
		return;
	}

	Rect2 rect = p_local_to_viewport.xform(p_local_rect).grow(2.0f);
	if (p_visible_rect.has_area()) {
		rect = rect.intersection(p_visible_rect);
	}
	if (!rect.has_area()) {
		rs->canvas_item_set_visible(output_rid, false);
		rs->viewport_set_size(blend_viewport_rid, 2, 2);
		return;
	}

	constexpr float QUANT = 64.0f;
	const Vector2 qmin = (rect.position / QUANT).floor() * QUANT;
	const Vector2 qsize = (rect.get_end() / QUANT).ceil() * QUANT - qmin;
	const Vector2i target_size = Vector2i(qsize.max(Vector2(1.0f, 1.0f)));
	rs->viewport_set_size(blend_viewport_rid, target_size.x, target_size.y);

	rs->canvas_item_set_transform(blend_container_rid, Transform2D(0.0f, -qmin) * p_local_to_viewport);
	rs->canvas_item_set_transform(output_rid, p_local_to_viewport.affine_inverse() * Transform2D(0.0f, qmin));

	const RID texture_rid = rs->viewport_get_texture(blend_viewport_rid);
	if (!texture_rid.is_valid()) {
		return;
	}

	const Rect2 target_rect(Vector2(0, 0), Vector2(target_size));
	rs->canvas_item_set_visible(output_rid, true);
	rs->canvas_item_clear(output_rid);
	rs->canvas_item_add_texture_rect(output_rid, target_rect, texture_rid, false, Color(1, 1, 1, 1), false);
}
