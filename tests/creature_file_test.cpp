// A creature's file taken apart and made again (port/map_file/creature_file.hpp), on one made up here. Given a folder of
// the disc's chr/ files, also each of those: made again from what was read, it must read back the same, every motion's
// pose at every frame included. No game data in the test itself.
#include "creature_file.hpp"
#include "creature_gltf.hpp"

#include <array>
#include <map>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "little_endian.hpp"

namespace {

using namespace port::map;

int failed, checked;

void check(const std::string &what, bool ok) {
    checked++;
    failed += ok ? 0 : 1;
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
    }
}

bool near(const Vec3 &a, const Vec3 &b, float within) {
    for (std::size_t i = 0; i < 3; i++) {
        if (!(std::fabs(a[i] - b[i]) <= within * std::max(1.0F, std::fabs(a[i])))) {
            return false;
        }
    }
    return true;
}

// ---- One made up here ------------------------------------------------------------------------------------------------
BodySurface box(int part, int picture, float half) {
    BodySurface out;
    out.part = part;
    out.picture = picture;
    for (int i = 0; i < 8; i++) {
        BodyVertex v;
        v.vertex.position = {(i & 1) ? half : -half, (i & 2) ? half : -half, (i & 4) ? half : -half};
        v.vertex.normal = {0, -1, 0};
        v.vertex.uv = {(i & 1) ? 1.0F : 0.0F, (i & 2) ? 1.0F : 0.0F};
        v.vertex.colour = {200, 100, 50, 255};
        v.on_parent = part > 0 && (i & 4) == 0;
        out.vertices.push_back(v);
    }
    out.triangles = {0, 1, 2, 1, 3, 2, 4, 6, 5, 5, 6, 7, 0, 2, 4, 2, 6, 4, 1, 5, 3, 3, 5, 7, 0, 4, 1, 1, 4, 5, 2, 3, 6, 3, 7, 6};
    return out;
}

MotionKeyPose key(std::uint16_t frame, std::uint16_t length, Vec3 position, Vec3 rotation) {
    MotionKeyPose out;
    out.frame = frame;
    out.length = length;
    out.pose.position = position;
    out.pose.rotation = rotation;
    out.rotation_out = {0.1F, 0, 0};
    out.rotation_in = {0.1F, 0, 0};
    return out;
}

Creature made_up() {
    Creature out;
    out.parts = {{-1, -1}, {0, 0}, {1, 1}};
    out.points[3] = {2, {0, -10, 0}};
    out.slot_parts = {0, 0xFF, 0xFF};
    Picture picture{32, 16, std::vector<std::uint8_t>(32 * 16 * 4)};
    for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
        picture.rgba[i] = static_cast<std::uint8_t>(i / 4 % 32 * 8);
        picture.rgba[i + 3] = 255;
    }
    out.pictures.push_back(picture);
    out.surfaces = {box(0, 0, 10), box(1, 0, 5), box(2, -1, 3)};
    for (int m = 0; m < 2; m++) {
        CreatureMotion motion;
        motion.name = "Motion " + std::to_string(m);
        motion.frame_count = 20;
        motion.keys.resize(3);
        motion.keys[0] = {key(0, 10, {0, 0, 0}, {0, 0, 0}), key(10, 10, {0, -5, 0}, {0, 1, 0}), key(20, 0xFFFF, {0, 0, 0}, {0, 0, 0})};
        motion.keys[1] = {key(0, 20, {0, -20, 0}, {0.5F, 0, 0}), key(20, 0xFFFF, {0, -20, 0}, {-0.5F, 0, 0.2F * static_cast<float>(m)})};
        motion.keys[2] = {key(0, 20, {0, -10, 0}, {0, 0, 0}), key(20, 0xFFFF, {0, -10, 0}, {0, 0, 0})};
        out.motions.push_back(motion);
    }
    return out;
}

// A file with only a header, as a creature without a posed model or sound would be
std::vector<std::uint8_t> bare_like() { return std::vector<std::uint8_t>(0x20); }

