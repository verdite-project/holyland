// See view_bounds.hpp
#include "view_bounds.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

#include "part_moves.hpp"
#include "vu1_record.hpp"

namespace {

constexpr float WINDOW_MARGIN_PX = 4.0f; // (the anti-aliasing's jitter, the shaders' rounding to 1/16)
constexpr float RADIUS_MARGIN = 1.001f;  // (this file's floats against VU1's)

struct Sphere {
    std::array<float, 3> centre;
    float radius;
};

float length(float x, float y, float z) {
    return std::sqrt(x * x + y * y + z * z);
}

// m's column (four floats a column)
float column_length(const float *m, int column) {
    return length(m[column * 4], m[column * 4 + 1], m[column * 4 + 2]);
}

// The box's half size along an axis and its middle
float half(const SpaceBox &box, int axis) {
    return 0.5f * (box.high[axis] - box.low[axis]);
}
float middle(const SpaceBox &box, int axis) {
    return 0.5f * (box.high[axis] + box.low[axis]);
}

// The most a matrix's first three columns make of a place in the box
float longest(const float *m, const SpaceBox &box) {
    float sum = 0.0f;
    for (int axis = 0; axis < 3; axis++) {
        sum += column_length(m, axis) * std::max(std::fabs(box.low[axis]), std::fabs(box.high[axis]));
    }
    return sum;
}

// The farthest a part's move between the frames takes a place in the box from where the frame has it, at any time of it
// (nd_between.h's between_move: a turn of an angle, a change of scale and a translation, each as far as the time)
float reach_of(const Vu1Between &between, const SpaceBox &box) {
    if (box.empty()) {
        return 0.0f;
    }
    const float grown = longest(between.ds, box);
    return std::fabs(between.axis[3]) * (longest(between.s, box) + grown) + grown +
           length(between.dt[0], between.dt[1], between.dt[2]);
}

// Round both
Sphere around(const Sphere &a, const Sphere &b) {
    const float apart = length(b.centre[0] - a.centre[0], b.centre[1] - a.centre[1], b.centre[2] - a.centre[2]);
    return {{0.5f * (a.centre[0] + b.centre[0]), 0.5f * (a.centre[1] + b.centre[1]), 0.5f * (a.centre[2] + b.centre[2])},
            0.5f * apart + std::max(a.radius, b.radius)};
}

} // namespace

void SpaceBox::take(const std::array<float, 3> &place) {
    for (int axis = 0; axis < 3; axis++) {
        low[axis] = std::min(low[axis], place[axis]);
        high[axis] = std::max(high[axis], place[axis]);
    }
}

void SpaceBox::take(const SpaceBox &box) {
    for (int axis = 0; axis < 3; axis++) {
        low[axis] = std::min(low[axis], box.low[axis]);
        high[axis] = std::max(high[axis], box.high[axis]);
    }
}

void MeshBounds::take(const MeshBounds &mesh) {
    known = known && mesh.known;
    for (size_t i = 0; i < of_matrix.size(); i++) {
        of_matrix[i].take(mesh.of_matrix[i]);
    }
}

MeshBounds packed_mesh_bounds(std::span<const int32_t> vertices) {
    constexpr size_t WORDS = 16;
    MeshBounds bounds;
    for (size_t at = 0; at + WORDS <= vertices.size(); at += WORDS) {
        const std::array<float, 3> place = {float(vertices[at]), float(vertices[at + 1]), float(vertices[at + 2])};
        bounds.of_matrix[0].take(place);
        bounds.known = bounds.known && vertices[at + 3] == 1;
    }
    return bounds;
}

MeshBounds skinned_mesh_bounds(std::span<const int32_t> vertices) {
    constexpr size_t WORDS = 32; // (a vertex two slots)
    MeshBounds bounds;
    for (size_t at = 0; at + WORDS <= vertices.size(); at += WORDS) {
        const auto word = [&](size_t i) { return std::bit_cast<float>(vertices[at + i]); };
        const bool by_parent = (uint32_t(vertices[at + 11]) & 0xFFFF) != 0; // (vu1_280_maths.h's vertex_set)
        const std::array<float, 3> place = {word(0), word(1), word(2)};
        bounds.of_matrix[by_parent ? 1 : 0].take(place);
        bounds.known = bounds.known && word(3) == 1.0f && std::isfinite(place[0]) && std::isfinite(place[1]) &&
                       std::isfinite(place[2]);
    }
    return bounds;
}

