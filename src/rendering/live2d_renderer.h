#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/vector4.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/templates/vector.h"
#include "core/variant/variant.h"
#include "scene/resources/material.h"
#endif

#include "live2d_clipping_manager.h"

#include <CubismFramework.hpp>
#include <Math/CubismMatrix44.hpp>
#include <Model/CubismModel.hpp>

class Live2DBlendTarget;

struct Live2DRenderContext {
	RID base_rid;

	Vector<RID> drawable_mask_viewport_rids;
	Vector<RID> drawable_mask_container_rids;
	Vector<RID> offscreen_mask_viewport_rids;
	Vector<RID> offscreen_mask_container_rids;

	RID blend_viewport_rid;
	RID blend_container_rid;
	Vector<RID> offscreen_viewport_rids;
	Vector<RID> offscreen_container_rids;

	Vector<RID> texture_rids;

	RID get_texture_rid(int32_t p_index) const {
		if (p_index < 0 || p_index >= texture_rids.size()) {
			return RID();
		}
		return texture_rids[p_index];
	}
};

struct Live2DRectAccumulator {
	Vector2 min;
	Vector2 max;
	bool valid = false;

	void reset() { valid = false; }

	void add(const Vector2 &p_point) {
		if (!valid) {
			min = p_point;
			max = p_point;
			valid = true;
			return;
		}
		min = min.min(p_point);
		max = max.max(p_point);
	}

	void add(const Rect2 &p_rect) {
		add(p_rect.position);
		add(p_rect.get_end());
	}

	Rect2 rect() const { return Rect2(min, max - min); }
};

class Live2DRenderer {
public:
	static constexpr int32_t DEFAULT_MASK_SIZE = 512;

	struct DrawableRenderData {
		int32_t drawable_index = -1;
		int32_t parent_offscreen_index = -1;
		int32_t draw_index = 0;

		RID canvas_item_rid;
		RID texture_rid;
		RID mesh_rid;

		Ref<ShaderMaterial> material;
		mutable Vector4 multiply_color;
		mutable Vector4 screen_color;

		bool operator<(const DrawableRenderData &p_other) const {
			if (draw_index != p_other.draw_index) {
				return draw_index < p_other.draw_index;
			}
			return drawable_index < p_other.drawable_index;
		}
	};

	struct OffscreenRenderData {
		int32_t offscreen_index = -1;
		int32_t parent_offscreen_index = -1;
		int32_t draw_index = 0;

		RID offscreen_viewport_rid;
		RID offscreen_container_rid;
		RID output_rid;

		Ref<ShaderMaterial> material;
		mutable Vector4 multiply_color;
		mutable Vector4 screen_color;

		Live2DRectAccumulator local_rect_accumulator;
	};

	struct MaskSourceRenderData {
		int32_t drawable_index = -1;

		RID canvas_item_rid;
		RID texture_rid;
		RID mesh_rid;
	};

	struct ClippingHolder {
		int32_t mask_viewport_index = -1;

		Vector<MaskSourceRenderData> sources;

		Ref<ShaderMaterial> material;
		Vector<Ref<ShaderMaterial>> target_materials;
	};

	struct MaskRenderState {
		Live2DClippingManager *manager = nullptr;

		Vector<ClippingHolder> holders;

		Vector<RID> background_rids;
		Vector<RID> texture_rids;

		bool target_valid = false;
	};

private:
	const Live2DRenderContext render_context;

	const Csm::CubismModelMultiplyAndScreenColor &multiply_and_screen_color;

	PackedFloat32Array mvp_matrix;

	Vector<DrawableRenderData> drawables;
	Vector<OffscreenRenderData> offscreens;

	Vector<int32_t> prev_render_orders;
	Vector<int32_t> prev_offscreen_pass_orders;
	Vector<int32_t> offscreen_pass_orders;

	MaskRenderState drawable_masks;
	MaskRenderState offscreen_masks;

	Live2DBlendTarget *blend_target = nullptr;

	Live2DRectAccumulator local_rect_accumulator;

	RID model_output_rid;

	void _setup_render_parents(Csm::CubismModel &p_model, Vector<int32_t> &r_offscreen_parents, Vector<int32_t> &r_drawable_parents);

	void _release_masks(MaskRenderState &r_state);
	void _build_masks(Csm::CubismModel &p_model, MaskRenderState &r_state, const Vector<RID> &p_viewport_rids, const Vector<RID> &p_container_rids);

	void _update_mask_sources(Csm::CubismModel &p_model, MaskRenderState &r_state, Csm::Rendering::CubismRenderer::DrawableObjectType p_type);
	void _update_mask_texture(MaskRenderState &r_state, const Vector<RID> &p_viewport_rids);

	void _mat_set_clip_params(const Ref<ShaderMaterial> &p_material, const Live2DClippingContext *p_context, const Transform2D &p_transform = Transform2D());
	void _mat_set_color_params(const Ref<ShaderMaterial> &p_material, const Vector4 &p_multiply_color, const Vector4 &p_screen_color);
	void _mat_update_color_params(const Ref<ShaderMaterial> &p_material, const Vector4 &p_multiply_color, const Vector4 &p_screen_color, Vector4 &r_cached_multiply_color, Vector4 &r_cached_screen_color);

	void _release_offscreens();
	void _build_offscreens(Csm::CubismModel &p_model, const Vector<int32_t> &p_offscreen_parents);

	void _sort_offscreen_pass_orders();
	void _sort_offscreen_viewports(const RID &p_root_viewport_rid);
	void _render_offscreens(Csm::CubismModel &p_model, const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect);

	void _release_drawables();
	void _build_drawables(Csm::CubismModel &p_model, const Vector<int32_t> &p_drawable_parents);

	void _cache_render_orders(const Csm::csmInt32 *p_render_orders, int32_t p_total_count);
	void _update_render_orders(Csm::CubismModel &p_model);

	void _render_drawable(Csm::CubismModel &p_model, const DrawableRenderData &p_drawable);

public:
	Live2DRenderer(const Live2DRenderContext &p_context, Csm::CubismModel &p_model);
	virtual ~Live2DRenderer();

	void update_mask_size(const Vector2i &p_size);

	void update_masks(Csm::CubismModel &p_model);

	void set_mvp_matrix(Csm::CubismMatrix44 *p_matrix);

	void pre_draw();
	void draw_model(Csm::CubismModel &p_model);
	void post_draw(Csm::CubismModel &p_model, const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const RID &p_root_viewport_rid);

	Rect2 get_local_rect() const;
	Rect2 get_drawable_local_rect(int32_t p_drawable_index) const;
};
