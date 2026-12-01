#include "live2d_renderer.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "core/io/marshalls.h"
#include "scene/resources/mesh.h"
#include "servers/rendering_server.h"
#endif

#include "live2d_blend_target.h"
#include "live2d_shader_library.h"

#include <Rendering/CubismClippingManager.hpp>
#include <Rendering/CubismRenderer.hpp>

#include <Rendering/CubismClippingManager.tpp>

// Stub implementation
void Csm::Rendering::CubismRenderer::StaticRelease() {}

using DrawableObjectType = Csm::Rendering::CubismRenderer::DrawableObjectType;

static void _encode_position(PackedByteArray &r_buffer, int32_t p_vertex_index, float p_x, float p_y) {
	const int32_t offset = p_vertex_index * 12;
#ifdef GDEXTENSION
	r_buffer.encode_float(offset, p_x);
	r_buffer.encode_float(offset + 4, p_y);
	r_buffer.encode_float(offset + 8, 0.0f);
#elif defined(GODOT_MODULE)
	uint8_t *w = r_buffer.ptrw();
	encode_float(p_x, &w[offset]);
	encode_float(p_y, &w[offset + 4]);
	encode_float(0.0f, &w[offset + 8]);
#endif
}

static Array _create_drawable_mesh_arrays(const Csm::CubismModel &p_model, int32_t p_drawable_index) {
	const Csm::csmInt32 vcount = p_model.GetDrawableVertexCount(p_drawable_index);
	const Csm::csmInt32 icount = p_model.GetDrawableVertexIndexCount(p_drawable_index);
	const Csm::csmUint16 *vertex_indices = p_model.GetDrawableVertexIndices(p_drawable_index);
	const Live2D::Cubism::Core::csmVector2 *vertex_uvs = p_model.GetDrawableVertexUvs(p_drawable_index);
	if (vcount <= 0 || icount <= 0 || !vertex_indices || !vertex_uvs) {
		return Array();
	}

	PackedVector3Array vertices;
	vertices.resize(vcount);
	Vector3 *vtx_w = vertices.ptrw();
	for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
		vtx_w[vi] = Vector3(0, 0, 0);
	}

	PackedVector2Array uvs;
	uvs.resize(vcount);
	Vector2 *uv_w = uvs.ptrw();
	for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
		uv_w[vi] = Vector2(vertex_uvs[vi].X, 1.0f - vertex_uvs[vi].Y);
	}

	PackedColorArray colors;
	colors.resize(vcount);
	Color *col_w = colors.ptrw();
	for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
		col_w[vi] = Color(1, 1, 1, 1);
	}

	PackedInt32Array indices;
	indices.resize(icount);
	int32_t *idx_w = indices.ptrw();
	for (Csm::csmInt32 ii = 0; ii < icount; ++ii) {
		idx_w[ii] = vertex_indices[ii];
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_COLOR] = colors;
	arrays[Mesh::ARRAY_INDEX] = indices;

	return arrays;
}

static void _free_rid(const RID &p_rid) {
#ifdef GDEXTENSION
	RenderingServer::get_singleton()->free_rid(p_rid);
#elif defined(GODOT_MODULE)
	RenderingServer::get_singleton()->free(p_rid);
#endif
}

Ref<ShaderMaterial> Live2DRenderer::_get_material(const Ref<Shader> &p_shader) {
	for (const Ref<ShaderMaterial> &sm : shared_materials) {
		if (sm->get_shader() == p_shader) {
			return sm;
		}
	}

	Ref<ShaderMaterial> new_sm;
	new_sm.instantiate();
	new_sm->set_shader(p_shader);

	shared_materials.push_back(new_sm);

	return new_sm;
}

bool Live2DRenderer::_has_mask_target() const {
	ERR_FAIL_COND_V(!render_context.mask_viewport_rid.is_valid(), false);
	ERR_FAIL_COND_V(!render_context.mask_container_rid.is_valid(), false);
	return true;
}

void Live2DRenderer::_release_masks() {
	for (int32_t i = 0; i < mask_sources.size(); ++i) {
		MaskSourceRenderData &source = mask_sources.write[i];
		if (source.canvas_item_rid.is_valid()) {
			_free_rid(source.canvas_item_rid);
			source.canvas_item_rid = RID();
		}
		if (source.mesh_rid.is_valid()) {
			_free_rid(source.mesh_rid);
			source.mesh_rid = RID();
		}
	}
	mask_sources.clear();

	if (mask_background_rid.is_valid()) {
		_free_rid(mask_background_rid);
		mask_background_rid = RID();
	}

	mask_texture_rid = RID();
}

