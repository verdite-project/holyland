#version 450
// A blit between a colour target that holds light above white and an 8-bit image (pcr_common.h's SCN_HDR), which a
// blit cannot make: its colours are over SCN_HDR_RANGE in the one and not in the other (scn_draw.cpp's relight). Each
// pixel the source's nearest, its colour times the factor (the target cuts it at the most it holds), its alpha kept.
layout(set = 0, binding = 0) uniform sampler2D u_src;
layout(push_constant) uniform Push {
    ivec2 dst_at;
    ivec2 src_at;
    vec2 ratio; // (source pixels a pixel made)
    float factor;
} push;
layout(location = 0) out vec4 o_color;

void main() {
    vec4 c = texelFetch(u_src, push.src_at + ivec2((gl_FragCoord.xy - vec2(push.dst_at)) * push.ratio), 0);
    o_color = vec4(c.rgb * push.factor, c.a);
}
