#include "creature_body_files.hpp"

#include <array>
#include <cstdio>

#include "creature_gltf.hpp"

namespace port::content {

std::string creature_file_name(int number) {
    std::array<char, 24> name{};
    std::snprintf(name.data(), name.size(), "chr/c%04d.chr", number);
    return name.data();
}

std::string make_creature_file(std::span<const std::uint8_t> glb, const BodyOfCreature &body, const Archive &archive,
                               std::vector<std::string> *motions) {
    const Bytes like_file = archive.read(creature_file_name(body.like_file));
    std::string wrong;
    const auto made = map::make_creature_glb(glb, like_file, body.room, &wrong);
    if (!made) {
        return wrong;
    }
    if (!archive.add(creature_file_name(body.number), made->file)) {
        return "the game's archive has no room for it";
    }
    motions->clear();
    for (const map::CreatureMotion &motion : made->creature.motions) {
        motions->push_back(motion.name);
    }
    return "";
}

} // namespace port::content
