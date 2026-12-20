#include "live2d_renderer.h"

#ifdef GDEXTENSION
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "scene/resources/mesh.h"
#include "servers/rendering_server.h"
#endif

#include "live2d_blend_target.h"
#include "live2d_shader_library.h"

#include <Rendering/CubismClippingManager.hpp>
#include <Rendering/CubismRenderer.hpp>

#include <Rendering/CubismClippingManager.tpp>
#include <cstring>

// Stub implementation
void Csm::Rendering::CubismRenderer::StaticRelease() {}

using DrawableObjectType = Csm::Rendering::CubismRenderer::DrawableObjectType;

namespace {

// ARRAY_VERTEX
struct Vertex {
	float x;
	float y;
	float z;
};
static_assert(sizeof(Vertex) == 12, "Vertex layout changed");

void _encode_vertex_buffer(PackedByteArray &r_buffer, int32_t p_vertex_index, float p_x, float p_y) {
	const Vertex vertex = {
		p_x,
		p_y,
		0.0f,
	};
	memcpy(r_buffer.ptrw() + p_vertex_index * sizeof(Vertex), &vertex, sizeof(vertex));
}

// ARRAY_VERTEX / ARRAY_TEX_UV / ARRAY_INDEX
Array _create_drawable_mesh_arrays(const Csm::CubismModel &p_model, int32_t p_drawable_index) {
	const Csm::csmInt32 vcount = p_model.GetDrawableVertexCount(p_drawable_index);
	const Csm::csmInt32 icount = p_model.GetDrawableVertexIndexCount(p_drawable_index);
	const Csm::csmUint16 *vertex_indices = p_model.GetDrawableVertexIndices(p_drawable_index);
	const Live2D::Cubism::Core::csmVector2 *vertex_uvs = p_model.GetDrawableVertexUvs(p_drawable_index);
	if (vcount <= 0 || icount <= 0 || !vertex_indices || !vertex_uvs) {
		return Array();
	}

	PackedVector3Array vertices;
	vertices.resize(vcount);
	vertices.fill(Vector3());

	PackedVector2Array uvs;
	uvs.resize(vcount);
	Vector2 *uv_w = uvs.ptrw();
	for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
		uv_w[vi] = Vector2(vertex_uvs[vi].X, 1.0f - vertex_uvs[vi].Y);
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
	arrays[Mesh::ARRAY_INDEX] = indices;

	return arrays;
}

bool _is_mask_target_valid(const Vector<RID> &p_viewport_rids, const Vector<RID> &p_container_rids) {
	const int32_t viewport_count = p_viewport_rids.size();
	if (viewport_count <= 0 || p_container_rids.size() != viewport_count) {
		return false;
	}

	for (int32_t i = 0; i < viewport_count; ++i) {
		if (!p_viewport_rids[i].is_valid() || !p_container_rids[i].is_valid()) {
			return false;
		}
	}
	return true;
}

void _free_rid(const RID &p_rid) {
#ifdef GDEXTENSION
	RenderingServer::get_singleton()->free_rid(p_rid);
#elif defined(GODOT_MODULE)
	RenderingServer::get_singleton()->free(p_rid);
#endif
}

[[nodiscard]] Vector4 asVector4(const Csm::Rendering::CubismRenderer::CubismTextureColor &p_color) noexcept {
	return Vector4{ p_color.R, p_color.G, p_color.B, p_color.A };
}

} // namespace

void Live2DRenderer::_setup_render_parents(Csm::CubismModel &p_model, Vector<int32_t> &r_offscreen_parents, Vector<int32_t> &r_drawable_parents) {
	const Csm::csmInt32 drawable_count = p_model.GetDrawableCount();
	const Csm::csmInt32 offscreen_count = p_model.GetOffscreenCount();

	r_offscreen_parents.resize(offscreen_count);
	r_offscreen_parents.fill(-1);
	r_drawable_parents.resize(drawable_count);
	r_drawable_parents.fill(-1);

	if (offscreen_count <= 0) {
		return;
	}

	const Csm::csmInt32 part_count = p_model.GetPartCount();
	const Csm::csmInt32 *part_parent_indices = p_model.GetPartParentPartIndices();
	const Csm::csmInt32 *offscreen_owner_indices = p_model.GetOffscreenOwnerIndices();
	ERR_FAIL_COND(part_count <= 0);
	ERR_FAIL_COND(!part_parent_indices || !offscreen_owner_indices);

	Vector<int32_t> part_to_offscreen;
	part_to_offscreen.resize(part_count);
	part_to_offscreen.fill(-1);

	for (int32_t oi = 0; oi < offscreen_count; ++oi) {
		const int32_t owner_part = offscreen_owner_indices[oi];
		ERR_CONTINUE(owner_part < 0 || owner_part >= part_count);
		part_to_offscreen.write[owner_part] = oi;
	}

	const auto find_parent_offscreen = [&part_to_offscreen, part_parent_indices](int32_t p_part_index) {
		while (p_part_index >= 0 && p_part_index < part_to_offscreen.size()) {
			const int32_t offscreen_index = part_to_offscreen[p_part_index];
			if (offscreen_index >= 0) {
				return offscreen_index;
			}
			p_part_index = part_parent_indices[p_part_index];
		}
		return -1;
	};

	for (int32_t oi = 0; oi < offscreen_count; ++oi) {
		const int32_t owner_part = offscreen_owner_indices[oi];
		ERR_CONTINUE(owner_part < 0 || owner_part >= part_count);
		r_offscreen_parents.write[oi] = find_parent_offscreen(part_parent_indices[owner_part]);
	}

	for (int32_t di = 0; di < drawable_count; ++di) {
		r_drawable_parents.write[di] = find_parent_offscreen(p_model.GetDrawableParentPartIndex(di));
	}
}

