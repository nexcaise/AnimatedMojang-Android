#version 450
// Vulkan counterpart of kCaveVs in CaveGlesRenderer.cpp (same math, same attribute layout). -DPARTICLE for the particle pass.
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_color;   // rgb = baked light, a = 1 for animated lava
layout(location = 2) in vec2 a_uv;
layout(push_constant) uniform Push {
    mat4 mvp;        // already converted to Vulkan clip space (z in [0,1])
    float lavaOffset;
} pc;
layout(location = 0) out vec3 v_color;
layout(location = 1) out vec2 v_uv;
#ifdef PARTICLE
layout(location = 2) out float v_alpha;
#endif
void main() {
    gl_Position = pc.mvp * vec4(a_position, 1.0);
    v_color = a_color.rgb;
#ifdef PARTICLE
    v_alpha = a_color.a;   // opacity of the particle (a = 1 would be the lava flag in the cave mesh)
    v_uv = a_uv;
#else
    v_uv = a_uv + vec2(0.0, pc.lavaOffset * a_color.a);
#endif
}
