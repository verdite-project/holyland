// Where the scenery's triangles are in the world (surface_triangles.hpp)
#include "surface_triangles.hpp"

#include <math.h>
#include <string.h>

#include "render_internal.hpp"

namespace {

constexpr float STEPS_PER_UNIT = 8.0f; // (places closer than this are one: two parts' matrices round apart)

uint64_t mixed(uint64_t h) {
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    return h ^ (h >> 31);
}

// A vertex's place in the world, as a number
uint64_t corner_number(const int32_t *position, const float model[4][4]) {
    uint64_t h = 0;
    for (int axis = 0; axis < 3; axis++) {
        const float at = model[0][axis] * float(position[0]) + model[1][axis] * float(position[1]) +
                         model[2][axis] * float(position[2]) + model[3][axis];
        const float step = at * STEPS_PER_UNIT;
        // (a place no scenery has: not converted)
        const int64_t whole = fabsf(step) < 1e15f ? int64_t(llroundf(step)) : 0;
        h = mixed(h + uint64_t(whole) + 0x9E3779B97F4A7C15ull);
    }
    return h;
}

} // namespace

size_t SurfaceTriangles::PlaceHash::operator()(const Place &p) const {
    uint64_t h = uint64_t(p.mesh) << 32 | p.batch;
    for (uint32_t word : p.model) {
        h = mixed(h + word);
    }
    return size_t(h);
}

std::span<const uint64_t> SurfaceTriangles::of(const RdMeshData &mesh, const RdPart &part, const float model[4][4]) {
    Place place{mesh.id, part.first_batch, {}};
    static_assert(sizeof(place.model) == sizeof(float[4][4]));
    memcpy(place.model.data(), model, sizeof(place.model));
    if (const auto found = kept_.find(place); found != kept_.end()) {
        return found->second;
    }
    if (kept_.size() >= KEPT_MOST) {
        kept_.clear();
    }
    std::vector<uint64_t> &numbers = kept_[place];
    if (mesh.format != RD_VF_PACKED16) {
        return numbers;
    }
    numbers.reserve(part.triangle_count);
    const size_t words = rd_vertex_words(mesh.format);
    std::vector<uint64_t> corners;
    for (uint32_t i = 0; i < part.batch_count; i++) {
        const RdBatch &b = mesh.batches[part.first_batch + i];
        corners.clear();
        for (uint32_t v = 0; v < b.count; v++) {
            corners.push_back(corner_number(&mesh.vertices[(b.first + v) * words], model));
        }
        for (size_t t = 0; t + 2 < b.triangles.size(); t += 3) {
            const uint64_t a = corners[b.triangles[t]], c = corners[b.triangles[t + 1]], e = corners[b.triangles[t + 2]];
            if (a != c && c != e && a != e) { // (else nothing to see)
                numbers.push_back(mixed(a + c + e));
            }
        }
    }
    return numbers;
}
