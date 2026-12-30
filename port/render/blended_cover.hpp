// Where on the screen the scenery's blended surfaces are, and how near: the scene renderer draws the solid scenery
// before what blends over it (scn_order.h), which shows the same only where the solid surface is nearer than every
// blended one it is moved before. Behind one it would be seen through it, where the PS2 hid it; at the same Z the last
// sent is the one seen.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

struct RdMeshData;
struct RdPart;

// A part's triangles (RD_VF_PACKED16) in its own space
struct SurfaceShape {
    std::vector<std::array<float, 3>> corners;
    std::vector<uint32_t> triangles; // three corners each
    std::array<float, 3> low{}, high{}; // the box round the corners
};

// ... and where it is: the part's space to the GS's screen (Vu1Record::vertex, a column every four)
struct PlacedSurface {
    std::shared_ptr<const SurfaceShape> shape; // (nullptr: not known, taken to be everywhere)
    std::array<float, 16> to_screen{};
};

// The shapes of the parts asked for, kept. One thread's.
class SurfaceShapes {
public:
    std::shared_ptr<const SurfaceShape> of(const RdMeshData &mesh, const RdPart &part);

private:
    static constexpr size_t KEPT_MOST = 4096; // (parts: several maps' worth; then all are let go of)
    std::unordered_map<uint64_t, std::shared_ptr<const SurfaceShape>> kept_;
};

// The nearest Z of the blended surfaces added, at a sample every STEP pixels of a 640x448 screen and a border round it
// (the pictures between two frames look a little to its sides).
class BlendedCover {
public:
    BlendedCover();
    void add(PlacedSurface blended);
    // A solid surface sent now is, at some sample, behind a blended one added or at its Z
    bool hides(const PlacedSurface &solid);
    bool empty() const {
        return waiting_.empty() && !drawn_ && !everywhere_;
    }
    void clear();

private:
    static constexpr int STEP = 4, BORDER = 64;
    static constexpr int WIDTH = (640 + 2 * BORDER) / STEP, HEIGHT = (448 + 2 * BORDER) / STEP;
    static constexpr int TILE = 8; // samples
    static constexpr int TILES_ACROSS = WIDTH / TILE, TILES_DOWN = HEIGHT / TILE;
    static_assert(WIDTH % TILE == 0 && HEIGHT % TILE == 0);

    struct Corner {
        float x, y, z; // in samples, the GS's Z
    };
    template <class Span> static bool each_span(const PlacedSurface &surface, Span &&span);
    template <class Span> static bool triangle_spans(const Corner &a, const Corner &b, const Corner &c, Span &&span);
    // The box round a surface, placed (Vu1Record::vertex's x, y, z by w, and w)
    using PlacedBox = std::array<std::array<float, 4>, 8>;
    static PlacedBox placed_box(const PlacedSurface &surface);
    static bool outside(const PlacedBox &box);
    // ... and what it takes of the screen (in the GS's coordinates) and of the GS's Z: all of both where it comes
    // nearer the eye than a triangle is cut
    struct Extent {
        float left, right, top, bottom, farthest, nearest;
    };
    static Extent extent_of(const PlacedBox &box);
    static bool may_hide(const Extent &blended, const Extent &solid);
    bool may_hide(const Extent &solid) const;
    void draw(const PlacedSurface &blended);
    void draw_those_over(const Extent &solid);

    // Blended surfaces added and not drawn into nearest_ yet: most are over no solid surface sent after them
    struct Waiting {
        PlacedSurface surface;
        Extent extent;
    };
    std::vector<Waiting> waiting_;
    std::vector<float> nearest_;      // (WIDTH x HEIGHT; NOTHING: none there)
    std::vector<float> tile_nearest_; // the most of each tile's
    bool drawn_ = false; // (some of nearest_ is not NOTHING)
    bool everywhere_ = false; // one of no known place was added
};
