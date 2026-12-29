// Which models are out of a picture (port/render/view_bounds.hpp): random models, cameras, moves between frames and
// turns of the picture's camera, each vertex placed on the screen as the shaders place it (vu1_280_maths.h's
// picture_move and nd_between.h's between_move, in doubles). A model called outside must have no vertex in the window
// and no triangle that could cross it (every vertex past one same side); and most of those plainly out must be found.
#include "view_bounds.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include "part_moves.hpp"
#include "vu1_record.hpp"

extern "C" {
#include "port/host.h"
}

namespace {

int failures = 0;

void check(bool held, const char *what) {
    if (!held) {
        std::printf("FAIL: %s\n", what);
        failures++;
    }
}

using Place = std::array<double, 3>;
using Matrix = std::array<float, 16>; // (a column every four)

constexpr float ACROSS = 512.0f, DOWN = 300.0f, MIDDLE_X = 2048.0f, MIDDLE_Y = 2040.0f;
constexpr float OFFSET_X = 1728.0f, OFFSET_Y = 1816.0f; // (a window of 640 x 448 round the middle)
constexpr ScreenWindow WINDOW = {0.0f, 0.0f, 640.0f, 448.0f};

class Random {
public:
    explicit Random(uint32_t seed) : engine_(seed) {}
    float in(float low, float high) { return std::uniform_real_distribution<float>(low, high)(engine_); }

private:
    std::mt19937 engine_;
};

Matrix multiply(const Matrix &a, const Matrix &b) {
    Matrix out{};
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            for (int k = 0; k < 4; k++) {
                out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
            }
        }
    }
    return out;
}

Matrix turned(float yaw_rad, float pitch_rad, float scale, std::array<float, 3> at) {
    const float cy = std::cos(yaw_rad), sy = std::sin(yaw_rad), cp = std::cos(pitch_rad), sp = std::sin(pitch_rad);
    return {cy * scale,      0.0f,       -sy * scale,     0.0f, sy * sp * scale, cp * scale, cy * sp * scale, 0.0f,
            sy * cp * scale, -sp * scale, cy * cp * scale, 0.0f, at[0],           at[1],      at[2],           1.0f};
}

Matrix screen_matrix() {
    Matrix m{};
    m[0] = ACROSS;
    m[5] = DOWN;
    m[8] = MIDDLE_X;
    m[9] = MIDDLE_Y;
    m[10] = 100.0f;
    m[11] = 1.0f;
    m[14] = 5000.0f;
    return m;
}

Place placed_by(const Matrix &m, const Place &p) {
    Place out;
    for (int r = 0; r < 3; r++) {
        out[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
    }
    return out;
}

// How many of the window's sides (bits: left, right, top, bottom, behind) a place of the view is past
uint32_t sides_past(const Place &v) {
    const auto past = [&](double scale, double middle, double side) { return scale * v[0] + (middle - side) * v[2]; };
    const auto past_y = [&](double scale, double middle, double side) { return scale * v[1] + (middle - side) * v[2]; };
    return (past(ACROSS, MIDDLE_X - OFFSET_X, 0.0) < 0.0 ? 1u : 0u) | (past(ACROSS, MIDDLE_X - OFFSET_X, 640.0) > 0.0 ? 2u : 0u) |
           (past_y(DOWN, MIDDLE_Y - OFFSET_Y, 0.0) < 0.0 ? 4u : 0u) | (past_y(DOWN, MIDDLE_Y - OFFSET_Y, 448.0) > 0.0 ? 8u : 0u) |
           (v[2] < 0.0 ? 16u : 0u);
}

// A model's vertices in both forms its mesh can have
struct Model {
    std::vector<Place> places;
    std::vector<bool> by_parent;
    std::vector<int32_t> skinned, packed;
};

Model random_model(Random &random) {
    Model model;
    const float size = random.in(5.0f, 400.0f);
    const std::array<float, 3> off = {random.in(-300, 300), random.in(-300, 300), random.in(-300, 300)};
    for (int i = 0; i < 24; i++) {
        std::array<int32_t, 32> skin{};
        std::array<int32_t, 16> pack{};
        Place place;
        for (int axis = 0; axis < 3; axis++) {
            const float at = std::round(off[axis] + random.in(-size, size));
            place[axis] = at;
            skin[axis] = std::bit_cast<int32_t>(at);
            pack[axis] = int32_t(at);
        }
        skin[3] = std::bit_cast<int32_t>(1.0f);
        pack[3] = 1;
        const bool by_parent = random.in(0, 1) < 0.4f;
        skin[11] = by_parent ? 1 : 0;
        model.places.push_back(place);
        model.by_parent.push_back(by_parent);
        model.skinned.insert(model.skinned.end(), skin.begin(), skin.end());
        model.packed.insert(model.packed.end(), pack.begin(), pack.end());
    }
    return model;
}

// A part's matrix this frame and the frame before
struct Part {
    Matrix now, before;
};

Part random_part(Random &random) {
    const float yaw = random.in(-3, 3), pitch = random.in(-1.5f, 1.5f), scale = random.in(0.3f, 2.0f);
    const std::array<float, 3> at = {random.in(-6000, 6000), random.in(-3000, 3000), random.in(-6000, 6000)};
    const std::array<float, 3> was = {at[0] + random.in(-100, 100), at[1] + random.in(-100, 100), at[2] + random.in(-100, 100)};
    return {turned(yaw, pitch, scale, at),
            turned(yaw + random.in(-0.8f, 0.8f), pitch + random.in(-0.4f, 0.4f), scale * random.in(0.8f, 1.2f), was)};
}

// A picture's camera move (rows): the turn and step from the frame's view to the picture's
std::array<float, 12> random_camera_move(Random &random) {
    const Matrix m = turned(random.in(-1.5f, 1.5f), random.in(-0.5f, 0.5f), 1.0f,
                            {random.in(-50, 50), random.in(-50, 50), random.in(-50, 50)});
    std::array<float, 12> rows;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++) {
            rows[r * 4 + c] = m[c * 4 + r] - (r == c ? 1.0f : 0.0f);
        }
    }
    return rows;
}