void Live2DRenderer::_build_masks(Csm::CubismModel &p_model) {
	_release_masks();

	ERR_FAIL_COND(!clipping_manager);

	if (!_has_mask_target()) {
		return;
	}

	const Ref<ShaderMaterial> mask_material = _get_material(Live2DShaderLibrary::get_mask_shader());

	const Csm::CubismVector2 mask_size = clipping_manager->GetClippingMaskBufferSize();

	RenderingServer *rs = RenderingServer::get_singleton();

	mask_background_rid = rs->canvas_item_create();
	rs->canvas_item_set_parent(mask_background_rid, render_context.mask_container_rid);
	rs->canvas_item_set_draw_index(mask_background_rid, 0);
	rs->canvas_item_add_rect(mask_background_rid, Rect2(0, 0, mask_size.X, mask_size.Y), Color(1, 1, 1, 1));

	const int32_t context_count = clipping_manager->get_mask_context_count();
	int32_t draw_index = 1;
	for (int32_t ci = 0; ci < context_count; ++ci) {
		Live2DClippingContext *context = clipping_manager->get_mask_context(ci);
		for (Csm::csmInt32 k = 0; k < context->_clippingIdCount; ++k) {
			const int32_t source_index = context->_clippingIdList[k];
			if (source_index < 0 || source_index >= p_model.GetDrawableCount()) {
				continue;
			}

			Array mesh_arrays = _create_drawable_mesh_arrays(p_model, source_index);
			if (mesh_arrays.is_empty()) {
				continue;
			}

			RID mesh_rid = rs->mesh_create();
			rs->mesh_add_surface_from_arrays(mesh_rid, RenderingServer::PRIMITIVE_TRIANGLES, mesh_arrays);

			RID canvas_item_rid = rs->canvas_item_create();
			rs->canvas_item_set_parent(canvas_item_rid, render_context.mask_container_rid);
			rs->canvas_item_set_draw_index(canvas_item_rid, draw_index++);
			rs->canvas_item_set_material(canvas_item_rid, mask_material->get_rid());

			MaskSourceRenderData data;
			data.context_index = ci;
			data.drawable_index = source_index;
			data.canvas_item_rid = canvas_item_rid;
			data.texture_rid = render_context.get_texture_rid(p_model.GetDrawableTextureIndex(source_index));
			data.mesh_rid = mesh_rid;
			mask_sources.push_back(data);
		}
	}
}

void Live2DRenderer::_update_mask_texture() {
	if (!_has_mask_target()) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();
	const RID texture_rid = rs->viewport_get_texture(render_context.mask_viewport_rid);
	if (!texture_rid.is_valid() || texture_rid == mask_texture_rid) {
		return;
	}

	mask_texture_rid = texture_rid;
	for (const Ref<ShaderMaterial> &m : masked_materials) {
		m->set_shader_parameter("mask_texture", mask_texture_rid);
	}
}

