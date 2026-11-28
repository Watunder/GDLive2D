#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/variant.hpp>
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
	RID mask_viewport_rid;
	RID mask_container_rid;
	RID blend_viewport_rid;
	RID blend_container_rid;
	Vector<RID> texture_rids;

	RID get_texture_rid(int32_t p_index) const {
		if (p_index < 0 || p_index >= static_cast<int32_t>(texture_rids.size())) {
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
		bool masked = false;

		RID canvas_item_rid;
		RID texture_rid;
		RID mesh_rid;
	};

	struct MaskSourceRenderData {
		int32_t context_index = -1;
		int32_t drawable_index = -1;

		RID canvas_item_rid;
		RID texture_rid;
		RID mesh_rid;
	};

private:
	const Live2DRenderContext render_context;

	PackedFloat32Array mvp_matrix;

	Vector<DrawableRenderData> drawables;

	Live2DClippingManager *clipping_manager = nullptr;
	Vector<MaskSourceRenderData> mask_sources;

	Live2DBlendTarget *blend_target = nullptr;

	Live2DRectAccumulator local_rect_accumulator;

	RID model_output_rid;

	RID mask_background_rid;
	RID mask_texture_rid;

	struct SharedShaderMaterial {
		Ref<ShaderMaterial> material;
		bool masked = false;
	};
	Vector<SharedShaderMaterial> shared_materials;

	Ref<ShaderMaterial> _get_material(const Ref<Shader> &p_shader, bool p_masked);

	bool _has_mask_target() const;

	void _release_masks();
	void _build_masks(Csm::CubismModel &p_model);

	void _update_mask_texture();
	void _update_mask_sources(Csm::CubismModel &p_model);

	void _release_drawables();
	void _build_drawables(Csm::CubismModel &p_model);

	void _render_drawable(Csm::CubismModel &p_model, int32_t p_drawable_index);

public:
	Live2DRenderer(const Live2DRenderContext &p_context, Csm::CubismModel &p_model, int32_t p_mask_viewport_count = 1);
	virtual ~Live2DRenderer();

	void update_mask_size(const Vector2i &p_size);

	void update_masks(Csm::CubismModel &p_model);

	void set_mvp_matrix(Csm::CubismMatrix44 *p_matrix);

	void pre_draw();
	void draw_model(Csm::CubismModel &p_model);
	void post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect);

	Rect2 get_local_rect() const;
};
