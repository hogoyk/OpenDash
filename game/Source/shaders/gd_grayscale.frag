#version 310 es
precision highp float;
precision highp int;

// GD 2.2091 CCSpriteGrayscale::shaderBody (0x4cf10), verbatim: the tinted texel dotted with u_lum (CCSpriteGrayscale
// +0x25c..+0x264), divided by the tint's mean, times the tint again. u_lum.w is unused (std140 vec4).

layout(location = COLOR0) in vec4 v_color;
layout(location = TEXCOORD0) in vec2 v_texCoord;

layout(set = 1, binding = 0) uniform sampler2D u_tex0;

layout(std140, set = 0, binding = 1) uniform fs_ub {
    vec4 u_lum;
};

layout(location = SV_Target0) out vec4 FragColor;

void main()
{
    vec4 color = texture(u_tex0, v_texCoord);
    float gray = dot(color.rgb * v_color.rgb, u_lum.rgb);
    float normalization = (v_color.r + v_color.g + v_color.b) / 3.0;
    gray /= normalization;  // Adjust for tint brightness
    FragColor = vec4(v_color.rgb * vec3(gray), color.a * v_color.a);
}