void Live2DRenderer::_update_mask_sources(Csm::CubismModel &p_model) {
	ERR_FAIL_COND(!clipping_manager);

	RenderingServer *rs = RenderingServer::get_singleton();

	clipping_manager->setup_clipping_context(p_model, DrawableObjectType::DrawableObjectType_Drawable);

	const int32_t context_count = clipping_manager->get_mask_context_count();
	int32_t using_count = 0;
	for (int32_t ci = 0; ci < context_count; ++ci) {
		if (clipping_manager->get_mask_context(ci)->_isUsing) {
			++using_count;
		}
	}

	if (using_count <= 0) {
		for (int32_t i = 0; i < mask_sources.size(); ++i) {
			rs->canvas_item_set_visible(mask_sources[i].canvas_item_rid, false);
		}
		return;
	}

	clipping_manager->SetupLayoutBounds(using_count);

	const Csm::CubismVector2 mask_size = clipping_manager->GetClippingMaskBufferSize();

	for (int32_t i = 0; i < mask_sources.size(); ++i) {
		MaskSourceRenderData &source = mask_sources.write[i];
		Live2DClippingContext *context = clipping_manager->get_mask_context(source.context_index);

		if (!context->_isUsing) {
			rs->canvas_item_set_visible(source.canvas_item_rid, false);
			continue;
		}

		const Csm::csmRectF *layout = context->_layoutBounds;
		const Csm::Rendering::CubismRenderer::CubismTextureColor *channel = clipping_manager->GetChannelFlagAsColor(context->_layoutChannelIndex);

		const int32_t di = source.drawable_index;
		const Csm::csmInt32 vcount = p_model.GetDrawableVertexCount(di);
		const Csm::csmFloat32 *vertices = p_model.GetDrawableVertices(di);
		if (vcount <= 0 || !vertices) {
			rs->canvas_item_set_visible(source.canvas_item_rid, false);
			continue;
		}

		PackedByteArray update_buffer;
		update_buffer.resize(vcount * 12);
		for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
			const Csm::csmFloat32 vx = vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep];
			const Csm::csmFloat32 vy = vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep + 1];

			const Csm::csmFloat32 u = context->_matrixForDraw.TransformX(vx);
			const Csm::csmFloat32 v = context->_matrixForDraw.TransformY(vy);

			_encode_position(update_buffer, vi, u * mask_size.X, v * mask_size.Y);
		}
		rs->mesh_surface_update_vertex_region(source.mesh_rid, 0, 0, update_buffer);
		rs->mesh_set_custom_aabb(source.mesh_rid, AABB(Vector3(0, 0, 0), Vector3(mask_size.X, mask_size.Y, 0)));

		rs->canvas_item_set_instance_shader_parameter(source.canvas_item_rid, "channel_flag", Vector4(channel->R, channel->G, channel->B, channel->A));
		rs->canvas_item_set_instance_shader_parameter(source.canvas_item_rid, "layout_bounds", Vector4(layout->X, layout->Y, layout->X + layout->Width, layout->Y + layout->Height));
		rs->canvas_item_set_instance_shader_parameter(source.canvas_item_rid, "mask_size", Vector2(mask_size.X, mask_size.Y));

		rs->canvas_item_set_visible(source.canvas_item_rid, true);
		rs->canvas_item_clear(source.canvas_item_rid);
		rs->canvas_item_add_mesh(source.canvas_item_rid, source.mesh_rid, Transform2D(), Color(1, 1, 1, 1), source.texture_rid);
	}
}

void Live2DRenderer::_release_drawables() {
	for (int32_t i = 0; i < drawables.size(); ++i) {
		DrawableRenderData &d = drawables.write[i];
		if (d.canvas_item_rid.is_valid()) {
			_free_rid(d.canvas_item_rid);
			d.canvas_item_rid = RID();
		}
		if (d.mesh_rid.is_valid()) {
			_free_rid(d.mesh_rid);
			d.mesh_rid = RID();
		}
	}
	drawables.clear();
	prev_render_orders.clear();
}