// Where the shaders have a place in a picture: the frame's view, the camera's move, and the part's own turned by the
// picture's view (mid: its world to view's rotation)
Place in_picture(const Matrix &view, const Part &part, const Place &p, const float *camera_move, float u) {
    const Place v = placed_by(multiply(view, part.now), p);
    Vu1Between b;
    if (!vu1_between(b, part.now.data(), part.before.data(), nullptr, nullptr)) {
        b = {};
    }
    // (nd_between.h's between_move)
    double sp[3], ds[3];
    for (int r = 0; r < 3; r++) {
        sp[r] = ds[r] = 0;
        for (int c = 0; c < 3; c++) {
            sp[r] += (b.s[c * 4 + r] + b.ds[c * 4 + r] * u) * p[c];
            ds[r] += b.ds[c * 4 + r] * p[c] * u;
        }
    }
    const double phi = b.axis[3] * u, h = std::sin(0.5 * phi);
    const auto cross = [&](const double *x, double *out) {
        out[0] = b.axis[1] * x[2] - b.axis[2] * x[1];
        out[1] = b.axis[2] * x[0] - b.axis[0] * x[2];
        out[2] = b.axis[0] * x[1] - b.axis[1] * x[0];
    };
    double c1[3], c2[3], e[3];
    cross(sp, c1);
    cross(c1, c2);
    for (int r = 0; r < 3; r++) {
        e[r] = 0;
    }
    for (int c = 0; c < 3; c++) {
        const double inner = std::sin(phi) * c1[c] + 2 * h * h * c2[c] + ds[c];
        for (int r = 0; r < 3; r++) {
            e[r] += b.rot[c * 4 + r] * inner;
        }
    }
    for (int r = 0; r < 3; r++) {
        e[r] += b.dt[r] * u;
    }
    Place out = v;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            const double turn = camera_move[r * 4 + c] + (r == c ? 1.0 : 0.0);
            double world = 0; // (the view's rotation of e)
            for (int k = 0; k < 3; k++) {
                world += view[k * 4 + c] * e[k];
            }
            out[r] += camera_move[r * 4 + c] * v[c] + turn * world;
        }
        out[r] += camera_move[r * 4 + 3];
    }
    return out;
}

struct Tally {
    int pictures = 0, outside = 0, plainly_out = 0;
};

// The verdict against the vertices: every one past one same side
void judge(bool outside, const std::vector<Place> &places, Tally &tally) {
    uint32_t all = ~0u;
    for (const Place &v : places) {
        all &= sides_past(v);
    }
    tally.pictures++;
    tally.outside += outside;
    tally.plainly_out += all != 0;
    if (outside && all == 0) {
        check(false, "a model called outside has something in the window");
    }
}

