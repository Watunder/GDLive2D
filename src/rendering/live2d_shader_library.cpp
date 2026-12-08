#include "live2d_shader_library.h"

#include <Live2DCubismCore.hpp>

#include <array>

namespace {

constexpr const char *LIVE2D_BLEND_SHADER_SOURCE = R"(
shader_type canvas_item;

#if defined(GODOT_BLEND_ADD)
render_mode blend_add;
#elif defined(GODOT_BLEND_MULTIPLY)
render_mode blend_mul;
#elif defined(CUSTOM_BLEND_MODE)
render_mode blend_disabled;
#else
render_mode blend_premul_alpha;
#endif

uniform bool source_pma = false;
uniform vec4 multiply_color = vec4(1.0);
uniform vec4 screen_color = vec4(0.0);

#ifdef CUSTOM_BLEND_MODE
uniform sampler2D blend_texture : hint_screen_texture, repeat_disable, filter_nearest;
uniform int color_blend_mode = 0;
uniform int alpha_blend_mode = 0;
#endif

#ifdef MASKED
uniform sampler2D mask_texture : filter_linear, repeat_disable;
uniform bool mask_inverted = false;
uniform vec4 mask_channel = vec4(1.0, 0.0, 0.0, 0.0);
uniform vec4 clip_row0 = vec4(1.0, 0.0, 0.0, 0.0);
uniform vec4 clip_row1 = vec4(0.0, 1.0, 0.0, 0.0);
varying vec2 mask_uv;
#endif

void vertex() {
#ifdef MASKED
    vec4 position = vec4(VERTEX, 0.0, 1.0);
    mask_uv = vec2(dot(clip_row0, position), dot(clip_row1, position));
#endif
}

vec4 live2d_apply_colors(vec4 color) {
    color.rgb *= multiply_color.rgb;
    float screen_alpha = source_pma ? color.a : 1.0;
    color.rgb = color.rgb + screen_color.rgb * screen_alpha - (color.rgb * screen_color.rgb);
    return color;
}

#ifdef MASKED
float live2d_mask_value() {
    vec4 mask_color = texture(mask_texture, mask_uv);
    float value = dot(vec4(1.0) - mask_color, mask_channel);
    return mask_inverted ? 1.0 - value : value;
}
#endif

vec4 live2d_premultiplied_to_straight(vec4 source) {
    if (abs(source.a) < 0.00001) {
        source.rgb = vec3(0.0);
    } else {
        source.rgb /= source.a;
    }
    return source;
}

#ifdef CUSTOM_BLEND_MODE
float live2d_color_burn(float source, float destination) {
    if (abs(destination - 1.0) < 0.000001) {
        return 1.0;
    } else if (abs(source) < 0.000001) {
        return 0.0;
    }
    return 1.0 - min(1.0, (1.0 - destination) / source);
}

float live2d_color_dodge(float source, float destination) {
    if (destination <= 0.0) {
        return 0.0;
    } else if (source == 1.0) {
        return 1.0;
    }
    return min(1.0, destination / (1.0 - source));
}

float live2d_overlay(float source, float destination) {
    float mul = 2.0 * source * destination;
    float scr = 1.0 - 2.0 * (1.0 - source) * (1.0 - destination);
    return destination < 0.5 ? mul : scr;
}

float live2d_soft_light(float source, float destination) {
    float val1 = destination - (1.0 - 2.0 * source) * destination * (1.0 - destination);
    float val2 = destination + (2.0 * source - 1.0) * destination * ((16.0 * destination - 12.0) * destination + 3.0);
    float val3 = destination + (2.0 * source - 1.0) * (sqrt(destination) - destination);
    if (source <= 0.5) {
        return val1;
    } else if (destination <= 0.25) {
        return val2;
    }
    return val3;
}

float live2d_hard_light(float source, float destination) {
    float mul = 2.0 * source * destination;
    float scr = 1.0 - 2.0 * (1.0 - source) * (1.0 - destination);
    return source < 0.5 ? mul : scr;
}

float live2d_linear_light(float source, float destination) {
    float burn = max(0.0, 2.0 * source + destination - 1.0);
    float dodge = min(1.0, 2.0 * (source - 0.5) + destination);
    return source < 0.5 ? burn : dodge;
}

float live2d_get_max(vec3 color) {
    return max(color.r, max(color.g, color.b));
}

float live2d_get_min(vec3 color) {
    return min(color.r, min(color.g, color.b));
}

float live2d_saturation(vec3 color) {
    return live2d_get_max(color) - live2d_get_min(color);
}

float live2d_luma(vec3 color) {
    return 0.30 * color.r + 0.59 * color.g + 0.11 * color.b;
}

vec3 live2d_clip_color(vec3 color) {
    float luma = live2d_luma(color);
    float maxv = live2d_get_max(color);
    float minv = live2d_get_min(color);
    vec3 output_color = color;
    output_color = minv < 0.0 ? luma + (output_color - luma) * luma / (luma - minv) : output_color;
    output_color = maxv > 1.0 ? luma + (output_color - luma) * (1.0 - luma) / (maxv - luma) : output_color;
    return output_color;
}

vec3 live2d_set_luma(vec3 color, float luma) {
    return live2d_clip_color(color + (luma - live2d_luma(color)));
}

vec3 live2d_set_saturation(vec3 color, float saturation) {
    float maxv = live2d_get_max(color);
    float minv = live2d_get_min(color);
    float medv = color.r + color.g + color.b - maxv - minv;
    float output_max = minv < maxv ? saturation : 0.0;
    float output_med = minv < maxv ? (medv - minv) * saturation / (maxv - minv) : 0.0;
    float output_min = 0.0;
    if (color.r == maxv) {
        return color.b < color.g ? vec3(output_max, output_med, output_min) : vec3(output_max, output_min, output_med);
    } else if (color.g == maxv) {
        return color.r < color.b ? vec3(output_min, output_max, output_med) : vec3(output_med, output_max, output_min);
    }
    return color.g < color.r ? vec3(output_med, output_min, output_max) : vec3(output_min, output_med, output_max);
}

vec3 live2d_color_blend(vec3 source, vec3 destination) {
    if (color_blend_mode == 0) { // csmColorBlendType_Normal
        return source;
    } else if (color_blend_mode == 3) { // csmColorBlendType_Add
        return min(source + destination, vec3(1.0));
    } else if (color_blend_mode == 4) { // csmColorBlendType_AddGlow
        return source + destination;
    } else if (color_blend_mode == 5) { // csmColorBlendType_Darken
        return min(source, destination);
    } else if (color_blend_mode == 6) { // csmColorBlendType_Multiply
        return source * destination;
    } else if (color_blend_mode == 7) { // csmColorBlendType_ColorBurn
        return vec3(
            live2d_color_burn(source.r, destination.r),
            live2d_color_burn(source.g, destination.g),
            live2d_color_burn(source.b, destination.b));
    } else if (color_blend_mode == 8) { // csmColorBlendType_LinearBurn
        return max(vec3(0.0), source + destination - 1.0);
    } else if (color_blend_mode == 9) { // csmColorBlendType_Lighten
        return max(source, destination);
    } else if (color_blend_mode == 10) { // csmColorBlendType_Screen
        return source + destination - source * destination;
    } else if (color_blend_mode == 11) { // csmColorBlendType_ColorDodge
        return vec3(
            live2d_color_dodge(source.r, destination.r),
            live2d_color_dodge(source.g, destination.g),
            live2d_color_dodge(source.b, destination.b));
    } else if (color_blend_mode == 12) { // csmColorBlendType_Overlay
        return vec3(
            live2d_overlay(source.r, destination.r),
            live2d_overlay(source.g, destination.g),
            live2d_overlay(source.b, destination.b));
    } else if (color_blend_mode == 13) { // csmColorBlendType_SoftLight
        return vec3(
            live2d_soft_light(source.r, destination.r),
            live2d_soft_light(source.g, destination.g),
            live2d_soft_light(source.b, destination.b));
    } else if (color_blend_mode == 14) { // csmColorBlendType_HardLight
        return vec3(
            live2d_hard_light(source.r, destination.r),
            live2d_hard_light(source.g, destination.g),
            live2d_hard_light(source.b, destination.b));
    } else if (color_blend_mode == 15) { // csmColorBlendType_LinearLight
        return vec3(
            live2d_linear_light(source.r, destination.r),
            live2d_linear_light(source.g, destination.g),
            live2d_linear_light(source.b, destination.b));
    } else if (color_blend_mode == 16) { // csmColorBlendType_Hue
        return live2d_set_luma(live2d_set_saturation(source, live2d_saturation(destination)), live2d_luma(destination));
    } else if (color_blend_mode == 17) { // csmColorBlendType_Color
        return live2d_set_luma(source, live2d_luma(destination));
    }
    return source;
}

vec4 live2d_overlap_rgba(vec3 color, vec3 source, vec3 destination, vec3 parameter) {
    return vec4(color * parameter.x + source * parameter.y + destination * parameter.z, parameter.x + parameter.y + parameter.z);
}

vec4 live2d_alpha_blend(vec3 color, vec4 source, vec4 destination) {
    vec3 parameter;
    if (alpha_blend_mode == 0) { // csmAlphaBlendType_Over
        parameter = vec3(source.a * destination.a, source.a * (1.0 - destination.a), destination.a * (1.0 - source.a));
    } else if (alpha_blend_mode == 1) { // csmAlphaBlendType_Atop
        parameter = vec3(source.a * destination.a, 0.0, destination.a * (1.0 - source.a));
    } else if (alpha_blend_mode == 2) { // csmAlphaBlendType_Out
        parameter = vec3(0.0, 0.0, destination.a * (1.0 - source.a));
    } else if (alpha_blend_mode == 3) { // csmAlphaBlendType_ConjointOver
        parameter = vec3(min(source.a, destination.a), max(source.a - destination.a, 0.0), max(destination.a - source.a, 0.0));
    } else if (alpha_blend_mode == 4) { // csmAlphaBlendType_DisjointOver
        parameter = vec3(max(source.a + destination.a - 1.0, 0.0), min(source.a, 1.0 - destination.a), min(destination.a, 1.0 - source.a));
    }
    return live2d_overlap_rgba(color, source.rgb, destination.rgb, parameter);
}

vec4 live2d_custom_blend(vec4 source, vec4 destination) {
    if (source_pma) {
        source = live2d_premultiplied_to_straight(source);
    }
    destination = live2d_premultiplied_to_straight(destination);
    vec3 blended = live2d_color_blend(source.rgb, destination.rgb);
    return live2d_alpha_blend(blended, source, destination);
}
#endif

void fragment() {
    vec4 color = live2d_apply_colors(COLOR);
#ifdef MASKED
    float mask = live2d_mask_value();
    color.rgb *= source_pma ? mask : 1.0;
    color.a *= mask;
#endif

#ifdef CUSTOM_BLEND_MODE
    vec4 destination = texture(blend_texture, SCREEN_UV);
    if (source_pma && color_blend_mode == 1) { // AddCompatible
        COLOR = vec4(color.rgb + destination.rgb, destination.a);
    } else {
        COLOR = live2d_custom_blend(color, destination);
    }
#elif defined(GODOT_BLEND_MULTIPLY)
    vec3 factor = color.rgb * (source_pma ? 1.0 : color.a) + (1.0 - color.a);
    COLOR = vec4(factor, 1.0);
#elif defined(GODOT_BLEND_ADD)
    COLOR = color;
#else
    if (!source_pma) {
        color.rgb *= color.a;
    }
    COLOR = color;
#endif
}
)";

