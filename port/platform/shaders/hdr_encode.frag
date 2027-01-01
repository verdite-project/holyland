#version 450
// An HDR window's picture (port/platform/present_vk_hdr.cpp): the renderer's, light above white kept, with the overlay
// over it; as HDR10, or as an ordinary window shows it, cut at white. The maths is port/platform/hdr.c's.
layout(constant_id = 0) const bool hdr10 = false;
layout(set = 0, binding = 0) uniform sampler2D u_picture; // over PORT_HDR_RANGE
layout(set = 0, binding = 1) uniform sampler2D u_overlay; // premultiplied
layout(push_constant) uniform Push {
    vec4 place;       // the picture's: left, top, width, height
    float range;      // PORT_HDR_RANGE
    float white_nits; // normal white's
    float peak_nits;  // the screen's most
    float gamma;      // port_gamma's
    uint shown;       // SHOWN_*
} pc;
layout(location = 0) out vec4 o_color;

const uint SHOWN_PICTURE = 1u, SHOWN_OVERLAY = 2u;

// BT.709's primaries in BT.2020's (ITU-R BT.2087), by column
const mat3 WIDE = mat3(0.6274, 0.0691, 0.0164, 0.3293, 0.9195, 0.0880, 0.0433, 0.0114, 0.8956);

float roll_off(float nits) {
    if (pc.peak_nits <= pc.white_nits) {
        return min(nits, pc.peak_nits);
    }
    if (nits <= pc.white_nits) {
        return nits;
    }
    float room = pc.peak_nits - pc.white_nits, over = nits - pc.white_nits;
    return pc.white_nits + room * over / (over + room);
}

vec3 pq(vec3 nits) {
    const float m1 = 2610.0 / 16384.0, m2 = 2523.0 / 4096.0 * 128.0;
    const float c1 = 3424.0 / 4096.0, c2 = 2413.0 / 4096.0 * 32.0, c3 = 2392.0 / 4096.0 * 32.0;
    vec3 p = pow(clamp(nits / 10000.0, 0.0, 1.0), vec3(m1));
    return pow((c1 + c2 * p) / (1.0 + c3 * p), vec3(m2));
}

// Less than a step of the target's bits either way, a different one at each pixel (interleaved gradient noise): dark slopes, whose
// steps PQ makes few, without bands
float dither(float steps) {
    return (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / steps;
}

void main() {
    vec3 c = vec3(0.0);
    vec2 at = (gl_FragCoord.xy - pc.place.xy) / pc.place.zw;
    if ((pc.shown & SHOWN_PICTURE) != 0u && all(greaterThanEqual(at, vec2(0.0))) && all(lessThan(at, vec2(1.0)))) {
        c = textureLod(u_picture, at, 0.0).rgb * pc.range;
    }
    if ((pc.shown & SHOWN_OVERLAY) != 0u) {
        vec4 over = texelFetch(u_overlay, ivec2(gl_FragCoord.xy), 0);
        // (with no picture under it the overlay holds the window's, whose alpha is whatever the picture's was)
        c = (pc.shown & SHOWN_PICTURE) != 0u ? over.rgb + (1.0 - over.a) * c : over.rgb;
    }
    if (!hdr10) {
        c = min(c, vec3(1.0));
        // (an ordinary window's values are shown with a monitor's 2.2: another gamma is what is left of it over that)
        if (abs(pc.gamma - 2.2) > 0.01) {
            vec3 curved = pow(max(c, vec3(0.0)), vec3(pc.gamma / 2.2));
            c = curved + dither(255.0) * step(vec3(0.5 / 255.0), curved) * step(curved, vec3(254.5 / 255.0));
        }
        o_color = vec4(c, 1.0);
        return;
    }
    vec3 nits = pow(max(c, vec3(0.0)), vec3(pc.gamma)) * pc.white_nits;
    // (by the brightest channel, the others with it: the colour kept)
    float most = max(nits.r, max(nits.g, nits.b));
    nits *= most > pc.white_nits ? roll_off(most) / most : 1.0;
    o_color = vec4(pq(WIDE * nits) + dither(1023.0), 1.0);
}