void random_models() {
    Tally skinned, packed;
    for (uint32_t seed = 1; seed <= 20000; seed++) {
        Random random(seed);
        const Model model = random_model(random);
        const Matrix view = turned(random.in(-3, 3), random.in(-1, 1), 1.0f, {random.in(-500, 500), 0, random.in(-500, 500)});
        const Matrix screen = screen_matrix();
        const Part own = random_part(random), parent = random_part(random);
        const std::array<float, 12> still{}, moved = random_camera_move(random);

        PartMove move;
        const bool own_moves = vu1_between(move.model, own.now.data(), own.before.data(), nullptr, nullptr);
        const bool parent_moves = vu1_between(move.parent, parent.now.data(), parent.before.data(), nullptr, nullptr);
        check(own_moves && parent_moves, "the test's parts move");
        move.flags = VU1_MOVE_CAMERA | VU1_MOVE_MODEL;

        Vu1Record280 skin{};
        Vu1Record pack{};
        const Matrix own_screen = multiply(screen, multiply(view, own.now));
        const Matrix parent_screen = multiply(screen, multiply(view, parent.now));
        std::copy(own_screen.begin(), own_screen.end(), skin.vertex[0]);
        std::copy(parent_screen.begin(), parent_screen.end(), skin.vertex[1]);
        std::copy(own_screen.begin(), own_screen.end(), pack.vertex);
        std::copy(screen.begin(), screen.end(), skin.screen);
        std::copy(screen.begin(), screen.end(), pack.screen);
        skin.offset[0] = skin.offset[2] = pack.info[1] = int32_t(OFFSET_X * 16);
        skin.offset[1] = skin.offset[3] = pack.info[2] = int32_t(OFFSET_Y * 16);
        const ViewBounds of_skin(skinned_mesh_bounds(model.skinned), skin, move);
        const ViewBounds of_pack(packed_mesh_bounds(model.packed), pack, move);

        for (const float u : {0.0f, 0.5f, 1.0f}) {
            const float *camera = u == 0.0f ? still.data() : moved.data();
            std::vector<Place> skin_places, pack_places;
            for (size_t i = 0; i < model.places.size(); i++) {
                pack_places.push_back(in_picture(view, own, model.places[i], camera, u));
                skin_places.push_back(model.by_parent[i] ? in_picture(view, parent, model.places[i], camera, u)
                                                         : pack_places.back());
            }
            judge(of_pack.outside(WINDOW, u == 0.0f ? nullptr : camera), pack_places, packed);
            // (two parts far apart, a sphere round both: judged for what it must not say alone)
            judge(of_skin.outside(WINDOW, u == 0.0f ? nullptr : camera), skin_places, skinned);
        }
    }
    std::printf("view_bounds_test: packed %d of %d plainly out found (%d pictures), skinned %d of %d\n", packed.outside,
                packed.plainly_out, packed.pictures, skinned.outside, skinned.plainly_out);
    check(packed.outside * 10 > packed.plainly_out * 8, "most models plainly out are found");
}

void not_known() {
    const ScreenWindow window = WINDOW;
    check(!ViewBounds().outside(window, nullptr), "bounds not known are never outside");

    // far to the left: out; the same with a vertex whose w is not 1: not known
    Vu1Record record{};
    const Matrix screen = screen_matrix();
    const Matrix placed = multiply(screen, turned(0, 0, 1, {-5000, 0, 1000}));
    std::copy(placed.begin(), placed.end(), record.vertex);
    std::copy(screen.begin(), screen.end(), record.screen);
    record.info[1] = int32_t(OFFSET_X * 16);
    record.info[2] = int32_t(OFFSET_Y * 16);
    std::vector<int32_t> mesh(16, 0);
    mesh[3] = 1;
    check(ViewBounds(packed_mesh_bounds(mesh), record, PartMove()).outside(window, nullptr), "a place far left is out");
    // (a camera that turns to it moves it only where the pictures' camera moves the draw)
    std::array<float, 12> to_it{};
    to_it[3] = 5000.0f;
    PartMove by_camera;
    by_camera.flags = VU1_MOVE_CAMERA;
    check(!ViewBounds(packed_mesh_bounds(mesh), record, by_camera).outside(window, to_it.data()), "a picture moved to it has it");
    check(ViewBounds(packed_mesh_bounds(mesh), record, PartMove()).outside(window, to_it.data()), "the eye's own does not move");
    mesh[3] = 2;
    check(!ViewBounds(packed_mesh_bounds(mesh), record, PartMove()).outside(window, nullptr), "a w that is not 1 is not known");
    check(!ViewBounds(packed_mesh_bounds({}), record, PartMove()).outside(window, nullptr), "no vertices: not known");
}

} // namespace

int main() {
    random_models();
    not_known();
    std::printf("view_bounds_test: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}
