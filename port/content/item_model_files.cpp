#include "item_model_files.hpp"

#include <array>
#include <cstdio>
#include <optional>

#include "asset_import.hpp"
#include "item_model.hpp"

namespace port::content {
namespace {

std::string file_name(const char *format, int number) {
    std::array<char, 40> name{};
    std::snprintf(name.data(), name.size(), format, number);
    return name.data();
}

map::ItemShape shape_of(int like) {
    constexpr int kFirstHelm = 250; // (the shields are the first of what is worn: item/item.h)
    const ParamTable table = table_of(like);
    return table == ParamTable::weapon                       ? map::ItemShape::weapon
           : table == ParamTable::worn && like < kFirstHelm ? map::ItemShape::shield
                                                           : map::ItemShape::thing;
}

} // namespace

std::string make_item_model_files(std::span<const std::uint8_t> glb, const ModelOfItem &model, const Archive &archive) {
    std::string wrong;
    const auto made = map::ItemModel::read(glb, shape_of(model.like), &wrong);
    if (!made) {
        return wrong;
    }
    Bytes lying;
    {
        const map::TexturedModel there = made->lying();
        lying = there.model;
        lying.insert(lying.end(), there.textures.begin(), there.textures.end());
    }
    bool all = archive.add(map::item_model_file(model.number), lying) &&
               archive.add(file_name("menu/select2/i%04d.mod", model.number), made->menu_picture());
    // where this one has none, its files are the other's: the game would show its own stand-in instead
    const auto add_or_copy = [&](const char *format, auto make) {
        const Bytes like = archive.read(file_name(format, model.like_number));
        if (!like.empty()) {
            const std::optional<Bytes> own = make(std::span<const std::uint8_t>(like));
            all = all && archive.add(file_name(format, model.number), own ? *own : like);
        }
    };
    if (table_of(model.like) != ParamTable::carried) {
        add_or_copy("menu/equip/i%04d.mod", [&](auto like) { return made->on_doll(like); });
        add_or_copy("item_arm/i%04d.arm", [&](auto like) { return made->held(like); });
    }
    return all ? "" : "the game's archive has no room for it";
}

} // namespace port::content