constexpr const char *LIVE2D_SETUP_MASK_SOURCE = R"(
shader_type canvas_item;
render_mode blend_mul;

uniform vec4 channel_flag = vec4(1.0, 0.0, 0.0, 0.0);
uniform vec4 layout_bounds = vec4(0.0, 0.0, 1.0, 1.0);
uniform vec2 mask_size = vec2(1.0);

void fragment() {
    vec2 position = VERTEX / mask_size;
    float is_inside = 
        step(layout_bounds.x, position.x) * 
        step(layout_bounds.y, position.y) *
        step(position.x, layout_bounds.z) *
        step(position.y, layout_bounds.w);
    float coverage = COLOR.a * is_inside;
    COLOR = vec4(vec3(1.0) - channel_flag.rgb * coverage, 1.0 - channel_flag.a * coverage);
}
)";

enum class BlendType : int32_t {
	OVER, // Normal/Over with premultiplied output.
	ADD,
	MUL,
	CUSTOM,
	COUNT,
};

enum class MaskType : int32_t {
	UNMASKED,
	MASKED,
	COUNT,
};

constexpr int32_t BLEND_SHADER_COUNT = static_cast<int32_t>(BlendType::COUNT) * static_cast<int32_t>(MaskType::COUNT);

constexpr int32_t SETUP_MASK_SHADER_INDEX = BLEND_SHADER_COUNT;

