#version 310 es
#include "base.glsl"
precision highp float;
precision highp int;

// OpenDash: positionTextureColor_fs that drops fully transparent (0,0,0,0) fragments, for runs whose blend keeps the
// destination for a zero source (GDRangeNode::gpuProgramFor): same pixels, less blending.
#ifndef AXSLC_TARGET_GLSL   // (GLSL ES 3.00 / WebGL 2 has no early_fragment_tests)
layout(early_fragment_tests) in;
#endif

layout(location = COLOR0) in vec4 v_color;
layout(location = TEXCOORD0) in vec2 v_texCoord;

layout(set = SAMPLER_SET, binding = 0) uniform sampler2D u_tex0;

layout(location = SV_Target0) out vec4 FragColor;

void main()
{
    // (negative alpha = an additive quad of a unified-blend run: under {ONE, ONE_MINUS_SRC_ALPHA} it blends as {SRC_ALPHA, ONE})
    vec4 vc = v_color;
    bool additive = vc.a < -0.5;
    if (additive) vc.a = -vc.a - 1.0;
    vec4 c = vc * texture(u_tex0, v_texCoord);
    if (c == vec4(0.0))
        discard;
    FragColor = additive ? vec4(c.rgb * c.a, 0.0) : c;
}
