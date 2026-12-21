// The hash the mesh cache knows a block's bytes by (rd_mesh_from_block, RD_GEN_HASH: render.cpp).
//
// Every native draw's every block is hashed each game frame, to see whether the game changed its bytes since the mesh
// was made: 5.9 MB a frame at map 00's Head Eaters. A hash of one chain of multiplies runs at the multiply's latency,
// about 1.6 bytes a cycle there (a millisecond of the game's thread a frame). This one keeps four chains side by side,
// each over every fourth 8 bytes, and folds them at the end.
#pragma once
#include <stddef.h>
#include <stdint.h>

// The 64-bit hash of the size bytes at bytes (a pointer and a size: kf4_render is C++17, without std::span). The same
// bytes give the same hash; any change, or another length, a different one but for a chance of 2^-64 or so
uint64_t rd_block_hash(const uint8_t *bytes, size_t size);
