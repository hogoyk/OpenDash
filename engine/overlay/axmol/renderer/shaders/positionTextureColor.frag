#version 310 es
#include "base.glsl"
precision highp float;
precision highp int;

// OpenDash: depth tests before shading (no discard, no depth write: same result) - GDRangeNode's occlusion pre-pass
#ifndef AXSLC_TARGET_GLSL   // (GLSL ES 3.00 / WebGL 2 has no early_fragment_tests: the web build failed to link it)
layout(early_fragment_tests) in;
#endif

layout(location = COLOR0) in vec4 v_color;
layout(location = TEXCOORD0) in vec2 v_texCoord;

layout(set = SAMPLER_SET, binding = 0) uniform sampler2D u_tex0;

layout(location = SV_Target0) out vec4 FragColor;

void main()
{
    FragColor = v_color * texture(u_tex0, v_texCoord);
}
