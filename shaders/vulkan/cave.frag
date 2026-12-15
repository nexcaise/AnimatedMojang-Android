#version 450
// Vulkan counterpart of kCaveFs. Build with -DCUTOUT for the alpha-tested pass.
layout(set = 0, binding = 0) uniform sampler2D u_atlas;
layout(location = 0) in vec3 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
void main() {
    vec4 t = texture(u_atlas, v_uv);
#ifdef CUTOUT
    if (t.a < 0.05) discard;
    o_color = vec4(t.rgb * v_color, t.a);
#else
    o_color = vec4(t.rgb * v_color, 1.0);
#endif
}