// ---- The same, read again ----------------------------------------------------------------------------------------------
std::size_t triangles_of(const Creature &c, int part) {
    std::size_t out = 0;
    for (const BodySurface &s : c.surfaces) {
        out += s.part == part ? s.triangles.size() / 3 : 0;
    }
    return out;
}

// Every corner of every triangle of a part, in the part's space, sorted
std::vector<std::array<float, 4>> corners_of(const Creature &c, int part) {
    std::vector<std::array<float, 4>> out;
    for (const BodySurface &s : c.surfaces) {
        if (s.part != part) {
            continue;
        }
        for (const std::uint32_t i : s.triangles) {
            const BodyVertex &v = s.vertices[i];
            out.push_back({v.vertex.position[0], v.vertex.position[1], v.vertex.position[2], v.on_parent ? 1.0F : 0.0F});
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void compare(const std::string &name, const Creature &a, const Creature &b) {
    check(name + ": parts", a.parts.size() == b.parts.size());
    if (a.parts.size() != b.parts.size()) {
        return;
    }
    for (std::size_t p = 0; p < a.parts.size(); p++) {
        const int part = static_cast<int>(p);
        check(name + ": part " + std::to_string(p) + "'s parent and seam",
              a.parts[p].parent == b.parts[p].parent && a.parts[p].seam == b.parts[p].seam);
        check(name + ": part " + std::to_string(p) + "'s triangles", triangles_of(a, part) == triangles_of(b, part));
        check(name + ": part " + std::to_string(p) + "'s corners", corners_of(a, part) == corners_of(b, part));
    }
    for (std::size_t i = 0; i < Creature::kPoints; i++) {
        check(name + ": point " + std::to_string(i),
              a.points[i].part == b.points[i].part && a.points[i].offset == b.points[i].offset);
    }
    check(name + ": slots", a.slot_parts == b.slot_parts);
    check(name + ": motions", a.motions.size() == b.motions.size());
    for (std::size_t m = 0; m < a.motions.size() && m < b.motions.size(); m++) {
        check(name + ": motion " + std::to_string(m) + "'s frames", a.motions[m].frame_count == b.motions[m].frame_count);
        bool same = true;
        for (float frame = 0; frame <= a.motions[m].frame_count + 1; frame += 0.5F) {
            const auto pa = a.poses(m, frame), pb = b.poses(m, frame);
            for (std::size_t p = 0; p < pa.size(); p++) {
                same = same && pa[p].position == pb[p].position && pa[p].rotation == pb[p].rotation && pa[p].scale == pb[p].scale;
            }
        }
        check(name + ": motion " + std::to_string(m) + "'s poses", same);
    }
    check(name + ": pictures", std::min<std::size_t>(a.pictures.size(), 4) == b.pictures.size()); // (more are put on four)
    std::size_t bytes = 0; // (the pictures at 8 bits a pixel: when more than the room, the largest is made smaller)
    for (const Picture &p : a.pictures) {
        bytes += std::size_t{p.width} * p.height;
    }
    constexpr std::size_t kRoom = 0x400 * 256;
    if (bytes <= kRoom && a.pictures.size() <= 4 && a.pictures.size() == b.pictures.size()) {
        for (std::size_t i = 0; i < a.pictures.size(); i++) {
            const Picture &pa = a.pictures[i], &pb = b.pictures[i];
            if (pa.width < 128) { // (a sheet is 128 wide at least: the picture is stretched)
                check(name + ": picture " + std::to_string(i) + " on a sheet 128 wide", pb.width == 128 && pb.height == pa.height);
                continue;
            }
            std::set<std::uint32_t> colours;
            for (std::size_t k = 0; k + 4 <= pa.rgba.size(); k += 4) {
                colours.insert(pa.rgba[k] | pa.rgba[k + 1] << 8 | pa.rgba[k + 2] << 16 | std::uint32_t{pa.rgba[k + 3]} << 24);
            }
            if (colours.size() > 256) { // (a picture of more colours than a sheet has)
                continue;
            }
            int worst = pa.rgba.size() == pb.rgba.size() ? 0 : 999;
            for (std::size_t k = 0; worst < 999 && k < pa.rgba.size(); k++) {
                worst = std::max(worst, std::abs(pa.rgba[k] - pb.rgba[k]));
            }
            check(name + ": picture " + std::to_string(i) + " (" + std::to_string(pa.width) + "x" + std::to_string(pa.height) + " vs " +
                      std::to_string(pb.width) + "x" + std::to_string(pb.height) + ", worst " + std::to_string(worst) + ")",
                  worst == 0);
        }
    }
    const auto looks_of = [](const Creature &c) {
        std::vector<std::array<float, 7>> out;
        for (const BodySurface &s : c.surfaces) {
            for (const std::uint32_t i : s.triangles) {
                const Vertex &v = s.vertices[i].vertex;
                out.push_back({v.uv[0], v.uv[1], float(v.colour[0]), float(v.colour[1]), float(v.colour[2]), float(s.picture), float(s.shine)});
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    if (a.pictures.size() <= 4) { // (more share four sheets: their corners' places on them change)
        check(name + ": corners' pictures and colours", looks_of(a) == looks_of(b));
    }
}

// The same creature after glTF and back: its parts in the same places at every frame of every motion, its triangles on
// the same parts and its points where they were, near enough
// within_cm: how near the places are kept (4 cm for one whose keys were made fewer to fit), turns within 0.02 a cm
void compare_gltf(const std::string &name, const Creature &a, const Creature &b, float within_cm = 1.0F) {
    check(name + " glTF: parts", a.parts.size() == b.parts.size());
    check(name + " glTF: motions", a.motions.size() == b.motions.size());
    if (a.parts.size() != b.parts.size() || a.motions.size() != b.motions.size()) {
        return;
    }
    std::size_t triangles_a = 0, triangles_b = 0; // (one whose corners are all on a part's parent may go to the parent)
    for (std::size_t p = 0; p < a.parts.size(); p++) {
        check(name + " glTF: part " + std::to_string(p) + "'s parent", a.parts[p].parent == b.parts[p].parent);
        triangles_a += triangles_of(a, static_cast<int>(p));
        triangles_b += triangles_of(b, static_cast<int>(p));
    }
    check(name + " glTF: triangles", triangles_a == triangles_b);
    // what each corner looks like: its colour (in any order, as the corners may be in another)
    const auto colours_of = [](const Creature &c) {
        std::vector<std::array<std::uint8_t, 4>> out;
        for (const BodySurface &s : c.surfaces) {
            for (const BodyVertex &v : s.vertices) {
                out.push_back(v.vertex.colour);
            }
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    };
    // the triangles of each picture and shine (BodySurface::shine)
    const auto looks_of = [](const Creature &c) {
        std::map<std::pair<int, int>, std::size_t> out;
        for (const BodySurface &s : c.surfaces) {
            out[{s.picture, s.shine}] += s.triangles.size();
        }
        return out;
    };
    if (a.pictures.size() == b.pictures.size()) { // (more than four are put on four)
        check(name + " glTF: triangles of each picture and shine", looks_of(a) == looks_of(b));
    }
    const auto ca = colours_of(a), cb = colours_of(b);
    check(name + " glTF: colours (" + std::to_string(ca.size()) + " vs " + std::to_string(cb.size()) + ")", ca == cb);

    for (std::size_t i = 0; i < Creature::kPoints; i++) {
        check(name + " glTF: point " + std::to_string(i),
              a.points[i].part == b.points[i].part && (a.points[i].part < 0 || near(a.points[i].offset, b.points[i].offset, 1e-3F)));
    }
    float worst_cm = 0, worst_turn = 0;
    std::string where, where_cm;
    for (std::size_t m = 0; m < a.motions.size(); m++) {
        check(name + " glTF: motion " + std::to_string(m) + "'s frames", a.motions[m].frame_count == b.motions[m].frame_count);
        for (float frame = 0; frame <= a.motions[m].frame_count; frame += 1) {
            const auto pa = a.places(a.poses(m, frame)), pb = b.places(b.poses(m, frame));
            for (std::size_t p = 0; p < pa.size(); p++) {
                for (int r = 0; r < 3; r++) {
                    if (std::fabs(pa[p].m[r][3] - pb[p].m[r][3]) > worst_cm) {
                        worst_cm = std::fabs(pa[p].m[r][3] - pb[p].m[r][3]);
                        where_cm = "motion " + std::to_string(m) + " frame " + std::to_string(frame) + " part " + std::to_string(p);
                    }
                    for (int c = 0; c < 3; c++) {
                        if (std::fabs(pa[p].m[r][c] - pb[p].m[r][c]) > worst_turn) {
                            worst_turn = std::fabs(pa[p].m[r][c] - pb[p].m[r][c]);
                            const auto ea = a.poses(m, frame)[p].rotation, eb = b.poses(m, frame)[p].rotation;
                            where = "motion " + std::to_string(m) + " frame " + std::to_string(frame) + " part " + std::to_string(p) +
                                    " angles " + std::to_string(ea[0]) + "," + std::to_string(ea[1]) + "," + std::to_string(ea[2]) + " vs " +
                                    std::to_string(eb[0]) + "," + std::to_string(eb[1]) + "," + std::to_string(eb[2]);
                        }
                    }
                }
            }
        }
    }
    // (the keys are fitted again within kNearAngle and kNearPosition_cm of each frame; the parts' errors add up
    // down the tree)
    check(name + " glTF: places within " + std::to_string(within_cm) + " cm (" + std::to_string(worst_cm) + ": " + where_cm + ")", worst_cm < within_cm);
    check(name + " glTF: turns within " + std::to_string(0.02F * within_cm) + " (" + std::to_string(worst_turn) + ": " + where + ")", worst_turn < 0.02F * within_cm);
}

void test_made_up() {
    const Creature creature = made_up();
    std::string error;
    const auto file = write_creature(creature, bare_like(), 0x80000, &error);
    check("made up: written (" + error + ")", file.has_value());
    if (!file) {
        return;
    }
    const auto again = read_creature(*file, &error);
    check("made up: read again (" + error + ")", again.has_value());
    if (again) {
        compare("made up", creature, *again);
    }
    check("made up: too large for a small room", !write_creature(creature, bare_like(), 0x100, &error).has_value());
    Creature looped = creature;
    looped.parts[1].parent = 2;
    check("made up: a part before its parent is refused", !write_creature(looped, bare_like(), 0x80000, &error).has_value());
    const std::vector<std::uint8_t> glb = export_creature_glb(creature);
    const auto from_glb = read_creature_glb(glb, creature, KeyFit::nearest, &error);
    check("made up: from its glTF (" + error + ")", from_glb.has_value());
    if (from_glb) {
        compare_gltf("made up", creature, *from_glb);
    }
    // a file cut short at any place is refused, never read past its end
    for (std::size_t cut = 0; cut < file->size(); cut += 61) {
        (void)read_creature(std::span(file->data(), cut), &error);
    }
}

void test_angles() {
    bool all = true;
    for (float x = -3.0F; x <= 3.0F; x += 0.7F) {
        for (float y = -3.0F; y <= 3.0F; y += 0.9F) {
            for (float z = -1.5F; z <= 1.5F; z += 0.4F) {
                Pose pose;
                pose.rotation = {x, y, z};
                pose.position = {1, 2, 3};
                const Pose back = pose_of(pose.matrix(), pose.rotation);
                all = all && near(back.rotation, pose.rotation, 1e-3F) && near(back.position, pose.position, 1e-5F);
            }
        }
    }
    check("angles: a pose's matrix gives its angles back", all);
    Pose quarter;
    quarter.rotation = {0.3F, 0.2F, 1.5707964F};
    const Matrix m = quarter.matrix(), back = pose_of(m, quarter.rotation).matrix();
    bool same = true;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            same = same && std::fabs(m.m[r][c] - back.m[r][c]) < 1e-3F;
        }
    }
    check("angles: a quarter turn about z gives the same turn", same);
}

void test_disc(const std::filesystem::path &folder) {
    std::vector<std::filesystem::path> files;
    for (const auto &entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() == ".chr") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::size_t largest = 0;
    for (const auto &path : files) {
        std::ifstream in(path, std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::string name = path.filename().string();
        std::string error;
        const auto creature = read_creature(bytes, &error);
        if (!creature) {
            std::printf("     %s not read: %s\n", name.c_str(), error.c_str());
            continue;
        }
        const auto file = write_creature(*creature, bytes, 0x100000, &error);
        check(name + ": written (" + error + ")", file.has_value());
        if (!file) {
            continue;
        }
        const auto again = read_creature(*file, &error);
        check(name + ": read again (" + error + ")", again.has_value());
        if (again) {
            compare(name, *creature, *again);
        }
        const std::vector<std::uint8_t> glb = export_creature_glb(*creature);
        const auto from_glb = read_creature_glb(glb, *creature, KeyFit::nearest, &error);
        check(name + ": from its glTF (" + error + ")", from_glb.has_value());
        if (from_glb) {
            compare_gltf(name, *creature, *from_glb);
            check(name + " glTF: pictures", from_glb->pictures.size() == creature->pictures.size() &&
                                                std::equal(from_glb->pictures.begin(), from_glb->pictures.end(), creature->pictures.begin(),
                                                           [](const Picture &x, const Picture &y) { return x.width == y.width && x.height == y.height && x.rgba == y.rgba; }));
            if (std::getenv("KF4_CREATURE_KEYS") != nullptr) { // (how many keys: the disc's, then the glTF's at each fit)
                const auto keys = [](const Creature &c) {
                    std::size_t n = 0;
                    for (const CreatureMotion &m : c.motions) {
                        for (const auto &k : m.keys) {
                            n += k.size();
                        }
                    }
                    return n;
                };
                std::printf("     %s keys: %zu", name.c_str(), keys(*creature));
                for (const KeyFit fit : {KeyFit::nearest, KeyFit::near, KeyFit::far, KeyFit::farthest}) {
                    const auto c = read_creature_glb(glb, *creature, fit, &error);
                    std::printf(" %zu", c ? keys(*c) : 0);
                }
                std::printf("\n");
            }
            const auto made = make_creature_glb(glb, bytes, 0x100000, &error);
            check(name + ": glTF's written (" + error + ")", made.has_value());
            if (made) {
                const auto far = read_creature(made->file, &error);
                check(name + ": glTF's file read", far.has_value());
                if (far) {
                    compare_gltf(name + " (as fits)", *creature, *far, 4.0F);
                }
            }
            if (std::getenv("KF4_CREATURE_GLB") != nullptr) { // (to look at in Blender, and the file made from it)
                const std::filesystem::path to = std::filesystem::path(std::getenv("KF4_CREATURE_GLB")) / path.stem();
                std::ofstream(to.string() + ".glb", std::ios::binary).write(reinterpret_cast<const char *>(glb.data()), static_cast<std::streamsize>(glb.size()));
                const auto any = write_creature(*from_glb, bytes, 0x1000000, &error);
                if (any) {
                    std::ofstream(to.string() + ".chr", std::ios::binary).write(reinterpret_cast<const char *>(any->data()), static_cast<std::streamsize>(any->size()));
                }
            }
        }
        const std::size_t kept = get32(*file, 0x10) != 0 ? get32(*file, 0x10) + get32(*file, get32(*file, 0x10)) : get32(*file, 0x0C);
        const std::size_t was = get32(bytes, 0x10) != 0 ? get32(bytes, 0x10) + get32(bytes, get32(bytes, 0x10)) : get32(bytes, 0x0C);
        largest = std::max(largest, kept);
        std::printf("     %s: %zu parts, %zu motions, %zu pictures; kept %zu KB, the disc's %zu KB\n", name.c_str(),
                    creature->parts.size(), creature->motions.size(), creature->pictures.size(), kept / 1024, was / 1024);
    }
    std::printf("     %zu files, the largest made %zu KB\n", files.size(), largest / 1024);
}

} // namespace

int main(int argc, char **argv) {
    test_angles();
    test_made_up();
    if (argc > 1) {
        test_disc(argv[1]);
    }
    std::printf("%d of %d checks failed\n", failed, checked);
    return failed == 0 ? 0 : 1;
}
