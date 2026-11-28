#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/variant/variant.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/variant/variant.h"
#endif

struct Live2DRenderContext;

class Live2DBlendTarget {
private:
	const RID blend_viewport_rid;
	const RID blend_container_rid;
	const RID output_rid;

	bool _has_target() const;

public:
	Live2DBlendTarget(const Live2DRenderContext &p_context, const RID &p_output_rid);

	RID get_drawable_parent_rid() const { return blend_container_rid; }

	void post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const Rect2 &p_local_rect);
};
