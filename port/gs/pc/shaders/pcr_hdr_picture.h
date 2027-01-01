// The final passes' reading of an HDR picture (port/include/port/hdr.h; pcr_antialias.cpp, pcr.cpp's PresentScaler): its
// colours over HDR_RANGE, light above white kept. A constant of the pipeline (pcr_hdr_constant.h): false, every one of
// these is the value itself.
layout(constant_id = 0) const bool hdr_picture = false;
const float HDR_RANGE = 4.0; // (PORT_HDR_RANGE)

// As times white, and back as the picture holds it
vec3 hdr_times_white(vec3 held) {
    return hdr_picture ? held * HDR_RANGE : held;
}

vec3 hdr_held(vec3 times_white) {
    return hdr_picture ? times_white / HDR_RANGE : times_white;
}

// As an ordinary screen shows it, cut at white: what edges are found on, so that a flame four times white is the edge
// it is with HDR off
vec4 hdr_cut(vec4 held) {
    return hdr_picture ? vec4(min(held.rgb * HDR_RANGE, vec3(1.0)), held.a) : held;
}
