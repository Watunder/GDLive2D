#pragma once

#ifdef GDEXTENSION
#include <godot_cpp/classes/shader.hpp>
using namespace godot;
#elif defined(GODOT_MODULE)
#include "scene/resources/shader.h"
#endif

namespace Live2DShaderLibrary {

Ref<Shader> get_blend_shader(int32_t p_color_blend, int32_t p_alpha_blend, bool p_masked, bool p_source_pma = false);

Ref<Shader> get_mask_shader();

bool requires_backbuffer(const Ref<Shader> &p_shader);

bool is_masked(const Ref<Shader> &p_shader);

void prepare();

void release();

} // namespace Live2DShaderLibrary
