#version 310 es
#include "base.glsl"
// OpenDash GPU translation (GDRangeNode): positionTextureColor_vs plus a per-run table of object displacements; a_position.z
// is the vertex's owner index (0 = none). A zero displacement leaves the position exactly as positionTextureColor_vs.

layout(location = POSITION) in vec4 a_position;
layout(location = TEXCOORD0) in vec2 a_texCoord;
layout(location = COLOR0) in vec4 a_color;

layout(location = COLOR0) out vec4 v_color;
layout(location = TEXCOORD0) out vec2 v_texCoord;

layout(std140, set = UNIFORM_SET, binding = VS_UB_BINDING) uniform vs_ub {
    mat4 u_MVPMatrix;
    vec4 u_offsets[32];   // (16 owners) owner i: [2i] = its 2x2 part (column-major), [2i + 1].xy = its translation
};

void main()
{
    int i = int(a_position.z);
    vec4 m = u_offsets[i * 2];
    vec2 t = u_offsets[i * 2 + 1].xy;
    // (owner 0 / an owner drawn where its node is: m = identity, t = 0 - x * 1 + y * 0 + 0 == x)
    vec2 p = vec2(m.x * a_position.x + m.z * a_position.y, m.y * a_position.x + m.w * a_position.y) + t;
    gl_Position = u_MVPMatrix * vec4(p, 0.0, 1.0);
    v_color = a_color;
    v_texCoord = a_texCoord;
}