void Live2DRenderer::_release_masks(MaskRenderState &r_state) {
	for (ClippingHolder &holder : r_state.holders) {
		for (MaskSourceRenderData &source : holder.sources) {
			if (source.canvas_item_rid.is_valid()) {
				_free_rid(source.canvas_item_rid);
				source.canvas_item_rid = RID();
			}
			if (source.mesh_rid.is_valid()) {
				_free_rid(source.mesh_rid);
				source.mesh_rid = RID();
			}
		}
	}
	r_state.holders.clear();

	for (RID &background_rid : r_state.background_rids) {
		if (background_rid.is_valid()) {
			_free_rid(background_rid);
			background_rid = RID();
		}
	}
	r_state.background_rids.clear();
	r_state.texture_rids.clear();
}

void Live2DRenderer::_build_masks(Csm::CubismModel &p_model, MaskRenderState &r_state, const Vector<RID> &p_viewport_rids, const Vector<RID> &p_container_rids) {
	_release_masks(r_state);

	ERR_FAIL_COND(!r_state.manager);
	if (!r_state.target_valid) {
		return;
	}

	const Ref<Shader> mask_shader = Live2DShaderLibrary::get_mask_shader();
	ERR_FAIL_COND(!mask_shader.is_valid());

	const Csm::CubismVector2 mask_size = r_state.manager->GetClippingMaskBufferSize();
	const int32_t viewport_count = p_viewport_rids.size();
	RenderingServer *rs = RenderingServer::get_singleton();

	r_state.background_rids.resize(viewport_count);
	for (int32_t i = 0; i < viewport_count; ++i) {
		const RID background_rid = rs->canvas_item_create();
		rs->canvas_item_set_parent(background_rid, p_container_rids[i]);
		rs->canvas_item_add_rect(background_rid, Rect2(0, 0, mask_size.X, mask_size.Y), Color(1, 1, 1, 1));
		r_state.background_rids.write[i] = background_rid;
	}

	const int32_t context_count = r_state.manager->get_mask_context_count();
	r_state.holders.resize(context_count);

	for (int32_t ci = 0; ci < context_count; ++ci) {
		ClippingHolder &holder = r_state.holders.write[ci];
		holder.material.instantiate();
		holder.material->set_shader(mask_shader);
		holder.material->set_shader_parameter("mask_size", Vector2(mask_size.X, mask_size.Y));

		Live2DClippingContext *context = r_state.manager->get_mask_context(ci);
		const int32_t mask_viewport_index = CLAMP(context->_bufferIndex, 0, viewport_count - 1);
		holder.mask_viewport_index = mask_viewport_index;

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
			uint64_t surface_format = Mesh::ARRAY_FLAG_USE_DYNAMIC_UPDATE; // GL_DYNAMIC_DRAW
			rs->mesh_add_surface_from_arrays(mesh_rid, RenderingServer::PRIMITIVE_TRIANGLES, mesh_arrays, Array(), Dictionary(), surface_format);

			RID canvas_item_rid = rs->canvas_item_create();
			rs->canvas_item_set_parent(canvas_item_rid, r_state.background_rids[mask_viewport_index]);
			rs->canvas_item_set_material(canvas_item_rid, holder.material->get_rid());

			MaskSourceRenderData data;
			data.drawable_index = source_index;
			data.canvas_item_rid = canvas_item_rid;
			data.texture_rid = render_context.get_texture_rid(p_model.GetDrawableTextureIndex(source_index));
			data.mesh_rid = mesh_rid;
			holder.sources.push_back(data);
		}
	}
}

void Live2DRenderer::_update_mask_texture(MaskRenderState &r_state, const Vector<RID> &p_viewport_rids) {
	ERR_FAIL_COND(!r_state.manager);
	if (!r_state.target_valid) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();
	const int32_t viewport_count = p_viewport_rids.size();
	r_state.texture_rids.resize(viewport_count);
	bool texture_changed = false;
	for (int32_t i = 0; i < viewport_count; ++i) {
		const RID texture_rid = rs->viewport_get_texture(p_viewport_rids[i]);
		if (texture_rid.is_valid() && texture_rid != r_state.texture_rids[i]) {
			r_state.texture_rids.write[i] = texture_rid;
			texture_changed = true;
		}
	}

	if (!texture_changed || r_state.holders.size() != r_state.manager->get_mask_context_count()) {
		return;
	}

	for (const ClippingHolder &holder : r_state.holders) {
		if (holder.mask_viewport_index < 0 || holder.mask_viewport_index >= viewport_count) {
			continue;
		}

		const RID texture_rid = r_state.texture_rids[holder.mask_viewport_index];
		if (!texture_rid.is_valid()) {
			continue;
		}

		for (const Ref<ShaderMaterial> &material : holder.target_materials) {
			if (material.is_valid()) {
				material->set_shader_parameter("mask_texture", texture_rid);
			}
		}
	}
}

