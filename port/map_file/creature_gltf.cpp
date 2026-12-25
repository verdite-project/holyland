#include "creature_gltf.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <cctype>
#include <set>
#include <tuple>

#include "glb_write.hpp"
#include "gltf_file.hpp"

namespace port::map {
namespace {

using Wrong = GltfWrong;
using Quat = std::array<double, 4>; // x, y, z, w

constexpr double kMetres = 0.01;

// ---- The game's matrices and glTF's: the game's = C glTF's C, C a half turn about x; offsets in centimetres -----------
GltfMatrix gltf_of(const Matrix &game) {
    GltfMatrix out = kGltfStill;
    constexpr std::array<double, 3> kFlip = {1, -1, -1};
    for (std::size_t r = 0; r < 3; r++) {
        for (std::size_t c = 0; c < 3; c++) {
            out[c * 4 + r] = kFlip[r] * game.m[r][c] * kFlip[c];
        }
        out[12 + r] = kFlip[r] * game.m[r][3] * kMetres;
    }
    return out;
}

Matrix game_of(const GltfMatrix &gltf) {
    Matrix out;
    constexpr std::array<float, 3> kFlip = {1, -1, -1};
    for (std::size_t r = 0; r < 3; r++) {
        for (std::size_t c = 0; c < 3; c++) {
            out.m[r][c] = kFlip[r] * static_cast<float>(gltf[c * 4 + r]) * kFlip[c];
        }
        out.m[r][3] = kFlip[r] * static_cast<float>(gltf[12 + r] * kGltfCentimetres);
    }
    return out;
}

std::array<double, 3> placed(const GltfMatrix &m, double x, double y, double z) {
    return {m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13], m[2] * x + m[6] * y + m[10] * z + m[14]};
}

std::array<double, 3> turned_unit(const GltfMatrix &m, double x, double y, double z) {
    const std::array<double, 3> n = {m[0] * x + m[4] * y + m[8] * z, m[1] * x + m[5] * y + m[9] * z, m[2] * x + m[6] * y + m[10] * z};
    const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    return length > 0 ? std::array<double, 3>{n[0] / length, n[1] / length, n[2] / length} : std::array<double, 3>{0, 1, 0};
}

Quat quat_of(const GltfMatrix &m, const std::array<double, 3> &scale) {
    double r[3][3];
    for (std::size_t i = 0; i < 3; i++) {
        for (std::size_t c = 0; c < 3; c++) {
            r[i][c] = scale[c] != 0 ? m[c * 4 + i] / scale[c] : (i == c ? 1 : 0);
        }
    }
    Quat q{};
    const double trace = r[0][0] + r[1][1] + r[2][2];
    if (trace > 0) {
        const double s = std::sqrt(trace + 1) * 2;
        q = {(r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s, s / 4};
    } else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        const double s = std::sqrt(1 + r[0][0] - r[1][1] - r[2][2]) * 2;
        q = {s / 4, (r[0][1] + r[1][0]) / s, (r[0][2] + r[2][0]) / s, (r[2][1] - r[1][2]) / s};
    } else if (r[1][1] > r[2][2]) {
        const double s = std::sqrt(1 + r[1][1] - r[0][0] - r[2][2]) * 2;
        q = {(r[0][1] + r[1][0]) / s, s / 4, (r[1][2] + r[2][1]) / s, (r[0][2] - r[2][0]) / s};
    } else {
        const double s = std::sqrt(1 + r[2][2] - r[0][0] - r[1][1]) * 2;
        q = {(r[0][2] + r[2][0]) / s, (r[1][2] + r[2][1]) / s, s / 4, (r[1][0] - r[0][1]) / s};
    }
    return q;
}

// A pose's matrix in glTF's: its translation, rotation and scale
struct Trs {
    std::array<double, 3> translation{}, scale{1, 1, 1};
    Quat rotation{0, 0, 0, 1};
};

Trs trs_of(const Pose &pose) {
    Pose unscaled = pose;
    unscaled.scale = {1, 1, 1};
    const GltfMatrix m = gltf_of(unscaled.matrix());
    Trs out;
    out.translation = {m[12], m[13], m[14]};
    out.scale = {pose.scale[0], pose.scale[1], pose.scale[2]};
    out.rotation = quat_of(m, {1, 1, 1});
    return out;
}

GltfMatrix matrix_of(const Trs &trs) {
    cJSON *node = cJSON_CreateObject();
    cJSON_AddItemToObject(node, "translation", cJSON_CreateDoubleArray(trs.translation.data(), 3));
    cJSON_AddItemToObject(node, "rotation", cJSON_CreateDoubleArray(trs.rotation.data(), 4));
    cJSON_AddItemToObject(node, "scale", cJSON_CreateDoubleArray(trs.scale.data(), 3));
    const GltfMatrix out = node_matrix(node);
    cJSON_Delete(node);
    return out;
}

std::string two_digits(std::size_t n) { return (n < 10 ? "0" : "") + std::to_string(n); }

// ---- Export ----------------------------------------------------------------------------------------------------------
void add_trs(cJSON *node, const Trs &trs) {
    cJSON_AddItemToObject(node, "translation", cJSON_CreateDoubleArray(trs.translation.data(), 3));
    cJSON_AddItemToObject(node, "rotation", cJSON_CreateDoubleArray(trs.rotation.data(), 4));
    if (trs.scale != std::array<double, 3>{1, 1, 1}) {
        cJSON_AddItemToObject(node, "scale", cJSON_CreateDoubleArray(trs.scale.data(), 3));
    }
}

class Exporter {
public:
    explicit Exporter(const Creature &creature) : creature_(creature), rest_(creature.poses(0, 0)), places_(creature.places(rest_)) {}

