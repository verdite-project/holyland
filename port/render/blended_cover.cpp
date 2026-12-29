// The scenery's blended surfaces on the screen (blended_cover.hpp)
#include "blended_cover.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

#include "render_internal.hpp"

namespace {

constexpr float NOTHING = -1.0f;       // (Z is 0 or more)
constexpr float SAME_Z = 1.0f;         // the GS's Z is whole: nearer by less may be the same
constexpr float NEAREST_W = 1.0f;      // nearer the eye than this a triangle is cut
constexpr float SCREEN_LEFT = 2048.0f - 320.0f, SCREEN_TOP = 2048.0f - 224.0f; // (in the GS's coordinates)

using Point = std::array<float, 4>; // x, y, z by w, and w

Point placed(const std::array<float, 16> &m, const std::array<float, 3> &p) {
    Point out;
    for (size_t i = 0; i < 4; i++) {
        out[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
    }
    return out;
}

// The first sample at or past a place that is 0 or more (each is at the middle of its square)
int first_sample(float at) {
    return int(at + 0.5f);
}

} // namespace

std::shared_ptr<const SurfaceShape> SurfaceShapes::of(const RdMeshData &mesh, const RdPart &part) {
    if (mesh.format != RD_VF_PACKED16) {
        return nullptr;
    }
    const uint64_t key = uint64_t(mesh.id) << 32 | part.first_batch;
    if (const auto found = kept_.find(key); found != kept_.end()) {
        return found->second;
    }
    if (kept_.size() >= KEPT_MOST) {
        kept_.clear();
    }
    const auto made = std::make_shared<SurfaceShape>();
    SurfaceShape &shape = *made;
    const size_t words = rd_vertex_words(mesh.format);
    for (uint32_t i = 0; i < part.batch_count; i++) {
        const RdBatch &b = mesh.batches[part.first_batch + i];
        const uint32_t first = uint32_t(shape.corners.size());
        for (uint32_t v = 0; v < b.count; v++) {
            const int32_t *at = &mesh.vertices[(b.first + v) * words];
            shape.corners.push_back({float(at[0]), float(at[1]), float(at[2])});
        }
        for (uint8_t v : b.triangles) {
            shape.triangles.push_back(first + v);
        }
    }
    if (!shape.corners.empty()) {
        shape.low = shape.high = shape.corners[0];
    }
    for (const auto &c : shape.corners) {
        for (size_t axis = 0; axis < 3; axis++) {
            shape.low[axis] = std::min(shape.low[axis], c[axis]);
            shape.high[axis] = std::max(shape.high[axis], c[axis]);
        }
    }
    kept_[key] = made;
    return made;
}

BlendedCover::BlendedCover()
    : nearest_(size_t(WIDTH) * HEIGHT, NOTHING), tile_nearest_(size_t(TILES_ACROSS) * TILES_DOWN, NOTHING) {
}

void BlendedCover::clear() {
    waiting_.clear();
    everywhere_ = false;
    if (!drawn_) {
        return;
    }
    std::fill(nearest_.begin(), nearest_.end(), NOTHING);
    std::fill(tile_nearest_.begin(), tile_nearest_.end(), NOTHING);
    drawn_ = false;
}

// The samples in a triangle, a row at a time: span(row, first, end, z at first, z's step). true: span said to stop
template <class Span>
bool BlendedCover::triangle_spans(const Corner &a, const Corner &b, const Corner &c, Span &&span) {
    const float top = std::min({a.y, b.y, c.y}), bottom = std::max({a.y, b.y, c.y});
    const float left = std::min({a.x, b.x, c.x}), right = std::max({a.x, b.x, c.x});
    // (their places may be too large to convert)
    if (!(bottom >= 0.5f && top <= HEIGHT - 0.5f && right >= 0.5f && left <= WIDTH - 0.5f)) {
        return false;
    }
    const int first_row = first_sample(std::max(top, 0.0f));
    const int last_row = first_sample(std::min(bottom, float(HEIGHT))) - 1;
    const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (first_row > last_row || !(std::fabs(area) > 1e-6f)) {
        return false;
    }
    const float z_across = ((b.z - a.z) * (c.y - a.y) - (c.z - a.z) * (b.y - a.y)) / area;
    const float z_down = ((c.z - a.z) * (b.x - a.x) - (b.z - a.z) * (c.x - a.x)) / area;
    // A row is between the edge from the top corner to the bottom one and one of the two by the middle corner. An edge
    // is a corner of it and its x's step a row down (a level one is met by no row)
    std::array<const Corner *, 3> down = {&a, &b, &c};
    std::ranges::sort(down, {}, &Corner::y);
    struct Edge {
        float x, y, step;
        float at(float row) const {
            return x + step * (row - y);
        }
    };
    const auto edge = [](const Corner &from, const Corner &to) {
        return Edge{from.x, from.y, to.y > from.y ? (to.x - from.x) / (to.y - from.y) : 0.0f};
    };
    const Edge whole = edge(*down[0], *down[2]), upper = edge(*down[0], *down[1]), lower = edge(*down[1], *down[2]);
    const float middle = down[1]->y;
    for (int row = first_row; row <= last_row; row++) {
        const float y = float(row) + 0.5f;
        const float x0 = whole.at(y), x1 = y < middle ? upper.at(y) : lower.at(y);
        const float from = std::max(std::min(x0, x1), std::max(left, 0.0f));
        const float to = std::min(std::max(x0, x1), std::min(right, float(WIDTH)));
        if (!(from < to)) {
            continue;
        }
        const int first = first_sample(from), end = first_sample(to);
        if (first < end &&
            span(row, first, end, a.z + z_across * (float(first) + 0.5f - a.x) + z_down * (y - a.y), z_across)) {
            return true;
        }
    }
    return false;
}

// The samples of all its triangles, cut where they come nearer the eye than NEAREST_W
template <class Span> bool BlendedCover::each_span(const PlacedSurface &surface, Span &&span) {
    struct Placed {
        Point point;
        Corner corner; // (the point's; none nearer the eye than NEAREST_W)
    };
    const auto corner = [](const Point &p) {
        return Corner{(p[0] / p[3] - SCREEN_LEFT + BORDER) / STEP, (p[1] / p[3] - SCREEN_TOP + BORDER) / STEP,
                      p[2] / p[3]};
    };
    thread_local std::vector<Placed> points;
    points.clear();
    for (const auto &c : surface.shape->corners) {
        const Point p = placed(surface.to_screen, c);
        points.push_back({p, p[3] >= NEAREST_W ? corner(p) : Corner{}});
    }
    const std::vector<uint32_t> &triangles = surface.shape->triangles;
    for (size_t t = 0; t + 2 < triangles.size(); t += 3) {
        const Placed *const in[3] = {&points[triangles[t]], &points[triangles[t + 1]], &points[triangles[t + 2]]};
        std::array<Corner, 4> cut;
        size_t count = 0;
        for (size_t i = 0; i < 3; i++) {
            const Point &p = in[i]->point, &q = in[(i + 1) % 3]->point;
            const bool p_in = p[3] >= NEAREST_W, q_in = q[3] >= NEAREST_W;
            if (p_in) {
                cut[count++] = in[i]->corner;
            }
            if (p_in != q_in) {
                const float s = (NEAREST_W - p[3]) / (q[3] - p[3]);
                Point between;
                for (size_t k = 0; k < 4; k++) {
                    between[k] = p[k] + (q[k] - p[k]) * s;
                }
                between[3] = NEAREST_W;
                cut[count++] = corner(between);
            }
        }
        for (size_t i = 2; i < count; i++) {
            if (triangle_spans(cut[0], cut[i - 1], cut[i], span)) {
                return true;
            }
        }
    }
    return false;
}

BlendedCover::PlacedBox BlendedCover::placed_box(const PlacedSurface &surface) {
    const SurfaceShape &shape = *surface.shape;
    PlacedBox box;
    for (unsigned i = 0; i < 8; i++) {
        box[i] = placed(surface.to_screen, {i & 1 ? shape.high[0] : shape.low[0], i & 2 ? shape.high[1] : shape.low[1],
                                            i & 4 ? shape.high[2] : shape.low[2]});
    }
    return box;
}

// No sample is in it: all of it is nearer the eye than NEAREST_W, or past one side of the samples (each side is a plane
// through the eye, so what holds at the box's corners holds in all of it; the samples start half a STEP inside)
bool BlendedCover::outside(const PlacedBox &box) {
    constexpr float left = SCREEN_LEFT - BORDER, right = left + WIDTH * STEP;
    constexpr float top = SCREEN_TOP - BORDER, bottom = top + HEIGHT * STEP;
    const auto all = [&box](auto &&past) { return std::all_of(box.begin(), box.end(), past); };
    return all([](const Point &p) { return p[3] < NEAREST_W; }) || all([](const Point &p) { return p[0] < left * p[3]; }) ||
           all([](const Point &p) { return p[0] > right * p[3]; }) || all([](const Point &p) { return p[1] < top * p[3]; }) ||
           all([](const Point &p) { return p[1] > bottom * p[3]; });
}

BlendedCover::Extent BlendedCover::extent_of(const PlacedBox &box) {
    Extent e{INFINITY, -INFINITY, INFINITY, -INFINITY, INFINITY, -INFINITY};
    for (const Point &p : box) {
        if (p[3] < NEAREST_W) {
            return {-INFINITY, INFINITY, -INFINITY, INFINITY, -INFINITY, INFINITY};
        }
        const float x = p[0] / p[3], y = p[1] / p[3], z = p[2] / p[3];
        e.left = std::min(e.left, x);
        e.right = std::max(e.right, x);
        e.top = std::min(e.top, y);
        e.bottom = std::max(e.bottom, y);
        e.farthest = std::min(e.farthest, z);
        e.nearest = std::max(e.nearest, z);
    }
    return e;
}

// A blended surface may hide a solid one, by what they take of the screen and of Z (a sample's Z may be rounded past
// its surface's own)
bool BlendedCover::may_hide(const Extent &blended, const Extent &solid) {
    return blended.left <= solid.right && solid.left <= blended.right && blended.top <= solid.bottom &&
           solid.top <= blended.bottom && solid.farthest < blended.nearest + SAME_Z + 1.0f + std::fabs(blended.nearest) * 1e-5f;
}

void BlendedCover::add(PlacedSurface blended) {
    if (blended.shape == nullptr) {
        everywhere_ = true;
        return;
    }
    const PlacedBox box = placed_box(blended);
    if (!outside(box)) {
        waiting_.push_back({std::move(blended), extent_of(box)});
    }
}

// The nearest Z at its samples
void BlendedCover::draw(const PlacedSurface &blended) {
    drawn_ = true;
    each_span(blended, [this](int row, int first, int end, float z, float step) {
        float *const at = &nearest_[size_t(row) * WIDTH];
        for (int x = first; x < end; x++) {
            at[x] = std::max(at[x], z + step * float(x - first));
        }
        const float most = std::max(z, z + step * float(end - 1 - first));
        float *const tiles = &tile_nearest_[size_t(row / TILE) * TILES_ACROSS];
        for (int t = first / TILE; t <= (end - 1) / TILE; t++) {
            tiles[t] = std::max(tiles[t], most);
        }
        return false;
    });
}

// The surfaces waiting that may hide a solid one drawn; the others wait on
void BlendedCover::draw_those_over(const Extent &solid) {
    std::erase_if(waiting_, [&](const Waiting &w) {
        if (!may_hide(w.extent, solid)) {
            return false;
        }
        draw(w.surface);
        return true;
    });
}

// Not at all by the box round it: most of the solid surfaces
bool BlendedCover::may_hide(const Extent &solid) const {
    const auto tile = [](float at, float start, int tiles) {
        return int(std::clamp((at - start + BORDER) / (STEP * TILE), -1.0f, float(tiles)) + 1.0f) - 1;
    };
    const int x0 = std::max(tile(solid.left, SCREEN_LEFT, TILES_ACROSS), 0);
    const int x1 = std::min(tile(solid.right, SCREEN_LEFT, TILES_ACROSS), TILES_ACROSS - 1);
    const int y0 = std::max(tile(solid.top, SCREEN_TOP, TILES_DOWN), 0);
    const int y1 = std::min(tile(solid.bottom, SCREEN_TOP, TILES_DOWN), TILES_DOWN - 1);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float z = tile_nearest_[size_t(y) * TILES_ACROSS + size_t(x)];
            if (z != NOTHING && solid.farthest < z + SAME_Z) {
                return true;
            }
        }
    }
    return false;
}

bool BlendedCover::hides(const PlacedSurface &solid) {
    if (empty()) {
        return false;
    }
    if (everywhere_ || solid.shape == nullptr) {
        return true;
    }
    const PlacedBox box = placed_box(solid);
    if (outside(box)) {
        return false;
    }
    const Extent extent = extent_of(box);
    draw_those_over(extent);
    return may_hide(extent) && each_span(solid, [this](int row, int first, int end, float z, float step) {
               const float *const at = &nearest_[size_t(row) * WIDTH];
               for (int x = first; x < end; x++) {
                   if (at[x] != NOTHING && z + step * float(x - first) < at[x] + SAME_Z) {
                       return true;
                   }
               }
               return false;
           });
}