void Live2DRenderer::_update_mask_sources(Csm::CubismModel &p_model, MaskRenderState &r_state, DrawableObjectType p_type) {
	ERR_FAIL_COND(!r_state.manager);
	if (!r_state.target_valid) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();
	r_state.manager->setup_clipping_context(p_model, p_type);

	const int32_t context_count = r_state.manager->get_mask_context_count();
	if (r_state.holders.size() != context_count) {
		return;
	}

	int32_t using_count = 0;
	for (int32_t ci = 0; ci < context_count; ++ci) {
		if (r_state.manager->get_mask_context(ci)->_isUsing) {
			++using_count;
		}
	}

	const Csm::CubismVector2 mask_size = r_state.manager->GetClippingMaskBufferSize();
	for (int32_t ci = 0; ci < context_count; ++ci) {
		Live2DClippingContext *context = r_state.manager->get_mask_context(ci);
		ClippingHolder &holder = r_state.holders.write[ci];

		if (using_count <= 0 || !context->_isUsing) {
			for (MaskSourceRenderData &source : holder.sources) {
				rs->canvas_item_set_visible(source.canvas_item_rid, false);
			}
			continue;
		}

		const int32_t mask_viewport_index = CLAMP(context->_bufferIndex, 0, r_state.background_rids.size() - 1);
		if (holder.mask_viewport_index != mask_viewport_index) {
			holder.mask_viewport_index = mask_viewport_index;
			for (MaskSourceRenderData &source : holder.sources) {
				rs->canvas_item_set_parent(source.canvas_item_rid, r_state.background_rids[mask_viewport_index]);
			}

			const RID texture_rid = r_state.texture_rids[mask_viewport_index];
			if (texture_rid.is_valid()) {
				for (const Ref<ShaderMaterial> &material : holder.target_materials) {
					if (material.is_valid()) {
						material->set_shader_parameter("mask_texture", texture_rid);
					}
				}
			}
		}

		const Csm::Rendering::CubismRenderer::CubismTextureColor *channel = r_state.manager->GetChannelFlagAsColor(context->_layoutChannelIndex);
		const Csm::csmRectF *layout = context->_layoutBounds;
		holder.material->set_shader_parameter("channel_flag", Vector4(channel->R, channel->G, channel->B, channel->A));
		holder.material->set_shader_parameter("layout_bounds", Vector4(layout->X, layout->Y, layout->X + layout->Width, layout->Y + layout->Height));
		holder.material->set_shader_parameter("mask_size", Vector2(mask_size.X, mask_size.Y));

		for (MaskSourceRenderData &source : holder.sources) {
			const int32_t di = source.drawable_index;
			const Csm::csmInt32 vcount = p_model.GetDrawableVertexCount(di);
			const Csm::csmFloat32 *vertices = p_model.GetDrawableVertices(di);
			if (vcount <= 0 || !vertices) {
				rs->canvas_item_set_visible(source.canvas_item_rid, false);
				continue;
			}

			PackedByteArray vertex_buffer;
			vertex_buffer.resize(vcount * sizeof(Vertex));
			for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
				const Csm::csmFloat32 vx = vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep];
				const Csm::csmFloat32 vy = vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep + 1];

				const Csm::csmFloat32 u = context->_matrixForDraw.TransformX(vx);
				const Csm::csmFloat32 v = context->_matrixForDraw.TransformY(vy);

				_encode_vertex_buffer(vertex_buffer, vi, u * mask_size.X, v * mask_size.Y);
			}
			rs->mesh_surface_update_vertex_region(source.mesh_rid, 0, 0, vertex_buffer);
			rs->mesh_set_custom_aabb(source.mesh_rid, AABB(Vector3(0, 0, 0), Vector3(mask_size.X, mask_size.Y, 0)));

			rs->canvas_item_set_visible(source.canvas_item_rid, true);
			rs->canvas_item_clear(source.canvas_item_rid);
			rs->canvas_item_add_mesh(source.canvas_item_rid, source.mesh_rid, Transform2D(), Color(1, 1, 1, 1), source.texture_rid);
		}
	}
}

void Live2DRenderer::_mat_set_clip_params(const Ref<ShaderMaterial> &p_material, const Live2DClippingContext *p_context, const Transform2D &p_transform) {
	ERR_FAIL_COND(!p_material.is_valid());
	ERR_FAIL_COND(!p_context || !p_context->get_clipping_manager());

	Csm::CubismMatrix44 mvp_transform;
	mvp_transform.SetMatrix(mvp_matrix.ptrw());
	Csm::CubismMatrix44 inverse = mvp_transform.GetInvert();

	Csm::CubismMatrix44 clip_matrix(p_context->_matrixForDraw);
	clip_matrix.MultiplyByMatrix(&inverse);
	Csm::csmFloat32 *clip = clip_matrix.GetArray();
	for (int32_t row = 4; row < 8; ++row) {
		clip[row] = -clip[row];
	}

	Vector4 row0(clip[0], clip[4], clip[8], clip[12]);
	Vector4 row1(clip[1], clip[5], clip[9], clip[13]);
	if (p_transform != Transform2D()) {
		const Transform2D &transform = p_transform;
		auto compose = [&transform](const Vector4 &p_row) {
			return Vector4(
					p_row.x * transform[0].x + p_row.y * transform[0].y,
					p_row.x * transform[1].x + p_row.y * transform[1].y,
					p_row.z,
					p_row.x * transform[2].x + p_row.y * transform[2].y + p_row.w);
		};
		row0 = compose(row0);
		row1 = compose(row1);
	}

	const Csm::Rendering::CubismRenderer::CubismTextureColor *channel = p_context->get_clipping_manager()->GetChannelFlagAsColor(p_context->_layoutChannelIndex);
	p_material->set_shader_parameter("mask_channel", Vector4(channel->R, channel->G, channel->B, channel->A));
	p_material->set_shader_parameter("clip_row0", row0);
	p_material->set_shader_parameter("clip_row1", row1);
}

void Live2DRenderer::_mat_set_color_params(const Ref<ShaderMaterial> &p_material, const Vector4 &p_multiply_color, const Vector4 &p_screen_color) {
	p_material->set_shader_parameter("multiply_color", p_multiply_color);
	p_material->set_shader_parameter("screen_color", p_screen_color);
}

