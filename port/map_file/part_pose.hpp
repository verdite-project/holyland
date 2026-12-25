// A jointed model's part placed on its parent, as the game does it (decomp: ModelMatrix_BuildPartLocal): its scale, then
// its three angles about x, then z, then y, then its offset. The game's axes and units (centimetres, y down). Any thread.
#pragma once

#include <array>
#include <cmath>

namespace port::map {

using Vec3 = std::array<float, 3>;

// Three rows of four: a turn and an offset
struct Matrix {
    float m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

    Vec3 turned(const Vec3 &v) const {
        Vec3 out{};
        for (std::size_t r = 0; r < 3; r++) {
            out[r] = m[r][0] * v[0] + m[r][1] * v[1] + m[r][2] * v[2];
        }
        return out;
    }
    Vec3 placed(const Vec3 &v) const {
        Vec3 out = turned(v);
        for (std::size_t r = 0; r < 3; r++) {
            out[r] += m[r][3];
        }
        return out;
    }
    Matrix operator*(const Matrix &b) const {
        Matrix out;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 4; c++) {
                out.m[r][c] = m[r][0] * b.m[0][c] + m[r][1] * b.m[1][c] + m[r][2] * b.m[2][c] + (c == 3 ? m[r][3] : 0.0F);
            }
        }
        return out;
    }
    // The other way: only for a turn without a squash (a part's scale of 1, or the same on every axis)
    Matrix inverse() const {
        Matrix out;
        float scale2 = m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0];
        scale2 = scale2 > 0 ? scale2 : 1;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                out.m[r][c] = m[c][r] / scale2;
            }
        }
        for (int r = 0; r < 3; r++) {
            out.m[r][3] = -(out.m[r][0] * m[0][3] + out.m[r][1] * m[1][3] + out.m[r][2] * m[2][3]);
        }
        return out;
    }
};

// A turn about one axis (0 x, 1 y, 2 z), as sceVu0RotMatrixX/Y/Z make it
inline Matrix turn(int axis, float angle) {
    Matrix out;
    const int a = (axis + 1) % 3, b = (axis + 2) % 3;
    out.m[a][a] = out.m[b][b] = std::cos(angle);
    out.m[a][b] = -std::sin(angle);
    out.m[b][a] = std::sin(angle);
    return out;
}

struct Pose {
    Vec3 position{}, rotation{}, scale{1, 1, 1}; // rotation: the angles about x, y and z

    Matrix matrix() const {
        Matrix scaled;
        for (int i = 0; i < 3; i++) {
            scaled.m[i][i] = scale[static_cast<std::size_t>(i)];
        }
        Matrix out = turn(1, rotation[1]) * turn(2, rotation[2]) * turn(0, rotation[0]) * scaled;
        for (int i = 0; i < 3; i++) {
            out.m[i][3] = position[static_cast<std::size_t>(i)];
        }
        return out;
    }
};

// The pose a matrix is: its angles near `near`'s (each within half a turn), so that a motion's keys do not jump a turn
inline Pose pose_of(const Matrix &matrix, const Vec3 &near = {}) {
    Pose out;
    for (std::size_t c = 0; c < 3; c++) {
        out.scale[c] = std::sqrt(matrix.m[0][c] * matrix.m[0][c] + matrix.m[1][c] * matrix.m[1][c] + matrix.m[2][c] * matrix.m[2][c]);
        out.position[c] = matrix.m[c][3];
    }
    // a turned-inside-out part (one of the disc's has scale -1, -1, -1): its scale is what is negative, not its turn
    const float det = matrix.m[0][0] * (matrix.m[1][1] * matrix.m[2][2] - matrix.m[1][2] * matrix.m[2][1]) -
                      matrix.m[0][1] * (matrix.m[1][0] * matrix.m[2][2] - matrix.m[1][2] * matrix.m[2][0]) +
                      matrix.m[0][2] * (matrix.m[1][0] * matrix.m[2][1] - matrix.m[1][1] * matrix.m[2][0]);
    if (det < 0) {
        for (float &s : out.scale) {
            s = -s;
        }
    }
    float r[3][3];
    for (int i = 0; i < 3; i++) {
        for (int c = 0; c < 3; c++) {
            r[i][c] = out.scale[static_cast<std::size_t>(c)] != 0 ? matrix.m[i][c] / out.scale[static_cast<std::size_t>(c)] : (i == c ? 1.0F : 0.0F);
        }
    }
    // turn y * turn z * turn x: r[1][0] = sin z, r[1][1] = cos z cos x, r[1][2] = -cos z sin x, r[0][0] = cos y cos z,
    // r[2][0] = -sin y cos z
    const float z = std::asin(std::fmax(-1.0F, std::fmin(1.0F, r[1][0])));
    float x = 0, y = 0;
    if (std::fabs(r[1][0]) < 0.99999F) {
        x = std::atan2(-r[1][2], r[1][1]);
        y = std::atan2(-r[2][0], r[0][0]);
    } else { // z a quarter turn: only x + y or x - y is known; x keeps its last
        // sin z = 1: r[0][1] = -cos(y + x), r[2][1] = sin(y + x); sin z = -1: r[0][1] = cos(y - x), r[2][1] = -sin(y - x)
        x = near[0];
        y = r[1][0] > 0 ? std::atan2(r[2][1], -r[0][1]) - x : std::atan2(-r[2][1], r[0][1]) + x;
    }
    out.rotation = {x, y, z};
    constexpr float kTurn = 6.2831855F;
    for (std::size_t i = 0; i < 3; i++) {
        out.rotation[i] -= kTurn * std::round((out.rotation[i] - near[i]) / kTurn);
    }
    return out;
}

// The game's curve between two keys (decomp: ModelMotion_Hermite); `ratio` 0 to 1
inline Vec3 hermite(const Vec3 &p0, const Vec3 &p1, const Vec3 &t0, const Vec3 &t1, float ratio) {
    const float squared = ratio * ratio, cubed = squared * ratio;
    const float w0 = cubed + cubed - 3.0F * squared + 1.0F, w1 = -2.0F * cubed + 3.0F * squared,
                w2 = cubed - (squared + squared) + ratio, w3 = cubed - squared;
    Vec3 out{};
    for (std::size_t i = 0; i < 3; i++) {
        out[i] = p0[i] * w0 + p1[i] * w1 + t0[i] * w2 + t1[i] * w3;
    }
    return out;
}

} // namespace port::map