    std::vector<std::uint8_t> write() {
        for (const Picture &picture : creature_.pictures) {
            glb_.add_picture(picture);
        }
        add_joints();
        add_mesh();
        for (std::size_t m = 0; m < creature_.motions.size(); m++) {
            add_motion(m);
        }
        return glb_.finish();
    }

private:
    // the parts as nodes, each in its parent's children; their points under them
    void add_joints() {
        const std::size_t parts = creature_.parts.size();
        std::vector<cJSON *> nodes(parts);
        for (std::size_t p = 0; p < parts; p++) {
            nodes[p] = cJSON_CreateObject();
            cJSON_AddStringToObject(nodes[p], "name", ("Part " + two_digits(p)).c_str());
            add_trs(nodes[p], trs_of(rest_[p]));
        }
        std::vector<std::vector<std::size_t>> children(parts);
        joints_.resize(parts);
        // a node's number is known only once it is in the file: parents first, their children's numbers after
        for (std::size_t p = 0; p < parts; p++) {
            joints_[p] = glb_.add_node(nodes[p], creature_.parts[p].parent < 0);
        }
        for (std::size_t i = 0; i < Creature::kPoints; i++) {
            const CreaturePoint &point = creature_.points[i];
            if (point.part < 0 || point.part >= static_cast<int>(parts)) {
                continue;
            }
            cJSON *node = cJSON_CreateObject();
            cJSON_AddStringToObject(node, "name", ("Point " + two_digits(i)).c_str());
            const auto at = to_gltf(point.offset, kGltfMetres);
            const std::array<double, 3> translation = {at[0], at[1], at[2]};
            cJSON_AddItemToObject(node, "translation", cJSON_CreateDoubleArray(translation.data(), 3));
            children[static_cast<std::size_t>(point.part)].push_back(glb_.add_node(node, false));
        }
        for (std::size_t p = 0; p < parts; p++) {
            const int parent = creature_.parts[p].parent;
            if (parent >= 0) {
                children[static_cast<std::size_t>(parent)].insert(children[static_cast<std::size_t>(parent)].begin(), joints_[p]);
            }
        }
        for (std::size_t p = 0; p < parts; p++) {
            if (children[p].empty()) {
                continue;
            }
            std::sort(children[p].begin(), children[p].end());
            cJSON *list = cJSON_AddArrayToObject(nodes[p], "children");
            for (const std::size_t child : children[p]) {
                cJSON_AddItemToArray(list, cJSON_CreateNumber(static_cast<double>(child)));
            }
        }
        cJSON *skin = cJSON_CreateObject();
        std::vector<float> inverses;
        cJSON *joints = cJSON_AddArrayToObject(skin, "joints");
        for (std::size_t p = 0; p < parts; p++) {
            cJSON_AddItemToArray(joints, cJSON_CreateNumber(static_cast<double>(joints_[p])));
            const GltfMatrix inverse_bind = inverse(gltf_of(places_[p]));
            inverses.insert(inverses.end(), inverse_bind.begin(), inverse_bind.end());
        }
        cJSON_AddNumberToObject(skin, "inverseBindMatrices", static_cast<double>(glb_.add_accessor(inverses, "MAT4", parts)));
        cJSON_AddItemToArray(glb_.list("skins"), skin);
    }

    // one mesh of every part's surfaces, a primitive for each picture, at rest
    void add_mesh() {
        std::map<std::pair<int, int>, std::size_t> by_look; // (picture, shine)
        std::vector<Surface> surfaces;
        std::vector<VertexJoints> joints;
        for (const BodySurface &body : creature_.surfaces) {
            const auto [found, fresh] = by_look.try_emplace({body.picture, body.shine}, surfaces.size());
            if (fresh) {
                surfaces.emplace_back();
                surfaces.back().picture = body.picture;
                surfaces.back().shine = body.shine;
                surfaces.back().blending = Blending::mixed;
                joints.emplace_back();
            }
            Surface &surface = surfaces[found->second];
            VertexJoints &skin = joints[found->second];
            const auto first = static_cast<std::uint32_t>(surface.vertices.size());
            for (const BodyVertex &v : body.vertices) {
                const int seam = creature_.parts[static_cast<std::size_t>(body.part)].seam;
                const auto bone = static_cast<std::size_t>(v.on_parent && seam >= 0 ? seam : body.part);
                Vertex out = v.vertex;
                out.position = places_[bone].placed(v.vertex.position);
                Vec3 normal = places_[bone].turned(v.vertex.normal);
                const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
                if (length > 0) {
                    normal = {normal[0] / length, normal[1] / length, normal[2] / length};
                }
                out.normal = normal;
                surface.vertices.push_back(out);
                skin.joints.push_back({static_cast<std::uint16_t>(bone), 0, 0, 0});
                skin.weights.push_back({1, 0, 0, 0});
            }
            for (const std::uint32_t index : body.triangles) {
                surface.triangles.push_back(first + index);
            }
        }
        // the parts' surfaces are see-through where their vertices are
        for (Surface &surface : surfaces) {
            const bool clear = std::any_of(surface.vertices.begin(), surface.vertices.end(), [](const Vertex &v) { return v.colour[3] < 250; });
            surface.blending = clear ? Blending::mixed : Blending::none;
        }
        const auto mesh = glb_.add_mesh("Body", surfaces, joints);
        if (!mesh) {
            return;
        }
        cJSON *node = cJSON_CreateObject();
        cJSON_AddStringToObject(node, "name", "Body");
        cJSON_AddNumberToObject(node, "mesh", static_cast<double>(*mesh));
        cJSON_AddNumberToObject(node, "skin", 0);
        glb_.add_node(node, true);
    }

    void add_motion(std::size_t index) {
        const CreatureMotion &motion = creature_.motions[index];
        const std::size_t parts = creature_.parts.size(), frames = std::size_t{motion.frame_count} + 1;
        std::vector<float> times(frames);
        for (std::size_t f = 0; f < frames; f++) {
            times[f] = static_cast<float>(f) / kGameFramesASecond;
        }
        const std::size_t input = glb_.add_accessor(times, "SCALAR", frames);
        cJSON *bounds = glb_.accessor(input); // (an animation's times must say their first and last)
        cJSON_AddItemToObject(bounds, "min", cJSON_CreateFloatArray(&times.front(), 1));
        cJSON_AddItemToObject(bounds, "max", cJSON_CreateFloatArray(&times.back(), 1));
        std::vector<std::vector<float>> translation(parts), rotation(parts), scale(parts);
        for (std::size_t f = 0; f < frames; f++) {
            const std::vector<Pose> poses = creature_.poses(index, static_cast<float>(f));
            for (std::size_t p = 0; p < parts; p++) {
                Trs trs = trs_of(poses[p]);
                if (f > 0) { // (the nearer of a rotation's two quaternions, so that it turns the short way)
                    const float *before = &rotation[p][rotation[p].size() - 4];
                    double dot = 0;
                    for (std::size_t i = 0; i < 4; i++) {
                        dot += before[i] * trs.rotation[i];
                    }
                    if (dot < 0) {
                        for (double &q : trs.rotation) {
                            q = -q;
                        }
                    }
                }
                translation[p].insert(translation[p].end(), trs.translation.begin(), trs.translation.end());
                rotation[p].insert(rotation[p].end(), trs.rotation.begin(), trs.rotation.end());
                scale[p].insert(scale[p].end(), trs.scale.begin(), trs.scale.end());
            }
        }
        cJSON *animation = cJSON_CreateObject();
        cJSON_AddStringToObject(animation, "name", motion.name.c_str());
        cJSON *samplers = cJSON_AddArrayToObject(animation, "samplers");
        cJSON *channels = cJSON_AddArrayToObject(animation, "channels");
        const auto add_channel = [&](std::size_t part, const char *path, const std::vector<float> &values, const char *type) {
            cJSON *sampler = cJSON_CreateObject();
            cJSON_AddNumberToObject(sampler, "input", static_cast<double>(input));
            cJSON_AddNumberToObject(sampler, "output", static_cast<double>(glb_.add_accessor(values, type, frames)));
            cJSON_AddStringToObject(sampler, "interpolation", "LINEAR");
            cJSON_AddItemToArray(samplers, sampler);
            cJSON *channel = cJSON_CreateObject();
            cJSON_AddNumberToObject(channel, "sampler", cJSON_GetArraySize(samplers) - 1);
            cJSON *target = cJSON_AddObjectToObject(channel, "target");
            cJSON_AddNumberToObject(target, "node", static_cast<double>(joints_[part]));
            cJSON_AddStringToObject(target, "path", path);
            cJSON_AddItemToArray(channels, channel);
        };
        for (std::size_t p = 0; p < parts; p++) {
            add_channel(p, "translation", translation[p], "VEC3");
            add_channel(p, "rotation", rotation[p], "VEC4");
            const Vec3 &rest = rest_[p].scale; // (a channel only where it is not the joint's own scale)
            bool scaled = false;
            for (std::size_t i = 0; i < scale[p].size(); i++) {
                scaled = scaled || scale[p][i] != rest[i % 3];
            }
            if (scaled) {
                add_channel(p, "scale", scale[p], "VEC3");
            }
        }
        cJSON_AddItemToArray(glb_.list("animations"), animation);
    }