void Live2DRenderer::_mat_update_color_params(const Ref<ShaderMaterial> &p_material, const Vector4 &p_multiply_color, const Vector4 &p_screen_color,
		Vector4 &r_cached_multiply_color, Vector4 &r_cached_screen_color) {
	if (p_multiply_color == r_cached_multiply_color && p_screen_color == r_cached_screen_color) {
		return;
	}

	_mat_set_color_params(p_material, p_multiply_color, p_screen_color);
	r_cached_multiply_color = p_multiply_color;
	r_cached_screen_color = p_screen_color;
}

void Live2DRenderer::_release_offscreens() {
	for (OffscreenRenderData &o : offscreens) {
		if (o.output_rid.is_valid()) {
			_free_rid(o.output_rid);
			o.output_rid = RID();
		}
	}
	offscreens.clear();
	offscreen_pass_orders.clear();
	for (ClippingHolder &holder : offscreen_masks.holders) {
		holder.target_materials.clear();
	}
}

void Live2DRenderer::_build_offscreens(Csm::CubismModel &p_model, const Vector<int32_t> &p_offscreen_parents) {
	_release_offscreens();

	const Csm::csmInt32 offscreen_count = p_model.GetOffscreenCount();
	if (offscreen_count <= 0) {
		return;
	}

	const Csm::csmInt32 drawable_count = p_model.GetDrawableCount();
	const Csm::csmInt32 *render_orders = p_model.GetRenderOrders();
	const Csm::csmInt32 *mask_counts = p_model.GetOffscreenMaskCounts();
	ERR_FAIL_COND(!render_orders);
	ERR_FAIL_COND(!offscreen_masks.manager);

	const RID root_parent_rid = blend_target ? blend_target->get_container_rid() : model_output_rid;
	ERR_FAIL_COND(!root_parent_rid.is_valid());
	ERR_FAIL_COND(render_context.offscreen_viewport_rids.size() != offscreen_count);
	ERR_FAIL_COND(render_context.offscreen_container_rids.size() != offscreen_count);

	offscreens.resize(offscreen_count);

	RenderingServer *rs = RenderingServer::get_singleton();
	for (int32_t oi = 0; oi < offscreen_count; ++oi) {
		const int32_t parent_offscreen = p_offscreen_parents[oi];
		ERR_CONTINUE(parent_offscreen < -1 || parent_offscreen >= offscreen_count);

		const RID parent_rid = parent_offscreen >= 0 ? render_context.offscreen_container_rids[parent_offscreen] : root_parent_rid;
		ERR_CONTINUE(!parent_rid.is_valid());

		RID canvas_item_rid = rs->canvas_item_create();
		rs->canvas_item_set_parent(canvas_item_rid, parent_rid);

		const int32_t draw_index = MAX(render_orders[drawable_count + oi], 0);
		rs->canvas_item_set_draw_index(canvas_item_rid, draw_index);

		rs->canvas_item_set_visible(canvas_item_rid, false);

		const Csm::csmBlendMode blend_mode = p_model.GetOffscreenBlendModeType(oi);
		int32_t color_blend = blend_mode.GetColorBlendType();
		int32_t alpha_blend = blend_mode.GetAlphaBlendType();

		if (color_blend < 0 || color_blend > Live2D::Cubism::Core::csmColorBlendType_Color) {
			color_blend = Live2D::Cubism::Core::csmColorBlendType_Normal;
			ERR_PRINT_ONCE("[GDLive2D] Invalid offscreen color blend type; falling back to Normal.");
		}
		if (alpha_blend < 0 || alpha_blend > Live2D::Cubism::Core::csmAlphaBlendType_DisjointOver) {
			alpha_blend = Live2D::Cubism::Core::csmAlphaBlendType_Over;
			ERR_PRINT_ONCE("[GDLive2D] Invalid offscreen alpha blend type; falling back to Over.");
		}

		const bool is_using_masking = mask_counts && mask_counts[oi] > 0 && offscreen_masks.target_valid;
		Live2DClippingContext *mask_context = is_using_masking ? offscreen_masks.manager->get_context_for_offscreen(oi) : nullptr;

		// Cubism offscreen textures use premultiplied alpha.
		const bool source_pma = true;

		const Ref<Shader> blend_shader = Live2DShaderLibrary::get_blend_shader(color_blend, alpha_blend, mask_context != nullptr, source_pma);
		ERR_FAIL_COND(!blend_shader.is_valid());

		Ref<ShaderMaterial> material;
		material.instantiate();
		material->set_shader(blend_shader);
		material->set_shader_parameter("source_pma", source_pma);

		rs->canvas_item_set_material(canvas_item_rid, material->get_rid());

		const bool is_masked = Live2DShaderLibrary::is_masked(blend_shader);
		if (is_masked) {
			material->set_shader_parameter("mask_inverted", p_model.GetOffscreenInvertedMask(oi));

			const int32_t mask_context_index = offscreen_masks.manager->get_mask_context_index(mask_context);
			if (mask_context_index >= 0 && mask_context_index < offscreen_masks.holders.size()) {
				offscreen_masks.holders.write[mask_context_index].target_materials.push_back(material);
			}
		}

		const bool requires_backbuffer = Live2DShaderLibrary::requires_backbuffer(blend_shader);
		if (requires_backbuffer) {
			material->set_shader_parameter("color_blend_mode", color_blend);
			material->set_shader_parameter("alpha_blend_mode", alpha_blend);

			rs->canvas_item_set_copy_to_backbuffer(canvas_item_rid, true, Rect2());
		}

		OffscreenRenderData data;
		data.multiply_color = asVector4(multiply_and_screen_color.GetOffscreenMultiplyColor(oi));
		data.screen_color = asVector4(multiply_and_screen_color.GetOffscreenScreenColor(oi));
		_mat_set_color_params(material, data.multiply_color, data.screen_color);
		data.offscreen_index = oi;
		data.parent_offscreen_index = parent_offscreen;
		data.draw_index = draw_index;
		data.offscreen_viewport_rid = render_context.offscreen_viewport_rids[oi];
		data.offscreen_container_rid = render_context.offscreen_container_rids[oi];
		data.output_rid = canvas_item_rid;
		data.material = material;
		offscreens.write[oi] = data;
	}

	_sort_offscreen_pass_orders();
}