void Live2DRenderer::_build_drawables(Csm::CubismModel &p_model) {
	_release_drawables();

	ERR_FAIL_COND(!render_context.blend_container_rid.is_valid());
	ERR_FAIL_COND(!render_context.base_rid.is_valid());
	ERR_FAIL_COND(!clipping_manager);

	const Csm::csmInt32 drawable_count = p_model.GetDrawableCount();
	if (drawable_count <= 0) {
		return;
	}

	drawables.resize(drawable_count);

	const RID drawable_parent_rid = blend_target ? blend_target->get_drawable_parent_rid() : model_output_rid;

	const Csm::csmInt32 *mask_counts = p_model.GetDrawableMaskCounts();
	const Csm::csmInt32 *render_orders = p_model.GetRenderOrders();
	ERR_FAIL_COND(!render_orders);

	RenderingServer *rs = RenderingServer::get_singleton();

	for (int32_t di = 0; di < drawable_count; ++di) {
		Array mesh_arrays = _create_drawable_mesh_arrays(p_model, di);
		if (mesh_arrays.is_empty()) {
			continue;
		}

		RID mesh_rid = rs->mesh_create();
		rs->mesh_add_surface_from_arrays(mesh_rid, RenderingServer::PRIMITIVE_TRIANGLES, mesh_arrays);

		RID canvas_item_rid = rs->canvas_item_create();
		rs->canvas_item_set_parent(canvas_item_rid, drawable_parent_rid);

		const int32_t draw_index = MAX(render_orders[di], 0);
		rs->canvas_item_set_draw_index(canvas_item_rid, draw_index);

		const Csm::csmBlendMode blend_mode = p_model.GetDrawableBlendModeType(di);
		int32_t color_blend = blend_mode.GetColorBlendType();
		int32_t alpha_blend = blend_mode.GetAlphaBlendType();

		if (color_blend < 0 || color_blend > Live2D::Cubism::Core::csmColorBlendType_Color) {
			color_blend = Live2D::Cubism::Core::csmColorBlendType_Normal;
			ERR_PRINT_ONCE("[GDLive2D] Invalid drawable color blend type; falling back to Normal.");
		}
		if (alpha_blend < 0 || alpha_blend > Live2D::Cubism::Core::csmAlphaBlendType_DisjointOver) {
			alpha_blend = Live2D::Cubism::Core::csmAlphaBlendType_Over;
			ERR_PRINT_ONCE("[GDLive2D] Invalid drawable alpha blend type; falling back to Over.");
		}

		const bool is_using_masking = mask_counts && mask_counts[di] > 0 && _has_mask_target();
		const bool masked = is_using_masking && clipping_manager->get_context_for_drawable(di) != nullptr;

		Ref<ShaderMaterial> material = _get_material(Live2DShaderLibrary::get_blend_shader(color_blend, alpha_blend, masked));
		if (masked && !masked_materials.has(material)) {
			masked_materials.push_back(material);
		}
		rs->canvas_item_set_material(canvas_item_rid, material->get_rid());

		if (Live2DShaderLibrary::requires_screen_texture(color_blend, alpha_blend)) {
			rs->canvas_item_set_copy_to_backbuffer(canvas_item_rid, true, Rect2());
			rs->canvas_item_set_instance_shader_parameter(canvas_item_rid, "color_blend_mode", color_blend);
			rs->canvas_item_set_instance_shader_parameter(canvas_item_rid, "alpha_blend_mode", alpha_blend);
		}

		DrawableRenderData data;
		data.drawable_index = di;
		data.draw_index = draw_index;
		data.masked = masked;
		data.canvas_item_rid = canvas_item_rid;
		data.texture_rid = render_context.get_texture_rid(p_model.GetDrawableTextureIndex(di));
		data.mesh_rid = mesh_rid;
		drawables.write[di] = data;
	}

	drawables.sort();

	prev_render_orders.resize(drawable_count);
	memcpy(prev_render_orders.ptrw(), render_orders, drawable_count * sizeof(int32_t));
}

void Live2DRenderer::_update_render_order(Csm::CubismModel &p_model) {
	if (drawables.is_empty()) {
		return;
	}

	const Csm::csmInt32 *render_orders = p_model.GetRenderOrders();
	ERR_FAIL_COND(!render_orders);

	const int32_t count = p_model.GetDrawableCount();
	bool changed = prev_render_orders.size() != count;
	if (!changed) {
		changed = memcmp(render_orders, prev_render_orders.ptr(), count * sizeof(int32_t)) != 0;
	}
	if (!changed) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();
	for (int32_t i = 0; i < drawables.size(); ++i) {
		DrawableRenderData &d = drawables.write[i];
		if (d.drawable_index < 0 || d.drawable_index >= count || !d.canvas_item_rid.is_valid()) {
			continue;
		}
		d.draw_index = MAX(render_orders[d.drawable_index], 0);
		rs->canvas_item_set_draw_index(d.canvas_item_rid, d.draw_index);
	}
	drawables.sort();

	prev_render_orders.resize(count);
	memcpy(prev_render_orders.ptrw(), render_orders, count * sizeof(int32_t));
}