    const Creature &creature_;
    std::vector<Pose> rest_;
    std::vector<Matrix> places_;
    std::vector<std::size_t> joints_; // each part's node
    GlbWriter glb_;
};

// ---- Import ----------------------------------------------------------------------------------------------------------
// How near a motion's keys keep each part to the file's animation, between keys: its offset within kNearPosition_cm,
// and its turn and scale so near that what hangs on it moves at most kNearReach_cm (the errors of the parts down a
// limb add up)
constexpr float kNearPosition_cm = 0.02F, kNearReach_cm = 0.2F;
constexpr float kLooseAngle = 0.004F, kTightAngle = 0.0003F;

struct Nearness {
    float position_cm = kNearPosition_cm, angle = kLooseAngle, scale = kLooseAngle;

    // For a part whose triangles, and those of the parts that hang on it, reach `reach_cm` from it
    static Nearness reaching(float reach_cm, KeyFit fit) {
        const float times = fit == KeyFit::nearest ? 1.0F : fit == KeyFit::near ? 2.5F : fit == KeyFit::far ? 6.0F : 15.0F;
        Nearness out;
        out.angle = out.scale = times * std::clamp(kNearReach_cm / std::max(reach_cm, 1.0F), kTightAngle, kLooseAngle);
        out.position_cm *= times;
        return out;
    }
};

struct Sampler {
    std::vector<double> times, values; // values: `width` a time, three times that for CUBICSPLINE (in, value, out)
    std::size_t width = 0;
    enum class Kind { linear, step, cubic } kind = Kind::linear;