void Live2DRenderer::_sort_offscreen_pass_orders() {
	offscreen_pass_orders.resize(offscreens.size());
	for (int32_t i = 0; i < offscreen_pass_orders.size(); ++i) {
		offscreen_pass_orders.write[i] = i;
	}

	// Child groups have higher draw orders and must render before their parents.
	auto comparator = [this](int32_t p_lhs, int32_t p_rhs) {
		const OffscreenRenderData &a = offscreens[p_lhs];
		const OffscreenRenderData &b = offscreens[p_rhs];
		if (a.draw_index != b.draw_index) {
			return a.draw_index > b.draw_index;
		}
		return a.offscreen_index < b.offscreen_index;
	};
	offscreen_pass_orders.sort_custom<decltype(comparator)>(comparator);
}

void Live2DRenderer::_sort_offscreen_viewports(const RID &p_root_viewport_rid) {
	ERR_FAIL_COND(!p_root_viewport_rid.is_valid());
	ERR_FAIL_COND(offscreen_pass_orders.is_empty());

	bool order_changed = prev_offscreen_pass_orders.size() != offscreen_pass_orders.size();
	if (!order_changed) {
		order_changed = memcmp(offscreen_pass_orders.ptr(), prev_offscreen_pass_orders.ptr(), offscreen_pass_orders.size() * sizeof(int32_t)) != 0;
	}

	RenderingServer *rs = RenderingServer::get_singleton();

	RID next = p_root_viewport_rid;
	if (blend_target) {
		if (order_changed) {
			// Ensure sorted_active_viewports_dirty = true.
			rs->viewport_set_active(render_context.blend_viewport_rid, false);
			rs->viewport_set_active(render_context.blend_viewport_rid, true);
		}

		rs->viewport_set_parent_viewport(render_context.blend_viewport_rid, p_root_viewport_rid);
		next = render_context.blend_viewport_rid;
	}

	// The engine renders child viewports before their parents.
	for (int32_t i = offscreen_pass_orders.size() - 1; i >= 0; --i) {
		const RID viewport_rid = offscreens[offscreen_pass_orders[i]].offscreen_viewport_rid;
		if (!viewport_rid.is_valid()) {
			continue;
		}
		rs->viewport_set_parent_viewport(viewport_rid, next);
		next = viewport_rid;
	}

	if (order_changed) {
		prev_offscreen_pass_orders = offscreen_pass_orders;
	}
}

void Live2DRenderer::_render_offscreens(Csm::CubismModel &p_model, const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect) {
	RenderingServer *rs = RenderingServer::get_singleton();

	for (const int32_t pass : offscreen_pass_orders) {
		const OffscreenRenderData &o = offscreens[pass];
		if (!o.offscreen_viewport_rid.is_valid() || !o.offscreen_container_rid.is_valid() || !o.output_rid.is_valid()) {
			continue;
		}

		rs->canvas_item_set_visible(o.output_rid, false);

		rs->viewport_set_update_mode(o.offscreen_viewport_rid, RenderingServer::VIEWPORT_UPDATE_DISABLED);

		const float opacity = CLAMP(p_model.GetOffscreenOpacity(o.offscreen_index), 0.0f, 1.0f);
		rs->canvas_item_set_modulate(o.output_rid, Color(opacity, opacity, opacity, opacity));

		const Vector4 multiply_color = asVector4(multiply_and_screen_color.GetOffscreenMultiplyColor(o.offscreen_index));
		const Vector4 screen_color = asVector4(multiply_and_screen_color.GetOffscreenScreenColor(o.offscreen_index));
		_mat_update_color_params(o.material, multiply_color, screen_color, o.multiply_color, o.screen_color);

		if (!o.local_rect_accumulator.valid || opacity <= 0.0f) {
			rs->viewport_set_size(o.offscreen_viewport_rid, 2, 2);
			continue;
		}

		const Rect2 local_rect = o.local_rect_accumulator.rect();
		Rect2 rect = p_local_to_viewport.xform(local_rect).grow(2.0f);
		if (p_visible_rect.has_area()) {
			rect = rect.intersection(p_visible_rect);
		}
		if (!rect.has_area()) {
			rs->viewport_set_size(o.offscreen_viewport_rid, 2, 2);
			continue;
		}

		constexpr float QUANT = 64.0f;
		const Vector2 qmin = (rect.position / QUANT).floor() * QUANT;
		const Vector2 qsize = (rect.get_end() / QUANT).ceil() * QUANT - qmin;
		const Vector2i target_size = Vector2i(qsize);
		if (target_size.x <= 0 || target_size.y <= 0) {
			rs->viewport_set_size(o.offscreen_viewport_rid, 2, 2);
			continue;
		}

		rs->viewport_set_size(o.offscreen_viewport_rid, target_size.x, target_size.y);

		const Transform2D &container_transform = Transform2D(0.0f, -qmin) * p_local_to_viewport;
		rs->canvas_item_set_transform(o.offscreen_container_rid, container_transform);

		const Transform2D &output_transform = p_local_to_viewport.affine_inverse() * Transform2D(0.0f, qmin);
		rs->canvas_item_set_transform(o.output_rid, output_transform);

		Live2DClippingContext *mask_context = offscreen_masks.target_valid ? offscreen_masks.manager->get_context_for_offscreen(o.offscreen_index) : nullptr;
		if (mask_context) {
			_mat_set_clip_params(o.material, mask_context, output_transform);
		}

		const RID texture_rid = rs->viewport_get_texture(o.offscreen_viewport_rid);
		if (!texture_rid.is_valid()) {
			continue;
		}

		rs->canvas_item_set_visible(o.output_rid, true);
		rs->canvas_item_clear(o.output_rid);
		rs->canvas_item_add_texture_rect(o.output_rid, Rect2(Vector2(), target_size), texture_rid);

		rs->viewport_set_update_mode(o.offscreen_viewport_rid, RenderingServer::VIEWPORT_UPDATE_ONCE);

		if (o.parent_offscreen_index >= 0 && o.parent_offscreen_index < offscreens.size()) {
			offscreens.write[o.parent_offscreen_index].local_rect_accumulator.add(local_rect);
		}
	}
}

