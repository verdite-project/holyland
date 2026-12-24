// The scenery's solid surfaces drawn before what blends over them. The game draws the map a piece at a time, each
// ground and then the moss or dirt that fades over it, as the PS2 liked it: the pipeline changes at every piece, and
// with exact Z each piece's decals are settled on their own (Drawer::settle_run). Drawn solid first, a room's ground is
// one run of calls and its decals another.
//
// A surface drawn earlier than it was sent changes no pixel where the Z test decides: both sorts are tested GEQUAL and
// write Z. Where a blended surface was sent before the solid one behind it, it now blends over that rather than over
// what was there before it. Where the two are in one plane the last sent is the one seen, so a solid surface that has a
// triangle of a blended one sent before it (surface_triangles.hpp) keeps its place, and nothing moves across it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <unordered_set>

namespace scn {

enum class SurfaceSort : uint8_t {
    none,    // (not scenery, or not drawn as either: nothing moves across it)
    solid,   // unblended, tested GEQUAL, writes Z
    blended, // blended, tested GEQUAL, writes Z
};

// The triangles of the blended surfaces sent since the last draw nothing moves across
class BlendedTriangles {
public:
    // A surface sent, its triangles' numbers: its sort as the scene may order it
    SurfaceSort sent(SurfaceSort sort, std::span<const uint64_t> triangles) {
        if (sort == SurfaceSort::blended) {
            seen_.insert(triangles.begin(), triangles.end());
        } else if (sort == SurfaceSort::solid && !seen_.empty() &&
                   std::any_of(triangles.begin(), triangles.end(), [&](uint64_t t) { return seen_.contains(t); })) {
            sort = SurfaceSort::none;
        }
        if (sort == SurfaceSort::none) {
            seen_.clear();
        }
        return sort;
    }
    void clear() {
        seen_.clear();
    }

private:
    std::unordered_set<uint64_t> seen_;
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
