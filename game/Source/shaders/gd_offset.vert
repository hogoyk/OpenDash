#version 310 es
#include "base.glsl"
// OpenDash GPU translation (GDRangeNode): positionTextureColor's vertex shader plus a per-run table of object displacements
// (a_position.z = owner + 512 * quad). Occlusion pre-pass: depth 1 - (2k + u_depth.z) * 2^-20 (OdOcclusion.h), not 2^-22: ANGLE on D3D11 remaps clip z in fp32.

layout(location = POSITION) in vec4 a_position;
layout(location = TEXCOORD0) in vec2 a_texCoord;
layout(location = COLOR0) in vec4 a_color;

layout(location = COLOR0) out vec4 v_color;
layout(location = TEXCOORD0) out vec2 v_texCoord;

layout(std140, set = UNIFORM_SET, binding = VS_UB_BINDING) uniform vs_ub {
    mat4 u_MVPMatrix;
    vec4 u_depth;          // x = the segment's first draw order, y = 1: write the depth, z = 2 / 3 (see above)
};
// (its own block: the camera moves the MVP every frame, the owner table changes only when its owners do - the Vulkan
// backend keeps an unchanged one where it was uploaded instead of copying it again for every draw, ProgramState::odCachedBlock)
layout(std140, set = UNIFORM_SET, binding = 2) uniform vs_owners {
    vec4 u_offsets[1018];  // (509 owners - GDRangeNode::kMaxOwners) owner i: [2i] = its 2x2 part (column-major), [2i + 1].xy = its translation, .z = its group alpha
};

void main()
{
    // (GDRangeNode::unifyOn: a negative z marks an additive quad in a unified-blend run - z = -(owner + 512 * quad) - 1; its
    // vertex alpha goes to the fragment shader as -a - 1, gd_discard.frag)
    float zz = a_position.z;
    bool additive = zz < 0.0;
    if (additive) zz = -zz - 1.0;
    float quad = floor(zz * (1.0 / 512.0));
    int i = int(zz - quad * 512.0);
    vec4 m = u_offsets[i * 2];
    vec4 tt = u_offsets[i * 2 + 1];
    vec2 t = tt.xy;
    // (the owner's group alpha: its quads' colours are premultiplied and left without it - GameObject::update)
    float ga = tt.z;
    // (owner 0 / an owner drawn where its node is: m = identity, t = 0 - x * 1 + y * 0 + 0 == x)
    vec2 p = vec2(m.x * a_position.x + m.z * a_position.y, m.y * a_position.x + m.w * a_position.y) + t;
    gl_Position = u_MVPMatrix * vec4(p, 0.0, 1.0);
    vec4 src = a_color;
    if (u_depth.y > 0.5)
    {
        float k = u_depth.x + quad;
        gl_Position.z = (1.0 - (2.0 * k + u_depth.z) * (1.0 / 1048576.0)) * gl_Position.w;
        // collapsed (hides nothing): an occluder of a not fully opaque owner
        if (u_depth.z < 2.5 && (ga < 1.0 || src.a < 1.0)) gl_Position = vec4(0.0);
    }
    vec4 col = src * ga;
    v_color = col;
    if (additive) v_color.a = -col.a - 1.0;
    v_texCoord = a_texCoord;
}