void Live2DRenderer::_release_drawables() {
	for (DrawableRenderData &d : drawables) {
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

	for (ClippingHolder &holder : drawable_masks.holders) {
		holder.target_materials.clear();
	}
}

void Live2DRenderer::_build_drawables(Csm::CubismModel &p_model, const Vector<int32_t> &p_drawable_parents) {
	_release_drawables();

	ERR_FAIL_COND(!drawable_masks.manager);

	const Csm::csmInt32 drawable_count = p_model.GetDrawableCount();
	if (drawable_count <= 0) {
		return;
	}

	drawables.resize(drawable_count);

	const RID root_parent_rid = blend_target ? blend_target->get_container_rid() : model_output_rid;
	ERR_FAIL_COND(!root_parent_rid.is_valid());
	ERR_FAIL_COND(render_context.offscreen_container_rids.size() != p_model.GetOffscreenCount());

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
		uint64_t surface_format = Mesh::ARRAY_FLAG_USE_DYNAMIC_UPDATE; // GL_DYNAMIC_DRAW
		rs->mesh_add_surface_from_arrays(mesh_rid, RenderingServer::PRIMITIVE_TRIANGLES, mesh_arrays, Array(), Dictionary(), surface_format);

		const int32_t parent_offscreen = p_drawable_parents[di];
		ERR_CONTINUE(parent_offscreen < -1 || parent_offscreen >= offscreens.size());

		const RID parent_rid = parent_offscreen >= 0 ? render_context.offscreen_container_rids[parent_offscreen] : root_parent_rid;
		ERR_CONTINUE(!parent_rid.is_valid());

		RID canvas_item_rid = rs->canvas_item_create();
		rs->canvas_item_set_parent(canvas_item_rid, parent_rid);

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

		const bool is_using_masking = mask_counts && mask_counts[di] > 0 && drawable_masks.target_valid;
		Live2DClippingContext *mask_context = is_using_masking ? drawable_masks.manager->get_context_for_drawable(di) : nullptr;

		const Ref<Shader> blend_shader = Live2DShaderLibrary::get_blend_shader(color_blend, alpha_blend, mask_context != nullptr);
		ERR_FAIL_COND(!blend_shader.is_valid());

		Ref<ShaderMaterial> material;
		material.instantiate();
		material->set_shader(blend_shader);

		rs->canvas_item_set_material(canvas_item_rid, material->get_rid());

		const bool is_masked = Live2DShaderLibrary::is_masked(blend_shader);
		if (is_masked) {
			material->set_shader_parameter("mask_inverted", p_model.GetDrawableInvertedMask(di));

			const int32_t mask_context_index = drawable_masks.manager->get_mask_context_index(mask_context);
			if (mask_context_index >= 0 && mask_context_index < drawable_masks.holders.size()) {
				drawable_masks.holders.write[mask_context_index].target_materials.push_back(material);
			}
		}

		const bool requires_backbuffer = Live2DShaderLibrary::requires_backbuffer(blend_shader);
		if (requires_backbuffer) {
			material->set_shader_parameter("color_blend_mode", color_blend);
			material->set_shader_parameter("alpha_blend_mode", alpha_blend);

			rs->canvas_item_set_copy_to_backbuffer(canvas_item_rid, true, Rect2());
		}

		DrawableRenderData data;
		data.multiply_color = asVector4(multiply_and_screen_color.GetDrawableMultiplyColor(di));
		data.screen_color = asVector4(multiply_and_screen_color.GetDrawableScreenColor(di));
		_mat_set_color_params(material, data.multiply_color, data.screen_color);
		data.drawable_index = di;
		data.parent_offscreen_index = parent_offscreen;
		data.draw_index = draw_index;
		data.canvas_item_rid = canvas_item_rid;
		data.texture_rid = render_context.get_texture_rid(p_model.GetDrawableTextureIndex(di));
		data.mesh_rid = mesh_rid;
		data.material = material;
		drawables.write[di] = data;
	}

	drawables.sort();
}

void Live2DRenderer::_cache_render_orders(const Csm::csmInt32 *p_render_orders, int32_t p_total_count) {
	ERR_FAIL_COND(!p_render_orders);

	prev_render_orders.resize(p_total_count);
	memcpy(prev_render_orders.ptrw(), p_render_orders, p_total_count * sizeof(int32_t));
}