constexpr int32_t SHADER_COUNT = SETUP_MASK_SHADER_INDEX + 1;

std::array<Ref<Shader>, SHADER_COUNT> shaders;

constexpr BlendType _get_blend_type(int32_t p_color_blend, int32_t p_alpha_blend, bool p_source_pma) noexcept {
	if (p_color_blend == Live2D::Cubism::Core::csmColorBlendType_MultiplyCompatible) {
		return BlendType::MUL;
	}
	if (p_color_blend == Live2D::Cubism::Core::csmColorBlendType_AddCompatible && !p_source_pma) {
		return BlendType::ADD;
	}
	if (p_color_blend == Live2D::Cubism::Core::csmColorBlendType_Normal && p_alpha_blend == Live2D::Cubism::Core::csmAlphaBlendType_Over) {
		return BlendType::OVER;
	}
	return BlendType::CUSTOM;
}

constexpr MaskType _get_mask_type(bool p_masked) noexcept {
	return p_masked ? MaskType::MASKED : MaskType::UNMASKED;
}

constexpr int32_t _get_blend_shader_index(BlendType p_blend_type, MaskType p_mask_type) noexcept {
	return static_cast<int32_t>(p_blend_type) * static_cast<int32_t>(MaskType::COUNT) + static_cast<int32_t>(p_mask_type);
}

