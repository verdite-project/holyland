// Where a model's vertices can be in a picture, so that one wholly out of it is not drawn. The game sends the models
// beside and behind the player too (game/draw_distance.c), since a picture between two frames may have turned to them:
// whether one is in view is each picture's own question, asked of its camera.
//
// A draw's vertices are inside a sphere in the frame's view, grown by how far the part's own move between the frames
// can take them. A picture moves the sphere's middle by its camera and looks whether all of it is past one side of its
// window. Never says a model is out that is not; may keep one that is.
#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <span>

struct Vu1Record;
struct Vu1Record280;
struct PartMove;

// A box round vertices, in the space they are given in
struct SpaceBox {
    std::array<float, 3> low = {UNSEEN, UNSEEN, UNSEEN}, high = {-UNSEEN, -UNSEEN, -UNSEEN};

    void take(const std::array<float, 3> &place);
    void take(const SpaceBox &box);
    bool empty() const { return !(low[0] <= high[0]); }

private:
    static constexpr float UNSEEN = std::numeric_limits<float>::infinity();
};

// A mesh's vertices: the boxes of those that go by the part's matrix and (program 0x280) by its parent's
struct MeshBounds {
    std::array<SpaceBox, 2> of_matrix;
    bool known = true; // (false: a vertex whose w is not 1: the box says nothing)

    void take(const MeshBounds &mesh);
};
// vertices: RdMeshData's, of a mesh of RD_VF_PACKED16 or RD_VF_FLOAT_SKIN
MeshBounds packed_mesh_bounds(std::span<const int32_t> vertices);
MeshBounds skinned_mesh_bounds(std::span<const int32_t> vertices);

// The part of the GS's screen a picture shows of a buffer, in pixels of the buffer
struct ScreenWindow {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
};

class ViewBounds {
public:
    ViewBounds() = default; // (not known: never outside)
    // The meshes of a draw with its record (its matrices and XYOFFSET) and how a picture between moves it
    ViewBounds(const MeshBounds &meshes, const Vu1Record &record, const PartMove &move);
    ViewBounds(const MeshBounds &meshes, const Vu1Record280 &record, const PartMove &move);

    // Nothing of the draw is in the window. camera_move: how the picture's camera moves the frame's view
    // (GsnInterpPicture::move: three rows, a rotation less the identity and a translation); nullptr: the frame itself
    bool outside(const ScreenWindow &window, const float *camera_move) const;

private:
    void place(const MeshBounds &meshes, std::span<const float *const> matrices, const float *screen,
               std::array<float, 2> offset_px, std::span<const float> reach);

    std::array<float, 3> centre_{};
    float radius_ = -1.0f; // (below 0: not known)
    // a place v of the view is at the pixel scale_ * v.xy / v.z + middle_
    std::array<float, 2> scale_{}, middle_{};
    bool by_camera_ = false; // (the pictures' camera moves it: not the arm, which is the eye's)
};