void Live2DRenderer::_update_render_orders(Csm::CubismModel &p_model) {
	if (drawables.is_empty() && offscreens.is_empty()) {
		return;
	}

	const Csm::csmInt32 *render_orders = p_model.GetRenderOrders();
	ERR_FAIL_COND(!render_orders);

	const int32_t drawable_count = p_model.GetDrawableCount();
	const int32_t offscreen_count = p_model.GetOffscreenCount();
	const int32_t total_count = drawable_count + offscreen_count;

	bool order_changed = prev_render_orders.size() != total_count;
	if (!order_changed) {
		order_changed = memcmp(render_orders, prev_render_orders.ptr(), total_count * sizeof(int32_t)) != 0;
	}
	if (!order_changed) {
		return;
	}

	RenderingServer *rs = RenderingServer::get_singleton();
	for (int32_t i = 0; i < drawables.size(); ++i) {
		DrawableRenderData &d = drawables.write[i];
		if (d.drawable_index < 0 || d.drawable_index >= drawable_count || !d.canvas_item_rid.is_valid()) {
			continue;
		}
		d.draw_index = MAX(render_orders[d.drawable_index], 0);
		rs->canvas_item_set_draw_index(d.canvas_item_rid, d.draw_index);
	}
	for (int32_t i = 0; i < offscreens.size(); ++i) {
		OffscreenRenderData &o = offscreens.write[i];
		if (o.offscreen_index < 0 || o.offscreen_index >= offscreen_count || !o.output_rid.is_valid()) {
			continue;
		}
		o.draw_index = MAX(render_orders[drawable_count + o.offscreen_index], 0);
		rs->canvas_item_set_draw_index(o.output_rid, o.draw_index);
	}

	drawables.sort();
	_sort_offscreen_pass_orders();

	_cache_render_orders(render_orders, total_count);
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

	const Csm::csmFloat32 *vertices = p_model.GetDrawableVertices(di);
	if (!vertices) {
		return;
	}

	ERR_FAIL_COND_MSG(mvp_matrix.size() != 16, "[GDLive2D] MVP matrix was not set before drawing.");
	const float *mvp = mvp_matrix.ptr();

	PackedByteArray vertex_buffer;
	vertex_buffer.resize(vcount * sizeof(Vertex));

	float min_x = 1e30f, min_y = 1e30f, max_x = -1e30f, max_y = -1e30f;
	for (Csm::csmInt32 vi = 0; vi < vcount; ++vi) {
		const Csm::csmFloat32 vx = vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep];
		const Csm::csmFloat32 vy = vertices[Csm::Constant::VertexOffset + vi * Csm::Constant::VertexStep + 1];

		const Csm::csmFloat32 x = mvp[0] * vx + mvp[4] * vy + mvp[12];
		const Csm::csmFloat32 y = mvp[1] * vx + mvp[5] * vy + mvp[13];
		const Csm::csmFloat32 w = mvp[3] * vx + mvp[7] * vy + mvp[15];

		Vector2 pos;
		if (w != 0.0f && w != 1.0f) {
			pos = Vector2(x / w, -(y / w));
		} else {
			pos = Vector2(x, -y);
		}

		_encode_vertex_buffer(vertex_buffer, vi, pos.x, pos.y);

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
	rs->mesh_surface_update_vertex_region(d.mesh_rid, 0, 0, vertex_buffer);

	if (max_x >= min_x && max_y >= min_y) {
		rs->mesh_set_custom_aabb(d.mesh_rid, AABB(Vector3(min_x, min_y, 0.0f), Vector3(max_x - min_x, max_y - min_y, 0.0f)));

		const Rect2 local_rect(Vector2(min_x, min_y), Vector2(max_x - min_x, max_y - min_y));
		local_rect_accumulator.add(local_rect);
		if (d.parent_offscreen_index >= 0 && d.parent_offscreen_index < offscreens.size()) {
			offscreens.write[d.parent_offscreen_index].local_rect_accumulator.add(local_rect);
		}
	}

	rs->canvas_item_clear(ci);
	rs->canvas_item_add_mesh(ci, d.mesh_rid, Transform2D(), Color(1, 1, 1, 1), d.texture_rid);

	Live2DClippingContext *mask_context = drawable_masks.target_valid ? drawable_masks.manager->get_context_for_drawable(di) : nullptr;
	if (mask_context) {
		_mat_set_clip_params(d.material, mask_context);
	}

	const Vector4 multiply_color = asVector4(multiply_and_screen_color.GetDrawableMultiplyColor(di));
	const Vector4 screen_color = asVector4(multiply_and_screen_color.GetDrawableScreenColor(di));
	_mat_update_color_params(d.material, multiply_color, screen_color, d.multiply_color, d.screen_color);

	rs->canvas_item_set_modulate(ci, Color(1, 1, 1, CLAMP(opacity, 0.0f, 1.0f)));
}