Ref<Shader> _make_shader(const String &p_code) {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(p_code);
	return shader;
}

constexpr const char *META_SHADER_REQUIRES_BACKBUFFER = "_shader_requires_backbuffer";
constexpr const char *META_SHADER_MASKED = "_shader_masked";

Ref<Shader> _get_blend_shader(BlendType p_blend_type, MaskType p_mask_type) {
	const int32_t index = _get_blend_shader_index(p_blend_type, p_mask_type);
	ERR_FAIL_INDEX_V(index, BLEND_SHADER_COUNT, Ref<Shader>());

	Ref<Shader> &shader = shaders[index];
	if (shader.is_null()) {
		String defines;
		if (p_blend_type == BlendType::ADD) {
			defines += "#define GODOT_BLEND_ADD\n";
		} else if (p_blend_type == BlendType::MUL) {
			defines += "#define GODOT_BLEND_MULTIPLY\n";
		} else if (p_blend_type == BlendType::CUSTOM) {
			defines += "#define CUSTOM_BLEND_MODE\n";
		}
		if (p_mask_type == MaskType::MASKED) {
			defines += "#define MASKED\n";
		}

		shader = _make_shader(defines + LIVE2D_BLEND_SHADER_SOURCE);
		shader->set_meta(META_SHADER_REQUIRES_BACKBUFFER, p_blend_type == BlendType::CUSTOM);
		shader->set_meta(META_SHADER_MASKED, p_mask_type == MaskType::MASKED);
	}
	return shader;
}

Ref<Shader> _get_mask_shader() {
	Ref<Shader> &shader = shaders[SETUP_MASK_SHADER_INDEX];
	if (shader.is_null()) {
		shader = _make_shader(LIVE2D_SETUP_MASK_SOURCE);
	}
	return shader;
}

} // namespace

namespace Live2DShaderLibrary {

Ref<Shader> get_blend_shader(int32_t p_color_blend, int32_t p_alpha_blend, bool p_masked, bool source_pma) {
	const BlendType blend_type = _get_blend_type(p_color_blend, p_alpha_blend, source_pma);
	const MaskType mask_type = _get_mask_type(p_masked);
	return _get_blend_shader(blend_type, mask_type);
}

Ref<Shader> get_mask_shader() {
	return _get_mask_shader();
}

bool requires_backbuffer(const Ref<Shader> &p_shader) {
	return p_shader.is_valid() && p_shader->get_meta(META_SHADER_REQUIRES_BACKBUFFER, false);
}

bool is_masked(const Ref<Shader> &p_shader) {
	return p_shader.is_valid() && p_shader->get_meta(META_SHADER_MASKED, false);
}

void prepare() {
	for (int32_t b = 0; b < static_cast<int32_t>(BlendType::COUNT); ++b) {
		for (int32_t m = 0; m < static_cast<int32_t>(MaskType::COUNT); ++m) {
			_get_blend_shader(static_cast<BlendType>(b), static_cast<MaskType>(m));
		}
	}
	_get_mask_shader();
}

void release() {
	for (Ref<Shader> &shader : shaders) {
		shader.unref();
	}
}

} // namespace Live2DShaderLibrary