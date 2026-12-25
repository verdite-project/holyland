// A creature (creature_file.hpp) as a binary glTF file, and back: what modders open in Blender or the map editor and
// what they give a creature of their own.
//
// How the file is:
//   - one skin; each of its joints is a part of the creature, in the order of the skin's joints, a joint after the joint
//     it hangs on (at most Creature::kMostParts). The first joint moves the creature through the world when its motions
//     move it (the game's root part); joints with none above them move with the creature only.
//   - its meshes are skinned to it. Each vertex goes with the joint that moves it most; a triangle whose corners are on
//     a joint and on the joint that one hangs on bends at that joint, as the game's do. Other triangles across joints
//     are kept whole on the joint of most of their corners.
//   - each animation is a motion, its name the motion's. Times are seconds, 30 game frames a second. A joint without
//     channels in an animation keeps its rest pose.
//   - nodes named "Point 00" to "Point 31" under a joint are the creature's points (where its attacks, shots and effects
//     come from), at that place on that joint.
//   - textures as in any glTF; up to four are kept whole (512 by 512 at most), more share four.
//   - a material's extras may say "shine": 0 to 3, which of the game's lights on metal and skin is drawn over it, or
//     -1 for none (BodySurface::shine); without it, the one most of the like's surfaces have.
// An exported creature has joints named "Part 00", "Part 01"..., animations "Motion 00"..., and its points.
//
// glTF's metres and y up; the game's centimetres and y down. No disc and no game state. Any thread.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "creature_file.hpp"

namespace port::map {

inline constexpr float kGameFramesASecond = 30;

std::vector<std::uint8_t> export_creature_glb(const Creature &creature);

// How near a creature's motions' keys keep its parts to the file's animations. Nearer takes more keys: a big creature
// with many motions may only fit in the game's room further.
enum class KeyFit { nearest, near, far, farthest };

// A creature from a file such as the above. `like`: the creature whose motions it has when the file has no animations
// (then its skin must have like's parts, in like's order) and whose slots 2 and 3 it keeps when it has like's parts.
// nullopt with *error: what is wrong, for the person who made it.
std::optional<Creature> read_creature_glb(std::span<const std::uint8_t> glb, const Creature &like, KeyFit fit, std::string *error);

// The same made into the game's file (write_creature), its keys as near as fit in `room`
struct MadeCreature {
    Creature creature;
    std::vector<std::uint8_t> file;
};
std::optional<MadeCreature> make_creature_glb(std::span<const std::uint8_t> glb, std::span<const std::uint8_t> like_file,
                                              std::size_t room, std::string *error);

} // namespace port::map
