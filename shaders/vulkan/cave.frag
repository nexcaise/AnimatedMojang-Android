#version 450
// Vulkan counterpart of kCaveFs. Build with -DCUTOUT for the alpha-tested pass, -DPARTICLE for the particle pass.
layout(set = 0, binding = 0) uniform sampler2D u_atlas;
layout(location = 0) in vec3 v_color;
layout(location = 1) in vec2 v_uv;
#ifdef PARTICLE
layout(location = 2) in float v_alpha;
#endif
layout(location = 0) out vec4 o_color;
void main() {
    vec4 t = texture(u_atlas, v_uv);
#ifdef PARTICLE
    float a = t.a * v_alpha;
    if (a < 0.01) discard;
    o_color = vec4(t.rgb * v_color, a);
#elif defined(CUTOUT)
    if (t.a < 0.05) discard;
    o_color = vec4(t.rgb * v_color, t.a);
#else
    o_color = vec4(t.rgb * v_color, 1.0);
#endif
}
