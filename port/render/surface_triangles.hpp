// Where the triangles of the scenery's surfaces are in the world, so that a surface laid exactly over another can be
// told: the scene renderer draws the solid scenery before what blends over it, but not a solid piece the game drew
// later to cover a blended one in the same plane (scn_order.h).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <span>
#include <unordered_map>
#include <vector>

struct RdMeshData;
struct RdPart;

// A number for each triangle of a part placed in the world: the same for two triangles whose three corners are at the
// same places, in any order (and else different, but for a chance of 64 bits). One thread's.
class SurfaceTriangles {
public:
    // The part's (RD_VF_PACKED16), placed by model (RdDraw::model). Kept for the next time: little of the scenery
    // moves.
    // Good until the next call.
    std::span<const uint64_t> of(const RdMeshData &mesh, const RdPart &part, const float model[4][4]);

private:
    static constexpr size_t KEPT_MOST = 4096; // (parts: several maps' worth; then all are let go of)
    struct Place {
        uint32_t mesh, batch;
        std::array<uint32_t, 16> model; // (its bits)
        bool operator==(const Place &) const = default;
    };
    struct PlaceHash {
        size_t operator()(const Place &p) const;
    };
    std::unordered_map<Place, std::vector<uint64_t>, PlaceHash> kept_;
};
