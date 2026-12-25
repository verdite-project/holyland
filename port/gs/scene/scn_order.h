// The scenery's solid surfaces drawn before what blends over them. The game draws the map a piece at a time, each
// ground and then the moss or dirt that fades over it, as the PS2 liked it: the pipeline changes at every piece, and
// with exact Z each piece's decals are settled on their own (Drawer::settle_run). Drawn solid first, a room's ground is
// one run of calls and its decals another.
//
// A solid surface may be moved before a blended one only where it is nearer (blended_cover.hpp). Behind it, the PS2 hid
// it: the blended one, sent first, wrote its Z; drawn before, it would be seen through it. At the same Z the last sent
// is the one seen. A solid surface that is either to a blended one sent before it keeps its place, and nothing moves
// across it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

#include "../../render/blended_cover.hpp"

namespace scn {

enum class SurfaceSort : uint8_t {
    none,    // (not scenery, or not drawn as either: nothing moves across it)
    solid,   // unblended, tested GEQUAL, writes Z
    blended, // blended, tested GEQUAL, writes Z
};

// The blended surfaces sent since the last draw nothing moves across
class BlendedSurfaces {
public:
    // A surface sent, and where it is: its sort as the scene may order it
    SurfaceSort sent(SurfaceSort sort, const PlacedSurface &surface) {
        if (sort == SurfaceSort::solid && cover_.hides(surface)) {
            sort = SurfaceSort::none;
        }
        if (sort == SurfaceSort::blended) {
            cover_.add(surface);
        } else if (sort == SurfaceSort::none) {
            cover_.clear();
        }
        return sort;
    }
    void clear() {
        cover_.clear();
    }

private:
    BlendedCover cover_;
};

// Each run of draws with a sort (D::surface) reordered: its solid ones, then its blended ones, each in their order
template <class D> void solid_surfaces_first(std::span<D> draws) {
    const auto sorted = [](const D &d) { return d.surface != SurfaceSort::none; };
    for (auto at = draws.begin(); at != draws.end();) {
        const auto first = std::find_if(at, draws.end(), sorted);
        at = std::find_if_not(first, draws.end(), sorted);
        std::stable_partition(first, at, [](const D &d) { return d.surface == SurfaceSort::solid; });
    }
}

} // namespace scn