    // The value at `time`, `width` numbers
    std::vector<double> at(double time, bool rotation) const {
        const std::size_t count = times.size(), stride = kind == Kind::cubic ? width * 3 : width,
                          value_at = kind == Kind::cubic ? width : 0;
        const auto value = [&](std::size_t key, std::size_t i) { return values[key * stride + value_at + i]; };
        std::vector<double> out(width);
        std::size_t next = 0;
        while (next < count && times[next] <= time) {
            next++;
        }
        if (next == 0 || next == count) {
            const std::size_t key = next == 0 ? 0 : count - 1;
            for (std::size_t i = 0; i < width; i++) {
                out[i] = value(key, i);
            }
            return out;
        }
        const std::size_t a = next - 1, b = next;
        const double span = times[b] - times[a], t = span > 0 ? (time - times[a]) / span : 0;
        if (kind == Kind::step) {
            for (std::size_t i = 0; i < width; i++) {
                out[i] = value(a, i);
            }
        } else if (kind == Kind::cubic) {
            const double t2 = t * t, t3 = t2 * t;
            for (std::size_t i = 0; i < width; i++) {
                const double out_tangent = values[a * stride + width * 2 + i], in_tangent = values[b * stride + i];
                out[i] = (2 * t3 - 3 * t2 + 1) * value(a, i) + (t3 - 2 * t2 + t) * span * out_tangent +
                         (-2 * t3 + 3 * t2) * value(b, i) + (t3 - t2) * span * in_tangent;
            }
        } else if (rotation) { // the shorter way round
            double dot = 0;
            for (std::size_t i = 0; i < 4; i++) {
                dot += value(a, i) * value(b, i);
            }
            const double sign = dot < 0 ? -1 : 1;
            dot = std::fabs(dot);
            double wa = 1 - t, wb = t;
            if (dot < 0.9995) {
                const double angle = std::acos(dot), s = std::sin(angle);
                wa = std::sin((1 - t) * angle) / s;
                wb = std::sin(t * angle) / s;
            }
            for (std::size_t i = 0; i < 4; i++) {
                out[i] = wa * value(a, i) + wb * sign * value(b, i);
            }
        } else {
            for (std::size_t i = 0; i < width; i++) {
                out[i] = value(a, i) * (1 - t) + value(b, i) * t;
            }
        }
        if (rotation) {
            const double length = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
            for (double &q : out) {
                q = length > 0 ? q / length : q;
            }
        }
        return out;
    }
};

bool near_pose(const Pose &a, const Pose &b, const Nearness &near) {
    for (std::size_t i = 0; i < 3; i++) {
        if (std::fabs(a.position[i] - b.position[i]) > near.position_cm || std::fabs(a.rotation[i] - b.rotation[i]) > near.angle ||
            std::fabs(a.scale[i] - b.scale[i]) > near.scale) {
            return false;
        }
    }
    return true;
}

Vec3 minus(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 times(const Vec3 &a, float t) { return {a[0] * t, a[1] * t, a[2] * t}; }

// A part's poses at every frame as the fewest keys that keep near them. Between two keys the game draws a Hermite curve;
// its tangents are the poses' own slopes there (a smooth motion), or the straight line's (a sharp one), whichever fits.
class KeyFitter {
public:
    KeyFitter(const std::vector<Pose> &poses, const Nearness &near) : poses_(poses), near_(near) {
        const std::size_t last = poses.size() - 1;
        for (std::size_t k = 0; k <= last; k++) { // (the slope a frame: from the frames either side)
            const std::size_t before = k > 0 ? k - 1 : k, after = k < last ? k + 1 : k;
            const float frames = static_cast<float>(after - before);
            Pose slope;
            slope.position = frames > 0 ? times(minus(poses[after].position, poses[before].position), 1 / frames) : Vec3{};
            slope.rotation = frames > 0 ? times(minus(poses[after].rotation, poses[before].rotation), 1 / frames) : Vec3{};
            slopes_.push_back(slope);
        }
    }

    std::vector<MotionKeyPose> keys() const {
        const std::size_t last = poses_.size() - 1;
        std::vector<MotionKeyPose> out;
        std::size_t a = 0;
        MotionKeyPose key;
        key.pose = on_grid(poses_[0]);
        while (a < last) {
            Piece piece = *fit(a, a + 1); // (one frame on always fits: the curve has no frame between)
            for (std::size_t b = a + 2; b <= last; b++) {
                const std::optional<Piece> longer = fit(a, b);
                if (!longer) {
                    break;
                }
                piece = *longer;
            }
            key.frame = static_cast<std::uint16_t>(a);
            key.length = static_cast<std::uint16_t>(piece.to - a);
            key.position_out = piece.position_out;
            key.rotation_out = piece.rotation_out;
            out.push_back(key);
            key = MotionKeyPose{};
            key.pose = on_grid(poses_[piece.to]);
            key.position_in = piece.position_in;
            key.rotation_in = piece.rotation_in;
            a = piece.to;
        }
        key.frame = static_cast<std::uint16_t>(last);
        key.length = 0xFFFF;
        out.push_back(key);
        return out;
    }

private:
    // A curve from one key to the next: the tangents at either end
    struct Piece {
        std::size_t to = 0;
        Vec3 position_out{}, position_in{}, rotation_out{}, rotation_in{};
    };

    // Values on a grid well inside the nearness, the same in every part, so that the many nearly the same are the same
    // and the file keeps one
    static constexpr float kAngleStep = 1.0F / 16384, kPlaceStep_cm = 1.0F / 256;
    static Vec3 on_grid(const Vec3 &v, float step) {
        return {std::round(v[0] / step) * step, std::round(v[1] / step) * step, std::round(v[2] / step) * step};
    }
    static Pose on_grid(const Pose &pose) {
        Pose out;
        out.position = on_grid(pose.position, kPlaceStep_cm);
        out.rotation = on_grid(pose.rotation, kAngleStep);
        out.scale = on_grid(pose.scale, kAngleStep);
        return out;
    }

    // The tangents that bring the curve from a to b nearest the frames between, by least squares, one number at a time
    // (the curve is p0 w0 + p1 w1 + t0 w2 + t1 w3: straight in the tangents)
    std::pair<Vec3, Vec3> nearest_tangents(std::size_t a, std::size_t b, const Vec3 &from, const Vec3 &to, Vec3 Pose::*value) const {
        double s22 = 0, s23 = 0, s33 = 0;
        std::array<double, 3> r2{}, r3{};
        for (std::size_t k = a + 1; k < b; k++) {
            const double t = static_cast<double>(k - a) / static_cast<double>(b - a), t2 = t * t, t3 = t2 * t;
            const double w0 = 2 * t3 - 3 * t2 + 1, w1 = -2 * t3 + 3 * t2, w2 = t3 - 2 * t2 + t, w3 = t3 - t2;
            s22 += w2 * w2;
            s23 += w2 * w3;
            s33 += w3 * w3;
            for (std::size_t i = 0; i < 3; i++) {
                const double rest = (poses_[k].*value)[i] - from[i] * w0 - to[i] * w1;
                r2[i] += w2 * rest;
                r3[i] += w3 * rest;
            }
        }
        const double det = s22 * s33 - s23 * s23;
        Vec3 out{}, in{};
        if (std::fabs(det) < 1e-12) { // (one frame between: the curve's middle is the frame's, tangents alike)
            for (std::size_t i = 0; i < 3; i++) {
                const double m = s22 + 2 * s23 + s33 > 0 ? (r2[i] + r3[i]) / (s22 + 2 * s23 + s33) : 0;
                out[i] = in[i] = static_cast<float>(m);
            }
            return {out, in};
        }
        for (std::size_t i = 0; i < 3; i++) {
            out[i] = static_cast<float>((r2[i] * s33 - r3[i] * s23) / det);
            in[i] = static_cast<float>((r3[i] * s22 - r2[i] * s23) / det);
        }
        return {out, in};
    }

    // The curve from a to b, as Motion_StepModel draws it, that keeps near every frame between: of the least squares
    // tangents, the frames' own slopes, and the straight line's, the first that does
    std::optional<Piece> fit(std::size_t a, std::size_t b) const {
        const Pose from = on_grid(poses_[a]), to = on_grid(poses_[b]);
        const auto length = static_cast<float>(b - a);
        std::array<Piece, 3> tries;
        std::tie(tries[0].position_out, tries[0].position_in) = nearest_tangents(a, b, from.position, to.position, &Pose::position);
        std::tie(tries[0].rotation_out, tries[0].rotation_in) = nearest_tangents(a, b, from.rotation, to.rotation, &Pose::rotation);
        tries[1] = {b, times(slopes_[a].position, length), times(slopes_[b].position, length), times(slopes_[a].rotation, length),
                    times(slopes_[b].rotation, length)};
        tries[2] = {b, minus(to.position, from.position), minus(to.position, from.position), minus(to.rotation, from.rotation),
                    minus(to.rotation, from.rotation)};
        for (Piece &piece : tries) {
            piece.to = b;
            piece.position_out = on_grid(piece.position_out, kPlaceStep_cm);
            piece.position_in = on_grid(piece.position_in, kPlaceStep_cm);
            piece.rotation_out = on_grid(piece.rotation_out, kAngleStep);
            piece.rotation_in = on_grid(piece.rotation_in, kAngleStep);
            if (keeps_near(a, b, from, to, piece)) {
                return piece;
            }
        }
        return std::nullopt;
    }

    bool keeps_near(std::size_t a, std::size_t b, const Pose &from, const Pose &to, const Piece &piece) const {
        for (std::size_t k = a + 1; k < b; k++) {
            const float t = static_cast<float>(k - a) / static_cast<float>(b - a);
            Pose curve;
            curve.position = hermite(from.position, to.position, piece.position_out, piece.position_in, t);
            curve.rotation = hermite(from.rotation, to.rotation, piece.rotation_out, piece.rotation_in, t);
            for (std::size_t i = 0; i < 3; i++) {
                curve.scale[i] = from.scale[i] * (1 - t) + to.scale[i] * t;
            }
            if (!near_pose(curve, poses_[k], near_)) {
                return false;
            }
        }
        return true;
    }

    const std::vector<Pose> &poses_;
    Nearness near_;
    std::vector<Pose> slopes_;
};

// What a surface of the file is drawn with: BodySurface's picture and shine
struct SurfaceLook {
    int picture = -1, shine = -1;
};

class Importer {
public:
    Importer(std::span<const std::uint8_t> glb, const Creature &like, KeyFit fit) : file_(glb), like_(like), fit_(fit) {
        std::array<std::size_t, BodySurface::kShines> counts{}; // (a material that does not say: the like's most usual)
        for (const BodySurface &surface : like.surfaces) {
            if (surface.shine >= 0) {
                counts[static_cast<std::size_t>(surface.shine)] += surface.triangles.size();
            }
        }
        usual_shine_ = static_cast<int>(std::max_element(counts.begin(), counts.end()) - counts.begin());
    }

    Creature read() {
        out_.pictures = file_.pictures();
        find_parents();
        read_skin();
        read_meshes();
        read_points();
        find_reaches();
        read_motions();
        out_.slot_parts = {0, 0xFF, 0xFF};
        if (like_.parts.size() == out_.parts.size()) {
            out_.slot_parts[1] = like_.slot_parts[1];
            out_.slot_parts[2] = like_.slot_parts[2];
        }
        return std::move(out_);
    }

private:
    std::size_t node_count() const { return static_cast<std::size_t>(std::max(0, cJSON_GetArraySize(json_get(file_.root(), "nodes")))); }

    void find_parents() {
        parents_.assign(node_count(), -1);
        for (std::size_t n = 0; n < parents_.size(); n++) {
            const cJSON *child = nullptr;
            cJSON_ArrayForEach(child, json_get(file_.item("nodes", n), "children")) {
                const double c = cJSON_GetNumberValue(child);
                if (!(c >= 0 && c < static_cast<double>(parents_.size())) || parents_[static_cast<std::size_t>(c)] >= 0) {
                    throw Wrong("a node is in two nodes, or in one that is not there");
                }
                parents_[static_cast<std::size_t>(c)] = static_cast<int>(n);
            }
        }
        for (std::size_t n = 0; n < parents_.size(); n++) { // (no node inside itself)
            int up = parents_[n];
            for (std::size_t steps = 0; up >= 0; steps++, up = parents_[static_cast<std::size_t>(up)]) {
                if (steps > parents_.size()) {
                    throw Wrong("nodes inside nodes without end");
                }
            }
        }
    }

    // The part a node is or is in, -1 none
    int part_of_node(int node) const {
        for (; node >= 0; node = parents_[static_cast<std::size_t>(node)]) {
            const auto found = part_of_.find(node);
            if (found != part_of_.end()) {
                return found->second;
            }
        }
        return -1;
    }

    // The nodes' matrices from below `part`'s node (or the scene, -1) down to `node`, both ends left out of the first
    GltfMatrix between(int part, int node) const {
        const int top = part >= 0 ? joints_[static_cast<std::size_t>(part)] : -1; // (-1: from the scene)
        GltfMatrix out = kGltfStill;
        for (int n = parents_[static_cast<std::size_t>(node)]; n >= 0 && n != top; n = parents_[static_cast<std::size_t>(n)]) {
            out = node_matrix(file_.item("nodes", static_cast<std::size_t>(n))) * out;
        }
        return out;
    }

    void read_skin() {
        const cJSON *skins = json_get(file_.root(), "skins");
        if (cJSON_GetArraySize(skins) < 1) {
            throw Wrong("it has no skin: a creature's meshes are skinned to its joints, which are its parts");
        }
        const cJSON *skin = cJSON_GetArrayItem(skins, 0);
        std::vector<int> joints;
        const cJSON *joint = nullptr;
        cJSON_ArrayForEach(joint, json_get(skin, "joints")) {
            const double n = cJSON_GetNumberValue(joint);
            if (!(n >= 0 && n < static_cast<double>(node_count()))) {
                throw Wrong("its skin names a joint that is not there");
            }
            joints.push_back(static_cast<int>(n));
        }
        if (joints.empty() || joints.size() > Creature::kMostParts) {
            throw Wrong("its skin has " + std::to_string(joints.size()) + " joints, and a creature may have 1 to " +
                        std::to_string(Creature::kMostParts));
        }
        std::vector<GltfMatrix> inverse_binds(joints.size(), kGltfStill);
        if (json_get(skin, "inverseBindMatrices") != nullptr) {
            std::size_t width = 0;
            const std::vector<double> values = file_.values(json_number(skin, "inverseBindMatrices", 0), &width);
            if (width != 16 || values.size() != joints.size() * 16) {
                throw Wrong("its skin's inverse bind matrices are not one a joint");
            }
            for (std::size_t j = 0; j < joints.size(); j++) {
                std::copy_n(values.begin() + static_cast<std::ptrdiff_t>(j * 16), 16, inverse_binds[j].begin());
            }
        }
        // parts in an order where each comes after the one it hangs on: the skin's, moved where it is not so
        const std::set<int> in_skin(joints.begin(), joints.end());
        const auto joint_above = [&](int node) {
            for (int up = parents_[static_cast<std::size_t>(node)]; up >= 0; up = parents_[static_cast<std::size_t>(up)]) {
                if (in_skin.count(up) != 0) {
                    return up;
                }
            }
            return -1;
        };
        std::vector<bool> placed(joints.size());
        while (joints_.size() < joints.size()) {
            for (std::size_t j = 0; j < joints.size(); j++) {
                const int above = joint_above(joints[j]);
                if (!placed[j] && (above < 0 || part_of_.count(above) != 0)) {
                    placed[j] = true;
                    skin_part_.push_back({j, joints_.size()});
                    part_of_[joints[j]] = static_cast<int>(joints_.size());
                    joints_.push_back(joints[j]);
                    inverse_binds_.push_back(inverse_binds[j]);
                    out_.parts.push_back({above >= 0 ? part_of_[above] : -1, above >= 0 ? part_of_[above] : -1});
                    break;
                }
            }
        }
        std::sort(skin_part_.begin(), skin_part_.end());
    }

    // A vertex in a part's own space, from the mesh's (the skin's bind space)
    BodyVertex in_part(const Vertex &mesh_vertex, const std::array<double, 3> &position, const std::array<double, 3> &normal,
                       int part, bool on_parent) const {
        const GltfMatrix &inverse_bind = inverse_binds_[static_cast<std::size_t>(part)];
        const auto at = placed(inverse_bind, position[0], position[1], position[2]);
        const auto n = turned_unit(inverse_bind, normal[0], normal[1], normal[2]);
        BodyVertex out;
        out.vertex = mesh_vertex;
        out.vertex.position = to_game(at[0], at[1], at[2], kGltfCentimetres);
        out.vertex.normal = to_game(n[0], n[1], n[2], 1);
        out.on_parent = on_parent;
        return out;
    }

    void read_meshes() {
        for (std::size_t n = 0; n < node_count(); n++) {
            const cJSON *node = file_.item("nodes", n);
            if (json_get(node, "mesh") == nullptr) {
                continue;
            }
            const bool skinned = json_get(node, "skin") != nullptr;
            // an unskinned mesh moves with the part it is in, at its place there
            const int rigid_part = skinned ? -1 : std::max(0, part_of_node(static_cast<int>(n)));
            const GltfMatrix place = skinned ? kGltfStill : between(rigid_part, static_cast<int>(n)) * node_matrix(node);
            const cJSON *primitive = nullptr;
            cJSON_ArrayForEach(primitive, json_get(file_.item("meshes", json_number(node, "mesh", 0)), "primitives")) {
                constexpr std::size_t kTriangles = 4;
                if (json_number(primitive, "mode", kTriangles) == kTriangles) {
                    read_primitive(primitive, skinned, rigid_part, place);
                }
            }
        }
    }

    std::vector<double> attribute(const cJSON *attributes, const char *name, std::size_t count, std::size_t *width) const {
        if (json_get(attributes, name) == nullptr) {
            *width = 0;
            return {};
        }
        std::vector<double> out = file_.values(json_number(attributes, name, 0), width);
        if (out.size() != count * *width) {
            throw Wrong(std::string("a mesh with too few of ") + name);
        }
        return out;
    }

    void read_primitive(const cJSON *primitive, bool skinned, int rigid_part, const GltfMatrix &place) {
        const cJSON *attributes = json_get(primitive, "attributes");
        if (json_get(attributes, "POSITION") == nullptr) {
            throw Wrong("a mesh without POSITION");
        }
        std::size_t width = 0;
        const std::vector<double> positions = file_.values(json_number(attributes, "POSITION", 0), &width);
        if (width != 3) {
            throw Wrong("POSITION of a kind that is not read");
        }
        const std::size_t count = positions.size() / 3;
        std::size_t normal_width = 0, uv_width = 0, colour_width = 0, joint_width = 0, weight_width = 0;
        const std::vector<double> normals = attribute(attributes, "NORMAL", count, &normal_width),
                                  uvs = attribute(attributes, "TEXCOORD_0", count, &uv_width),
                                  colours = attribute(attributes, "COLOR_0", count, &colour_width),
                                  joints = attribute(attributes, "JOINTS_0", count, &joint_width),
                                  weights = attribute(attributes, "WEIGHTS_0", count, &weight_width);
        if (skinned && (joint_width != 4 || weight_width != 4)) {
            throw Wrong("a skinned mesh without JOINTS_0 and WEIGHTS_0 of four");
        }
        int picture = -1, shine = usual_shine_;
        std::array<double, 4> tint = {1, 1, 1, 1};
        if (json_get(primitive, "material") != nullptr) {
            const cJSON *material = file_.item("materials", json_number(primitive, "material", 0));
            const cJSON *shading = json_get(material, "pbrMetallicRoughness");
            if (const cJSON *said = json_get(json_get(material, "extras"), "shine"); cJSON_IsNumber(said)) {
                shine = said->valuedouble >= -1 && said->valuedouble < BodySurface::kShines ? static_cast<int>(said->valuedouble) : usual_shine_;
            }
            tint = json_numbers<4>(shading, "baseColorFactor", tint);
            if (const cJSON *texture = json_get(shading, "baseColorTexture")) {
                picture = static_cast<int>(json_number(file_.item("textures", json_number(texture, "index", 0)), "source", 0));
                if (picture >= static_cast<int>(out_.pictures.size())) {
                    throw Wrong("a material names a picture that is not there");
                }
            }
        }
        // each vertex: what it looks like, and the part that moves it most
        std::vector<Vertex> looks(count);
        std::vector<std::array<double, 3>> at(count), facing(count);
        std::vector<int> bone(count, rigid_part);
        for (std::size_t i = 0; i < count; i++) {
            at[i] = placed(place, positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]);
            facing[i] = normal_width == 3 ? turned_unit(place, normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2])
                                          : std::array<double, 3>{0, 1, 0};
            if (uv_width == 2) {
                looks[i].uv = {static_cast<float>(uvs[i * 2]), static_cast<float>(uvs[i * 2 + 1])};
            }
            for (std::size_t c = 0; c < 4; c++) {
                const double own = c < colour_width ? colours[i * colour_width + c] : 1.0;
                looks[i].colour[c] = c < 3 ? game_colour(own * tint[c])
                                           : static_cast<std::uint8_t>(std::lround(255 * std::clamp(own * tint[c], 0.0, 1.0)));
            }
            if (skinned) {
                std::map<int, double> by_part;
                for (std::size_t k = 0; k < 4; k++) {
                    const double joint = joints[i * 4 + k], weight = weights[i * 4 + k];
                    if (weight <= 0) {
                        continue;
                    }
                    if (!(joint >= 0 && joint < static_cast<double>(skin_part_.size()))) {
                        throw Wrong("a vertex moved by a joint the skin does not have");
                    }
                    by_part[static_cast<int>(skin_part_[static_cast<std::size_t>(joint)].second)] += weight;
                }
                bone[i] = by_part.empty() ? 0 : std::max_element(by_part.begin(), by_part.end(), [](const auto &a, const auto &b) {
                    return a.second < b.second;
                })->first;
            }
        }
        std::vector<std::uint32_t> indices;
        if (json_get(primitive, "indices") != nullptr) {
            for (const double index : file_.values(json_number(primitive, "indices", 0), &width)) {
                if (!(index >= 0 && index < static_cast<double>(count))) {
                    throw Wrong("a triangle with a corner that is not there");
                }
                indices.push_back(static_cast<std::uint32_t>(index));
            }
        } else {
            for (std::size_t i = 0; i < count; i++) {
                indices.push_back(static_cast<std::uint32_t>(i));
            }
        }
        const bool mirrored = !skinned && determinant(place) < 0;
        for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
            std::array<std::uint32_t, 3> corners = {indices[t], indices[t + 1], indices[t + 2]};
            if (mirrored) {
                std::swap(corners[1], corners[2]);
            }
            add_triangle(corners, bone, looks, at, facing, {picture, shine});
        }
    }

    // A triangle on the part it bends with: one of its corners' parts whose parent has the others, the deepest; else the
    // part of most of its corners, all of it
    void add_triangle(const std::array<std::uint32_t, 3> &corners, const std::vector<int> &bone, const std::vector<Vertex> &looks,
                      const std::vector<std::array<double, 3>> &at, const std::vector<std::array<double, 3>> &facing, const SurfaceLook &look) {
        int part = -1;
        for (const std::uint32_t c : corners) {
            const int candidate = bone[c];
            const int parent = out_.parts[static_cast<std::size_t>(candidate)].seam;
            const bool holds = std::all_of(corners.begin(), corners.end(), [&](std::uint32_t o) { return bone[o] == candidate || bone[o] == parent; });
            if (holds && candidate > part) {
                part = candidate;
            }
        }
        bool whole = false;
        if (part < 0) {
            whole = true;
            part = bone[corners[0]];
            if (bone[corners[1]] == bone[corners[2]]) {
                part = bone[corners[1]];
            }
        }
        BodySurface &surface = surface_for(part, look.picture, look.shine);
        const int seam = out_.parts[static_cast<std::size_t>(part)].seam;
        for (const std::uint32_t c : corners) {
            const bool on_parent = !whole && bone[c] != part && bone[c] == seam;
            const auto key = std::make_tuple(&surface - out_.surfaces.data(), c, on_parent);
            const auto [found, fresh] = made_.try_emplace(key, static_cast<std::uint32_t>(surface.vertices.size()));
            if (fresh) {
                surface.vertices.push_back(in_part(looks[c], at[c], facing[c], on_parent ? seam : part, on_parent));
            }
            surface.triangles.push_back(found->second);
        }
    }

    BodySurface &surface_for(int part, int picture, int shine) {
        const auto [found, fresh] = surfaces_.try_emplace({part, picture, shine}, out_.surfaces.size());
        if (fresh) {
            BodySurface surface;
            surface.part = part;
            surface.picture = picture;
            surface.shine = shine;
            out_.surfaces.push_back(std::move(surface));
        }
        return out_.surfaces[found->second];
    }

    void read_points() {
        for (std::size_t n = 0; n < node_count(); n++) {
            const std::string name = json_text(file_.item("nodes", n), "name");
            if (name.size() != 8 || name.compare(0, 6, "Point ") != 0 || !std::isdigit(static_cast<unsigned char>(name[6])) ||
                !std::isdigit(static_cast<unsigned char>(name[7]))) {
                continue;
            }
            const std::size_t number = static_cast<std::size_t>(std::stoi(name.substr(6)));
            const int part = part_of_node(static_cast<int>(n));
            if (number >= Creature::kPoints || part < 0) {
                continue;
            }
            const GltfMatrix place = between(part, static_cast<int>(n)) * node_matrix(file_.item("nodes", n));
            out_.points[number] = {part, to_game(place[12], place[13], place[14], kGltfCentimetres)};
        }
    }

    // How far each part's triangles and those of the parts below it reach from it, at rest
    void find_reaches() {
        const std::size_t parts = out_.parts.size();
        reach_cm_.assign(parts, 0);
        std::vector<std::array<double, 3>> origins(parts);
        for (std::size_t p = 0; p < parts; p++) {
            const GltfMatrix bind = inverse(inverse_binds_[p]);
            origins[p] = {bind[12] * kGltfCentimetres, bind[13] * kGltfCentimetres, bind[14] * kGltfCentimetres};
        }
        for (const BodySurface &surface : out_.surfaces) {
            for (const BodyVertex &v : surface.vertices) {
                const int own = v.on_parent ? out_.parts[static_cast<std::size_t>(surface.part)].seam : surface.part;
                const GltfMatrix bind = inverse(inverse_binds_[static_cast<std::size_t>(own)]);
                const auto &g = v.vertex.position; // (the part's space, the game's axes: back to glTF's, then the bind's)
                const auto at = placed(bind, g[0] / kGltfCentimetres, -g[1] / kGltfCentimetres, -g[2] / kGltfCentimetres);
                for (int p = own; p >= 0; p = out_.parts[static_cast<std::size_t>(p)].parent) {
                    const auto &o = origins[static_cast<std::size_t>(p)];
                    const double dx = at[0] * kGltfCentimetres - o[0], dy = at[1] * kGltfCentimetres - o[1], dz = at[2] * kGltfCentimetres - o[2];
                    reach_cm_[static_cast<std::size_t>(p)] = std::max(reach_cm_[static_cast<std::size_t>(p)], static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz)));
                }
            }
        }
        for (std::size_t p = parts; p-- > 0;) { // (and what hangs on its children, even with no triangles of their own)
            const int parent = out_.parts[p].parent;
            if (parent >= 0) {
                const auto &a = origins[p], &b = origins[static_cast<std::size_t>(parent)];
                const double gap = std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
                reach_cm_[static_cast<std::size_t>(parent)] = std::max(reach_cm_[static_cast<std::size_t>(parent)], reach_cm_[p] + static_cast<float>(gap));
            }
        }
    }

    // A part's pose in its parent's space, the game's, from its node's own translation, rotation and scale. From them, not
    // the matrix they make: a part scaled to nothing (as the game hides one) keeps its turn.
    Pose pose_of_part(std::size_t part, const Trs &own, const Vec3 &near) const {
        const GltfMatrix above = between(out_.parts[part].parent, joints_[part]);
        if (above != kGltfStill) {
            return pose_of(game_of(above * matrix_of(own)), near);
        }
        Trs turn = own;
        turn.scale = {1, 1, 1};
        Pose out = pose_of(game_of(matrix_of(turn)), near);
        for (std::size_t i = 0; i < 3; i++) {
            out.scale[i] = static_cast<float>(own.scale[i]);
        }
        return out;
    }

    void read_motions() {
        const cJSON *animations = json_get(file_.root(), "animations");
        const std::size_t count = static_cast<std::size_t>(std::max(0, cJSON_GetArraySize(animations)));
        if (count == 0) {
            if (like_.parts.size() != out_.parts.size()) {
                throw Wrong("it has no animations, and its skeleton is not the creature's it is like (" +
                            std::to_string(like_.parts.size()) + " parts, it has " + std::to_string(out_.parts.size()) + ")");
            }
            out_.motions = like_.motions;
            return;
        }
        if (count > Creature::kMostMotions) {
            throw Wrong(std::to_string(count) + " animations, and a creature may have " + std::to_string(Creature::kMostMotions));
        }
        std::vector<std::pair<std::size_t, CreatureMotion>> motions;
        for (std::size_t a = 0; a < count; a++) {
            const cJSON *animation = cJSON_GetArrayItem(animations, static_cast<int>(a));
            CreatureMotion motion = read_motion(animation, a);
            // "Motion 07" is motion 7: the exported creature's order whatever order the file has them in
            std::size_t order = 1000 + a;
            if (motion.name.size() == 9 && motion.name.compare(0, 7, "Motion ") == 0 && std::isdigit(static_cast<unsigned char>(motion.name[7])) &&
                std::isdigit(static_cast<unsigned char>(motion.name[8]))) {
                order = static_cast<std::size_t>(std::stoi(motion.name.substr(7)));
            }
            motions.emplace_back(order, std::move(motion));
        }
        std::stable_sort(motions.begin(), motions.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (auto &[order, motion] : motions) {
            out_.motions.push_back(std::move(motion));
        }
    }

    CreatureMotion read_motion(const cJSON *animation, std::size_t index) {
        CreatureMotion out;
        out.name = json_text(animation, "name");
        if (out.name.empty()) {
            out.name = "Animation " + std::to_string(index);
        }
        std::vector<Sampler> samplers;
        const cJSON *sampler = nullptr;
        double end = 0;
        cJSON_ArrayForEach(sampler, json_get(animation, "samplers")) {
            Sampler s;
            std::size_t width = 0;
            s.times = file_.values(json_number(sampler, "input", 0), &width);
            s.values = file_.values(json_number(sampler, "output", 0), &s.width);
            const std::string kind = json_text(sampler, "interpolation");
            s.kind = kind == "STEP" ? Sampler::Kind::step : kind == "CUBICSPLINE" ? Sampler::Kind::cubic : Sampler::Kind::linear;
            const std::size_t each = s.kind == Sampler::Kind::cubic ? 3 : 1;
            if (width != 1 || s.times.empty() || s.values.size() != s.times.size() * s.width * each) {
                throw Wrong("animation \"" + out.name + "\" has times and values that do not go together");
            }
            end = std::max(end, s.times.back());
            samplers.push_back(std::move(s));
        }
        constexpr double kLongest_s = 2000.0 / kGameFramesASecond; // (a key's length is 16 bits; this is long enough)
        if (end > kLongest_s) {
            throw Wrong("animation \"" + out.name + "\" is longer than " + std::to_string(static_cast<int>(kLongest_s)) + " seconds");
        }
        // each part's channels: translation, rotation, scale
        std::vector<std::array<const Sampler *, 3>> channels(out_.parts.size(), {nullptr, nullptr, nullptr});
        const cJSON *channel = nullptr;
        cJSON_ArrayForEach(channel, json_get(animation, "channels")) {
            const cJSON *target = json_get(channel, "target");
            const auto node = static_cast<int>(json_number(target, "node", 0xFFFFFFFF));
            const auto found = part_of_.find(node);
            const std::string path = json_text(target, "path");
            const std::size_t which = path == "translation" ? 0 : path == "rotation" ? 1 : path == "scale" ? 2 : 3;
            const std::size_t number = json_number(channel, "sampler", samplers.size());
            if (found == part_of_.end() || which == 3) {
                continue; // (a node that is no part, or weights)
            }
            if (number >= samplers.size() || samplers[number].width != (which == 1 ? 4U : 3U)) {
                throw Wrong("animation \"" + out.name + "\" has a channel of values that do not go with it");
            }
            channels[static_cast<std::size_t>(found->second)][which] = &samplers[number];
        }
        const std::size_t frames = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(end * kGameFramesASecond)));
        out.frame_count = static_cast<std::uint16_t>(frames);
        out.keys.resize(out_.parts.size());
        out.part_flags.resize(out_.parts.size());
        for (std::size_t p = 0; p < out_.parts.size(); p++) {
            out.part_flags[p] = static_cast<std::uint8_t>(p & 0x7F);
            const cJSON *node = file_.item("nodes", static_cast<std::size_t>(joints_[p]));
            if (json_get(node, "matrix") != nullptr) {
                throw Wrong("joint \"" + json_text(node, "name") + "\" has a matrix: a joint's is to be its translation, rotation and scale");
            }
            Trs rest;
            const auto translation = json_numbers<3>(node, "translation", {0, 0, 0});
            const auto rotation = json_numbers<4>(node, "rotation", {0, 0, 0, 1});
            const auto scale = json_numbers<3>(node, "scale", {1, 1, 1});
            std::copy(translation.begin(), translation.end(), rest.translation.begin());
            std::copy(rotation.begin(), rotation.end(), rest.rotation.begin());
            std::copy(scale.begin(), scale.end(), rest.scale.begin());
            std::vector<Pose> poses;
            Vec3 near{};
            for (std::size_t f = 0; f <= frames; f++) {
                const double time = static_cast<double>(f) / kGameFramesASecond;
                Trs trs = rest;
                for (std::size_t which = 0; which < 3; which++) {
                    if (channels[p][which] == nullptr) {
                        continue;
                    }
                    const std::vector<double> v = channels[p][which]->at(time, which == 1);
                    std::copy(v.begin(), v.end(), which == 0 ? trs.translation.begin() : which == 1 ? trs.rotation.begin() : trs.scale.begin());
                }
                poses.push_back(pose_of_part(p, trs, near));
                near = poses.back().rotation;
            }
            out.keys[p] = KeyFitter(poses, Nearness::reaching(reach_cm_[p], fit_)).keys();
        }
        return out;
    }

    GltfFile file_;
    const Creature &like_;
    Creature out_;
    std::vector<int> parents_;                                // each node's node, -1 none
    std::vector<int> joints_;                                 // each part's node
    std::map<int, int> part_of_;                              // a joint's node: its part
    std::vector<std::pair<std::size_t, std::size_t>> skin_part_; // the skin's joint number: its part
    std::vector<GltfMatrix> inverse_binds_;                   // each part's
    std::vector<float> reach_cm_;                             // each part's (find_reaches)
    KeyFit fit_;
    int usual_shine_ = 0;
    std::map<std::tuple<int, int, int>, std::size_t> surfaces_; // (part, picture, shine): its surface
    std::map<std::tuple<std::ptrdiff_t, std::uint32_t, bool>, std::uint32_t> made_; // a corner's vertex in its surface
};

} // namespace

