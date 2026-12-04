#pragma once

#include <Model/CubismModel.hpp>
#include <Rendering/CubismClippingManager.hpp>
#include <Rendering/CubismRenderer.hpp>

class Live2DClippingContext;

struct Live2DMaskTargetStub {};

using Live2DClippingManagerBase = Csm::Rendering::CubismClippingManager<Live2DClippingContext, Live2DMaskTargetStub>;

class Live2DClippingContext : public Csm::Rendering::CubismClippingContext {
	Live2DClippingManagerBase *manager = nullptr;

public:
	Live2DClippingContext(Live2DClippingManagerBase *p_manager, Csm::CubismModel &p_model, const Csm::csmInt32 *p_clipping_drawable_indices, Csm::csmInt32 p_clip_count);

	Live2DClippingManagerBase *get_clipping_manager() const { return manager; }
};

class Live2DClippingManager : public Live2DClippingManagerBase {
public:
	Live2DClippingManager();

	void setup_clipping_context(Csm::CubismModel &p_model, Csm::Rendering::CubismRenderer::DrawableObjectType p_type);

	int32_t get_mask_context_count() const;
	Live2DClippingContext *get_mask_context(int32_t p_index) const;
	int32_t get_mask_context_index(const Live2DClippingContext *p_context) const;
	Live2DClippingContext *get_context_for_drawable(int32_t p_drawable_index) const;
	Live2DClippingContext *get_context_for_offscreen(int32_t p_offscreen_index) const;
};
