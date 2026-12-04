#include "live2d_clipping_manager.h"

Live2DClippingManager::Live2DClippingManager() {
	_currentMaskBuffer = nullptr;
}

Live2DClippingContext::Live2DClippingContext(Live2DClippingManagerBase *p_manager, Csm::CubismModel &p_model,
		const Csm::csmInt32 *p_clipping_drawable_indices, Csm::csmInt32 p_clip_count) :
		Csm::Rendering::CubismClippingContext(p_clipping_drawable_indices, p_clip_count) {
	_isUsing = false;
	_bufferIndex = 0;

	manager = p_manager;
	(void)p_model;
}

int32_t Live2DClippingManager::get_mask_context_count() const {
	return static_cast<int32_t>(_clippingContextListForMask.GetSize());
}

Live2DClippingContext *Live2DClippingManager::get_mask_context(int32_t p_index) const {
	return _clippingContextListForMask[p_index];
}

int32_t Live2DClippingManager::get_mask_context_index(const Live2DClippingContext *p_context) const {
	for (Csm::csmUint32 i = 0; i < _clippingContextListForMask.GetSize(); ++i) {
		if (_clippingContextListForMask[i] == p_context) {
			return static_cast<int32_t>(i);
		}
	}
	return -1;
}

Live2DClippingContext *Live2DClippingManager::get_context_for_drawable(int32_t p_drawable_index) const {
	if (p_drawable_index < 0 || p_drawable_index >= static_cast<int32_t>(_clippingContextListForDraw.GetSize())) {
		return nullptr;
	}
	return _clippingContextListForDraw[p_drawable_index];
}

Live2DClippingContext *Live2DClippingManager::get_context_for_offscreen(int32_t p_offscreen_index) const {
	if (p_offscreen_index < 0 || p_offscreen_index >= static_cast<int32_t>(_clippingContextListForOffscreen.GetSize())) {
		return nullptr;
	}
	return _clippingContextListForOffscreen[p_offscreen_index];
}

void Live2DClippingManager::setup_clipping_context(Csm::CubismModel &p_model, Csm::Rendering::CubismRenderer::DrawableObjectType p_type) {
	Csm::csmInt32 using_clip_count = 0;
	for (Csm::csmUint32 i = 0; i < _clippingContextListForMask.GetSize(); ++i) {
		Live2DClippingContext *cc = _clippingContextListForMask[i];
		CalcClippedTotalBounds(p_model, cc, p_type);
		if (cc->_isUsing) {
			++using_clip_count;
		}
	}
	if (using_clip_count <= 0) {
		return;
	}

	SetupLayoutBounds(using_clip_count);

	constexpr Csm::csmFloat32 kMargin = 0.05f;
	constexpr Csm::csmBool kIsRightHanded = false;

	for (Csm::csmUint32 i = 0; i < _clippingContextListForMask.GetSize(); ++i) {
		Live2DClippingContext *ctx = _clippingContextListForMask[i];
		if (!ctx->_isUsing) {
			continue;
		}

		_tmpBoundsOnModel.SetRect(ctx->_allClippedDrawRect);
		_tmpBoundsOnModel.Expand(ctx->_allClippedDrawRect->Width * kMargin, ctx->_allClippedDrawRect->Height * kMargin);

		const Csm::csmFloat32 scale_x = ctx->_layoutBounds->Width / _tmpBoundsOnModel.Width;
		const Csm::csmFloat32 scale_y = ctx->_layoutBounds->Height / _tmpBoundsOnModel.Height;

		CreateMatrixForMask(kIsRightHanded, ctx->_layoutBounds, scale_x, scale_y);
		ctx->_matrixForMask.SetMatrix(_tmpMatrixForMask.GetArray());
		ctx->_matrixForDraw.SetMatrix(_tmpMatrixForDraw.GetArray());
	}
}
