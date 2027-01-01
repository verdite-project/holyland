// An HDR picture read back (port/hdr.h: 16 bits a channel, a colour over PORT_HDR_RANGE) as the 8-bit one a read-back
// gives: cut at white, alpha 255.
//
// Developers': KF4_HDR_LIGHT=1 says how much of each picture read back is above white (a line a picture on stderr:
// "[hdr] light: ..."), and =2 also shows where, in false colour: what is not above white grey and dim; above it blue up
// to 1.25 times white, green to 1.5, yellow to 2, red to 3, then white.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pcr {

// The read-back's 8 bits of one 16-bit channel over PORT_HDR_RANGE, rounded, cut at 255
uint32_t hdr_channel_cut(uint16_t held);

// count pixels (RGBA, 16 bits each) into out (RGBA8, R in the low byte)
void hdr_pixels_cut(const uint16_t *pixels, size_t count, uint32_t *out);

} // namespace pcr
