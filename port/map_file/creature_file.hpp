// A creature's file (chr/cNNNN.chr) taken apart and made again: its body of jointed parts, its 32 points, its motions
// and its pictures. The sound bank and the pool block's posed model are another file's, kept as they are.
//
// The file (decomp: EntityPoolData, entity_pool.c): words at 0x04 the model (ModelFile), 0x08 the motions (MotionFile),
// 0x0C the textures (a chunk table), 0x10 a posed model or 0, 0x14 and 0x18 the sound bank. Positions in the game's units
// (centimetres, y down), each part's in its own space. No disc and no game state: bytes in, bytes out. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_contents.hpp"
#include "map_models.hpp"
#include "map_textures.hpp"
#include "part_pose.hpp"

namespace port::map {

// A part moves with its parent (the motions' tree); the first part has none. Its vertices "on the parent" move with its
// seam part instead (ModelFilePart's own word for it), which is mostly the parent.
struct CreaturePart {
    int parent = -1, seam = -1;
};

// A point the game's code finds by number (BoneAnchor): where an attack hits from, a shot leaves, an effect shows
struct CreaturePoint {
    int part = -1; // -1: none, the creature's own place
    Vec3 offset{};
};

// A vertex of the body: in its part's space, moved by the part or by the part's parent (the block's vertex set)
struct BodyVertex {
    Vertex vertex;
    bool on_parent = false;
};

// Triangles of one part with one picture and one shine. Every surface is drawn blended with its vertices' alpha, as the
// disc's are.
struct BodySurface {
    int part = 0;
    int picture = -1; // of Creature::pictures, -1 none
    // Which of the game's four lights on the surface (pictures it keeps in the GS's memory, 0x3C40 to 0x3D00, drawn over
    // the surface's in the second context), 0 to kShines - 1; -1 none
    int shine = -1;
    static constexpr int kShines = 4;
    std::vector<BodyVertex> vertices;
    std::vector<std::uint32_t> triangles;
};

// A part's key of a motion (MotionKey): its pose from `frame` on, and the curve to the next key over `length` frames
struct MotionKeyPose {
    std::uint16_t frame = 0, length = 0;
    Pose pose;
    Vec3 position_in{}, position_out{}, rotation_in{}, rotation_out{}; // tangents, a key's length long
};

struct CreatureMotion {
    std::string name;
    std::uint16_t frame_count = 0;
    std::vector<std::vector<MotionKeyPose>> keys;  // a list for each part; a part with none keeps its pose
    std::vector<std::uint8_t> part_flags;           // for each part (ModelPartLevels.part_flags)
};

struct Creature {
    static constexpr std::size_t kPoints = 32, kMostMotions = 32;
    static constexpr std::size_t kMostParts = 62; // what an entity's work area (0x2200 bytes) has room for

    std::vector<CreaturePart> parts;
    std::array<CreaturePoint, kPoints> points{};
    std::vector<BodySurface> surfaces;
    // Written on up to four sheets of 8 bits a pixel and their own colours (256 at most: more are made fewer), from 128
    // wide; when they are more than the game's room, the largest is halved until they fit. (The disc has one at 4 bits
    // a pixel, c0137's: that one is halved when made again.)
    std::vector<Picture> pictures;
    std::vector<CreatureMotion> motions;
    std::array<std::uint8_t, 3> slot_parts{}; // the parts given slots 1 to 3 (ModelFilePart.slot), 0xFF none

    // Each part's pose at frame `frame` of motion `motion`, in its parent's space; the game's curves. The motion's
    // first keys when it is past its end. A part without keys in it (the game leaves it as it was) as the first
    // motion starts.
    std::vector<Pose> poses(std::size_t motion, float frame) const;
    // Each part's place in the creature's space, from poses()
    std::vector<Matrix> places(const std::vector<Pose> &poses) const;
};

// nullopt with *error: what is wrong with the file
std::optional<Creature> read_creature(std::span<const std::uint8_t> chr, std::string *error);

// The game's file of a creature: its own body, points, motions and pictures, and `like`'s sound and posed model.
// nullopt with *error: it will not fit in the game's room (0x80000 bytes; 0x100000 for a kind of two blocks) or has
// too many parts, motions or pictures for the game.
std::optional<std::vector<std::uint8_t>> write_creature(const Creature &creature, std::span<const std::uint8_t> like,
                                                        std::size_t room, std::string *error);

} // namespace port::map