void Live2DRenderer::_render_drawable(Csm::CubismModel &p_model, const DrawableRenderData &p_drawable) {
	const DrawableRenderData &d = p_drawable;
	const RID ci = d.canvas_item_rid;
	if (!d.mesh_rid.is_valid() || !ci.is_valid()) {
		return;
	}

	const int32_t di = d.drawable_index;
	const Csm::csmInt32 vcount = p_model.GetDrawableVertexCount(di);
	if (vcount <= 0) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();

	const bool visible = p_model.GetDrawableDynamicFlagIsVisible(di);
	rs->canvas_item_set_visible(ci, visible);
	if (!visible) {
		return;
	}

	const float opacity = p_model.GetDrawableOpacity(di) * p_model.GetModelOpacity();
	if (opacity <= 0.0f) {
		rs->canvas_item_set_visible(ci, false);
		return;
	}

	const Csm::csmFloat32 *cubism_vertices = p_model.GetDrawableVertices(di);
	if (!cubism_vertices) {
		return;
	}

	ERR_FAIL_COND_MSG(mvp_matrix.size() != 16, "[GDLive2D] MVP matrix was not set before drawing.");
	const float *mvp = mvp_matrix.ptr();

	PackedByteArray update_buffer;
	update_buffer.resize(vcount * 12);

	float min_x = 1e30f, min_y = 1e30f, max_x = -1e30f, max_y = -1e30f;
	for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
		const Csm::csmFloat32 vx = cubism_vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep];
		const Csm::csmFloat32 vy = cubism_vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep + 1];

		const Csm::csmFloat32 x = mvp[0] * vx + mvp[4] * vy + mvp[12];
		const Csm::csmFloat32 y = mvp[1] * vx + mvp[5] * vy + mvp[13];
		const Csm::csmFloat32 w = mvp[3] * vx + mvp[7] * vy + mvp[15];

		Vector2 pos;
		if (w != 0.0f && w != 1.0f) {
			pos = Vector2(x / w, -(y / w));
		} else {
			pos = Vector2(x, -y);
		}

		_encode_position(update_buffer, vi, pos.x, pos.y);

		if (pos.x < min_x) {
			min_x = pos.x;
		}
		if (pos.x > max_x) {
			max_x = pos.x;
		}
		if (pos.y < min_y) {
			min_y = pos.y;
		}
		if (pos.y > max_y) {
			max_y = pos.y;
		}
	}
	rs->mesh_surface_update_vertex_region(d.mesh_rid, 0, 0, update_buffer);

	if (max_x >= min_x && max_y >= min_y) {
		rs->mesh_set_custom_aabb(d.mesh_rid, AABB(Vector3(min_x, min_y, 0.0f), Vector3(max_x - min_x, max_y - min_y, 0.0f)));

		local_rect_accumulator.add(Rect2(Vector2(min_x, min_y), Vector2(max_x - min_x, max_y - min_y)));
	}

	rs->canvas_item_clear(ci);
	rs->canvas_item_add_mesh(ci, d.mesh_rid, Transform2D(), Color(1, 1, 1, 1), d.texture_rid);

	const Csm::CubismModelMultiplyAndScreenColor &multiply_and_screen_color = p_model.GetOverrideMultiplyAndScreenColor();
	const Csm::Rendering::CubismRenderer::CubismTextureColor multiply_color = multiply_and_screen_color.GetDrawableMultiplyColor(di);
	const Csm::Rendering::CubismRenderer::CubismTextureColor screen_color = multiply_and_screen_color.GetDrawableScreenColor(di);

	rs->canvas_item_set_instance_shader_parameter(ci, "multiply_color", Vector4(multiply_color.R, multiply_color.G, multiply_color.B, multiply_color.A));
	rs->canvas_item_set_instance_shader_parameter(ci, "screen_color", Vector4(screen_color.R, screen_color.G, screen_color.B, screen_color.A));

	if (d.masked) {
		Csm::CubismMatrix44 mvp;
		mvp.SetMatrix(mvp_matrix.ptrw());
		Csm::CubismMatrix44 inverse = mvp.GetInvert();

		Live2DClippingContext *mask_context = clipping_manager->get_context_for_drawable(d.drawable_index);

		Csm::CubismMatrix44 clip_matrix(mask_context->_matrixForDraw);
		clip_matrix.MultiplyByMatrix(&inverse);
		Csm::csmFloat32 *clip = clip_matrix.GetArray();
		for (int32_t i = 4; i < 8; ++i) {
			clip[i] = -clip[i];
		}

		const Csm::Rendering::CubismRenderer::CubismTextureColor *channel = clipping_manager->GetChannelFlagAsColor(mask_context->_layoutChannelIndex);
		rs->canvas_item_set_instance_shader_parameter(ci, "mask_channel", Vector4(channel->R, channel->G, channel->B, channel->A));
		rs->canvas_item_set_instance_shader_parameter(ci, "mask_inverted", p_model.GetDrawableInvertedMask(di));
		rs->canvas_item_set_instance_shader_parameter(ci, "clip_row0", Vector4(clip[0], clip[4], clip[8], clip[12]));
		rs->canvas_item_set_instance_shader_parameter(ci, "clip_row1", Vector4(clip[1], clip[5], clip[9], clip[13]));
	}

	rs->canvas_item_set_modulate(ci, Color(1, 1, 1, CLAMP(opacity, 0.0f, 1.0f)));
}