ViewBounds::ViewBounds(const MeshBounds &meshes, const Vu1Record &record, const PartMove &move)
    : by_camera_((move.flags & VU1_MOVE_CAMERA) != 0) {
    float reach = (move.flags & VU1_MOVE_OBJ) ? length(move.obj[0], move.obj[1], move.obj[2]) : 0.0f;
    if (move.flags & VU1_MOVE_MODEL) {
        reach += reach_of(move.model, meshes.of_matrix[0]);
    }
    const float *const matrix = record.vertex;
    place(meshes, {&matrix, 1}, record.screen, {float(record.info[1]) / 16.0f, float(record.info[2]) / 16.0f}, {&reach, 1});
}

ViewBounds::ViewBounds(const MeshBounds &meshes, const Vu1Record280 &record, const PartMove &move)
    : by_camera_((move.flags & VU1_MOVE_CAMERA) != 0) {
    // (its two contexts' XYOFFSET are the same in all the game sends; else where it is on the screen is not known here)
    if (record.offset[0] != record.offset[2] || record.offset[1] != record.offset[3]) {
        return;
    }
    std::array<float, 2> reach{};
    if (move.flags & VU1_MOVE_MODEL) {
        reach = {reach_of(move.model, meshes.of_matrix[0]), reach_of(move.parent, meshes.of_matrix[1])};
    }
    const std::array<const float *, 2> matrices = {record.vertex[0], record.vertex[1]};
    place(meshes, matrices, record.screen, {float(record.offset[0]) / 16.0f, float(record.offset[1]) / 16.0f}, reach);
}

// matrices, reach: one a box of meshes; screen: view to screen, a column every four
void ViewBounds::place(const MeshBounds &meshes, std::span<const float *const> matrices, const float *screen,
                       std::array<float, 2> offset_px, std::span<const float> reach) {
    const float across = screen[0], down = screen[5], x0 = screen[8], y0 = screen[9];
    if (!meshes.known || across == 0.0f || down == 0.0f) {
        return;
    }
    Sphere all = {{}, -1.0f};
    for (size_t i = 0; i < matrices.size(); i++) {
        const SpaceBox &box = meshes.of_matrix[i];
        if (box.empty()) {
            continue;
        }
        // (the matrix makes places of the screen times w, w the depth: its columns back in the view, as the shaders'
        // moved() has a vertex's)
        const float *const m = matrices[i];
        std::array<std::array<float, 3>, 4> column;
        for (int c = 0; c < 4; c++) {
            const float w = m[c * 4 + 3];
            column[c] = {(m[c * 4] - x0 * w) / across, (m[c * 4 + 1] - y0 * w) / down, w};
        }
        Sphere one = {column[3], 0.0f};
        for (int axis = 0; axis < 3; axis++) {
            for (int row = 0; row < 3; row++) {
                one.centre[row] += column[axis][row] * middle(box, axis);
            }
            one.radius += length(column[axis][0], column[axis][1], column[axis][2]) * half(box, axis);
        }
        one.radius = one.radius * RADIUS_MARGIN + reach[i];
        all = all.radius < 0.0f ? one : around(all, one);
    }
    if (!std::isfinite(all.radius)) {
        return;
    }
    centre_ = all.centre;
    radius_ = all.radius;
    scale_ = {across, down};
    middle_ = {x0 - offset_px[0], y0 - offset_px[1]};
}

bool ViewBounds::outside(const ScreenWindow &window, const float *camera_move) const {
    if (radius_ < 0.0f) {
        return false;
    }
    std::array<float, 3> c = centre_;
    if (camera_move && by_camera_) {
        for (int row = 0; row < 3; row++) {
            const float *const r = camera_move + row * 4;
            c[row] += r[0] * centre_[0] + r[1] * centre_[1] + r[2] * centre_[2] + r[3];
        }
    }
    if (c[2] < -radius_) {
        return true; // (behind the eye)
    }
    // (the pixels past a side of the window: scale v + (middle - side) z below 0 or above it, a plane through the eye)
    const auto past = [&](int axis, float side_px, float sign) {
        const float along = scale_[axis] * sign, deep = (middle_[axis] - side_px) * sign;
        return along * c[axis] + deep * c[2] > radius_ * std::sqrt(along * along + deep * deep);
    };
    return past(0, window.left - WINDOW_MARGIN_PX, -1.0f) || past(0, window.right + WINDOW_MARGIN_PX, 1.0f) ||
           past(1, window.top - WINDOW_MARGIN_PX, -1.0f) || past(1, window.bottom + WINDOW_MARGIN_PX, 1.0f);
}
