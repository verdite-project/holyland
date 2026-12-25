// An item's model, from one glTF file, as each of the models the game has of an item. glTF's metres, y up.
//
// How the file is to be:
//   a weapon   as it is held: the hand at the origin, the blade along +Z, its back up (+Y). Nodes without a mesh may say
//              otherwise: "Grip" where the hand is, "EdgeStart" and "EdgeEnd" the ends of what cuts; the model is then
//              turned so that they lie along +Z. Without them the blade is from the hand to the far end.
//   the rest   as it stands, its front to +Z.
// Nodes named as one of the views ("Lying", "Menu", "Doll") with meshes of their own or in their children are shown there
// instead of the others.
//
// No disc and no game state: what is the disc's (a weapon's bones and motions, a doll's pose) comes in. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "map_contents.hpp"

namespace port::map {

// What the model is of: how it is turned when it lies and in the menu
enum class ItemShape { thing, weapon, shield };

class ItemModel {
public:
    // nullopt with *error: what is wrong, for the person who made it
    static std::optional<ItemModel> read(std::span<const std::uint8_t> glb, ItemShape shape, std::string *error);
    ItemModel(ItemModel &&) noexcept;
    ItemModel &operator=(ItemModel &&) noexcept;
    ~ItemModel();

    TexturedModel lying() const;    // on the ground, in a map's file
    Blob menu_picture() const;      // menu/select2/iNNNN.mod
    // item_arm/iNNNN.arm, with the bones and motions of another weapon's. nullopt: that one is no single piece (a bow)
    std::optional<Blob> held(std::span<const std::uint8_t> like) const;
    // menu/equip/iNNNN.mod, where another item's is on the doll; nullopt: that one is damaged
    std::optional<Blob> on_doll(std::span<const std::uint8_t> like) const;

private:
    struct Parts;
    explicit ItemModel(std::unique_ptr<Parts> parts);
    std::unique_ptr<Parts> parts_;
};

// The most triangles of a view (the disc's have up to 900, most about 450)
inline constexpr std::size_t kItemTriangles = 1500;

} // namespace port::map