Live2DRenderer::Live2DRenderer(const Live2DRenderContext &p_context, Csm::CubismModel &p_model) :
		render_context(p_context),
		multiply_and_screen_color(p_model.GetOverrideMultiplyAndScreenColor()) {
	drawable_masks.target_valid = _is_mask_target_valid(p_context.drawable_mask_viewport_rids, p_context.drawable_mask_container_rids);
	if (p_model.IsUsingMasking() && !drawable_masks.target_valid) {
		ERR_PRINT_ED("[GDLive2D] Mask viewports are not configured; masking will be skipped.");
	}
	offscreen_masks.target_valid = _is_mask_target_valid(p_context.offscreen_mask_viewport_rids, p_context.offscreen_mask_container_rids);
	if (p_model.IsUsingMaskingForOffscreen() && !offscreen_masks.target_valid) {
		ERR_PRINT_ED("[GDLive2D] Offscreen mask viewports are not configured; masking will be skipped.");
	}

	drawable_masks.manager = CSM_NEW(Live2DClippingManager);
	ERR_FAIL_COND(!drawable_masks.manager);
	offscreen_masks.manager = CSM_NEW(Live2DClippingManager);
	ERR_FAIL_COND(!offscreen_masks.manager);

	drawable_masks.manager->Initialize(p_model, p_context.drawable_mask_viewport_rids.size(), DrawableObjectType::DrawableObjectType_Drawable);
	drawable_masks.manager->SetClippingMaskBufferSize(DEFAULT_MASK_SIZE, DEFAULT_MASK_SIZE);
	offscreen_masks.manager->Initialize(p_model, p_context.offscreen_mask_viewport_rids.size(), DrawableObjectType::DrawableObjectType_Offscreen);
	offscreen_masks.manager->SetClippingMaskBufferSize(DEFAULT_MASK_SIZE, DEFAULT_MASK_SIZE);

	RenderingServer *rs = RenderingServer::get_singleton();
	model_output_rid = rs->canvas_item_create();
	rs->canvas_item_set_parent(model_output_rid, p_context.base_rid);

	if (p_model.IsBlendModeEnabled()) {
		blend_target = memnew(Live2DBlendTarget(p_context, model_output_rid));
	}

	Vector<int32_t> offscreen_parents;
	Vector<int32_t> drawable_parents;
	_setup_render_parents(p_model, offscreen_parents, drawable_parents);

	_build_masks(p_model, drawable_masks, p_context.drawable_mask_viewport_rids, p_context.drawable_mask_container_rids);
	_build_masks(p_model, offscreen_masks, p_context.offscreen_mask_viewport_rids, p_context.offscreen_mask_container_rids);
	_build_offscreens(p_model, offscreen_parents);
	_build_drawables(p_model, drawable_parents);
	_cache_render_orders(p_model.GetRenderOrders(), p_model.GetDrawableCount() + p_model.GetOffscreenCount());
}

Live2DRenderer::~Live2DRenderer() {
	_release_drawables();
	_release_offscreens();
	_release_masks(drawable_masks);
	_release_masks(offscreen_masks);

	if (blend_target) {
		memdelete(blend_target);
		blend_target = nullptr;
	}

	if (model_output_rid.is_valid()) {
		_free_rid(model_output_rid);
		model_output_rid = RID();
	}

	CSM_DELETE_SELF(Live2DClippingManager, drawable_masks.manager);
	CSM_DELETE_SELF(Live2DClippingManager, offscreen_masks.manager);
}

void Live2DRenderer::update_mask_size(const Vector2i &p_size) {
	ERR_FAIL_COND(p_size.x <= 0 || p_size.y <= 0);

	RenderingServer *rs = RenderingServer::get_singleton();
	auto update_state = [&](MaskRenderState &r_state) {
		if (!r_state.manager || !r_state.target_valid) {
			return;
		}

		const Csm::CubismVector2 mask_size = r_state.manager->GetClippingMaskBufferSize();
		if (p_size == Vector2i(mask_size.X, mask_size.Y)) {
			return;
		}
		r_state.manager->SetClippingMaskBufferSize(p_size.x, p_size.y);

		for (const RID &background_rid : r_state.background_rids) {
			rs->canvas_item_clear(background_rid);
			rs->canvas_item_add_rect(background_rid, Rect2(Vector2(), p_size), Color(1, 1, 1, 1));
		}
		for (ClippingHolder &holder : r_state.holders) {
			holder.material->set_shader_parameter("mask_size", Vector2(p_size.x, p_size.y));
		}
	};

	update_state(drawable_masks);
	update_state(offscreen_masks);
}

void Live2DRenderer::update_masks(Csm::CubismModel &p_model) {
	_update_mask_sources(p_model, offscreen_masks, DrawableObjectType::DrawableObjectType_Offscreen);
	_update_mask_sources(p_model, drawable_masks, DrawableObjectType::DrawableObjectType_Drawable);
	_update_mask_texture(offscreen_masks, render_context.offscreen_mask_viewport_rids);
	_update_mask_texture(drawable_masks, render_context.drawable_mask_viewport_rids);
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
	for (OffscreenRenderData &o : offscreens) {
		o.local_rect_accumulator.reset();
	}
}

void Live2DRenderer::draw_model(Csm::CubismModel &p_model) {
	_update_render_orders(p_model);
	for (const DrawableRenderData &d : drawables) {
		_render_drawable(p_model, d);
	}
}

void Live2DRenderer::post_draw(Csm::CubismModel &p_model, const Transform2D &p_local_to_viewport, const Rect2 &p_visible_rect, const RID &p_root_viewport_rid) {
	if (blend_target) {
		blend_target->post_draw(p_local_to_viewport, p_visible_rect, get_local_rect());
	}

	if (!offscreens.is_empty()) {
		_sort_offscreen_viewports(p_root_viewport_rid);
		_render_offscreens(p_model, p_local_to_viewport, p_visible_rect);
	}
}

Rect2 Live2DRenderer::get_local_rect() const {
	if (!local_rect_accumulator.valid) {
		return Rect2();
	}
	return local_rect_accumulator.rect();
}

Rect2 Live2DRenderer::get_drawable_local_rect(int32_t p_drawable_index) const {
	if (p_drawable_index < 0) {
		return Rect2();
	}

	for (const DrawableRenderData &d : drawables) {
		if (d.drawable_index != p_drawable_index || !d.mesh_rid.is_valid()) {
			continue;
		}

		const AABB aabb = RenderingServer::get_singleton()->mesh_get_custom_aabb(d.mesh_rid);
		return Rect2(Vector2(aabb.position.x, aabb.position.y), Vector2(aabb.size.x, aabb.size.y));
	}

	return Rect2();
}