std::vector<std::uint8_t> export_creature_glb(const Creature &creature) { return Exporter(creature).write(); }

std::optional<Creature> read_creature_glb(std::span<const std::uint8_t> glb, const Creature &like, KeyFit fit, std::string *error) {
    try {
        return Importer(glb, like, fit).read();
    } catch (const GltfWrong &wrong) {
        if (error != nullptr) {
            *error = wrong.what();
        }
        return std::nullopt;
    }
}

std::optional<MadeCreature> make_creature_glb(std::span<const std::uint8_t> glb, std::span<const std::uint8_t> like_file,
                                              std::size_t room, std::string *error) {
    const std::optional<Creature> like = read_creature(like_file, error);
    if (!like) {
        return std::nullopt;
    }
    for (const KeyFit fit : {KeyFit::nearest, KeyFit::near, KeyFit::far, KeyFit::farthest}) {
        std::optional<Creature> creature = read_creature_glb(glb, *like, fit, error);
        if (!creature) {
            return std::nullopt;
        }
        std::optional<std::vector<std::uint8_t>> file = write_creature(*creature, like_file, room, error);
        if (file) {
            return MadeCreature{std::move(*creature), std::move(*file)};
        }
        if (fit == KeyFit::farthest || creature->motions.empty()) {
            return std::nullopt; // (*error: what the last says)
        }
    }
    return std::nullopt;
}

} // namespace port::map