Live2DRenderer::Live2DRenderer(const Live2DRenderContext &p_context, Csm::CubismModel &p_model, int32_t p_mask_viewport_count) :
		render_context(p_context) {
	clipping_manager = CSM_NEW(Live2DClippingManager);
	ERR_FAIL_COND(!clipping_manager);

	clipping_manager->Initialize(p_model, p_mask_viewport_count, DrawableObjectType::DrawableObjectType_Drawable);
	clipping_manager->SetClippingMaskBufferSize(DEFAULT_MASK_SIZE, DEFAULT_MASK_SIZE);

	if (p_model.GetOffscreenCount() > 0) {
		WARN_PRINT_ED("[GDLive2D] Offscreen drawing is not implemented.");
	}

	RenderingServer *rs = RenderingServer::get_singleton();
	model_output_rid = rs->canvas_item_create();
	rs->canvas_item_set_parent(model_output_rid, render_context.base_rid);

	if (p_model.IsBlendModeEnabled()) {
		blend_target = memnew(Live2DBlendTarget(render_context, model_output_rid));
	}

	_build_masks(p_model);
	_build_drawables(p_model);
}

Live2DRenderer::~Live2DRenderer() {
	_release_drawables();
	_release_masks();

	if (blend_target) {
		memdelete(blend_target);
		blend_target = nullptr;
	}

	if (model_output_rid.is_valid()) {
		_free_rid(model_output_rid);
		model_output_rid = RID();
	}

	shared_materials.clear();
	masked_materials.clear();

	CSM_DELETE_SELF(Live2DClippingManager, clipping_manager);
}

void Live2DRenderer::update_mask_size(const Vector2i &p_size) {
	ERR_FAIL_COND(!mask_background_rid.is_valid());
	ERR_FAIL_COND(!clipping_manager);

	const Csm::CubismVector2 mask_size = clipping_manager->GetClippingMaskBufferSize();
	if (p_size.x <= 0 || p_size.y <= 0 || p_size == Vector2i(mask_size.X, mask_size.Y)) {
		return;
	}
	clipping_manager->SetClippingMaskBufferSize(p_size.x, p_size.y);

	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_clear(mask_background_rid);
	rs->canvas_item_add_rect(mask_background_rid, Rect2(0, 0, p_size.x, p_size.y), Color(1, 1, 1, 1));
}

void Live2DRenderer::update_masks(Csm::CubismModel &p_model) {
	_update_mask_sources(p_model);
	_update_mask_texture();
}

void Live2DRenderer::set_mvp_matrix(Csm::CubismMatrix44 *p_matrix) {
	ERR_FAIL_COND(!p_matrix);

	const Csm::csmFloat32 *values = p_matrix->GetArray();
	mvp_matrix.resize(16);
	float *dst = mvp_matrix.ptrw();
	for (int32_t i = 0; i < 16; ++i) {
		dst[i] = values[i];
	}
}

void Live2DRenderer::pre_draw() {
	local_rect_accumulator.reset();
}

void Live2DRenderer::draw_model(Csm::CubismModel &p_model) {
	_update_render_order(p_model);
	for (int32_t i = 0; i < drawables.size(); ++i) {
		_render_drawable(p_model, drawables[i]);
	}
}

void Live2DRenderer::post_draw(const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect) {
	if (blend_target) {
		blend_target->post_draw(p_local_to_viewport, p_visible_rect, get_local_rect());
	}
}

Rect2 Live2DRenderer::get_local_rect() const {
	if (!local_rect_accumulator.valid) {
		return Rect2();
	}
	return local_rect_accumulator.rect();
}
