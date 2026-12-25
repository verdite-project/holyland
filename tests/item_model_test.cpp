// An item's model from glTF (port/map_file/item_model.hpp): the files made up here, as are the other weapon's and
// doll's the model is put into. No game data.
#include "item_model.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
#include <string>
#include <vector>

#include "little_endian.hpp"

namespace {

using namespace port::map;

int failed, checked;

void check(const std::string &what, bool ok) {
    checked++;
    failed += ok ? 0 : 1;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

// ---- A .glb made here: boxes with a colour each, and nodes without meshes for the markers ------------------------------
using V3 = std::array<float, 3>;

struct Node {
    std::string name;
    V3 low{}, high{};    // a box from low to high; none when equal
    V3 colour = {1, 1, 1};
    std::vector<Node> children;
    V3 at{};             // the node's translation
    int boxes_across = 1; // so many boxes side by side, for many triangles
    int loose = 0;        // or so many triangles, none with a point of another's
};

Node box(std::string name, V3 low, V3 high, V3 colour = {1, 1, 1}) {
    Node out;
    out.name = std::move(name);
    out.low = low;
    out.high = high;
    out.colour = colour;
    return out;
}

Node marker(std::string name, V3 at) {
    Node out;
    out.name = std::move(name);
    out.at = at;
    return out;
}

Node group(std::string name, std::vector<Node> children) {
    Node out;
    out.name = std::move(name);
    out.children = std::move(children);
    return out;
}

class Glb {
public:
    explicit Glb(const std::vector<Node> &nodes) {
        std::string roots;
        for (const Node &node : nodes) {
            roots += (roots.empty() ? "" : ",") + std::to_string(add(node));
        }
        json_ = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[)" + roots + "]}],\"nodes\":[" + nodes_ + "],\"meshes\":[" +
                meshes_ + "],\"materials\":[" + materials_ + "],\"accessors\":[" + accessors_ + "],\"bufferViews\":[" + views_ +
                "],\"buffers\":[{\"byteLength\":" + std::to_string(bin_.size()) + "}]}";
        meshes_.empty() ? void(json_.replace(json_.find(",\"meshes\":[]"), 12, "")) : void();
    }

    std::vector<std::uint8_t> bytes() const {
        std::string json = json_;
        json.resize((json.size() + 3) / 4 * 4, ' ');
        std::vector<std::uint8_t> out(12);
        const auto chunk = [&out](const void *data, std::size_t size, std::uint32_t kind) {
            const std::size_t at = out.size();
            out.resize(at + 8 + size);
            put32(out, at, static_cast<std::uint32_t>(size));
            put32(out, at + 4, kind);
            if (size != 0) { // (an empty chunk's data may be no pointer at all)
                std::memcpy(out.data() + at + 8, data, size);
            }
        };
        chunk(json.data(), json.size(), 0x4E4F534A);
        chunk(bin_.data(), bin_.size(), 0x004E4942);
        put32(out, 0, 0x46546C67);
        put32(out, 4, 2);
        put32(out, 8, static_cast<std::uint32_t>(out.size()));
        return out;
    }

private:
    int add(const Node &node) {
        std::string children;
        for (const Node &child : node.children) {
            children += (children.empty() ? "" : ",") + std::to_string(add(child));
        }
        std::string text = "{\"name\":\"" + node.name + "\",\"translation\":[" + std::to_string(node.at[0]) + "," +
                           std::to_string(node.at[1]) + "," + std::to_string(node.at[2]) + "]";
        if (node.low != node.high) {
            text += ",\"mesh\":" + std::to_string(mesh(node));
        }
        if (!children.empty()) {
            text += ",\"children\":[" + children + "]";
        }
        nodes_ += (nodes_.empty() ? "" : ",") + text + "}";
        return node_count_++;
    }

    int mesh(const Node &node) {
        std::vector<float> points, normals;
        std::vector<std::uint32_t> indices;
        const float step = (node.high[0] - node.low[0]) / static_cast<float>(node.boxes_across);
        for (int t = 0; t < node.loose; t++) {
            const float x = node.low[0] + step * static_cast<float>(t) / static_cast<float>(node.loose);
            for (const V3 &p : {V3{x, node.low[1], node.low[2]}, V3{x + 0.001F, node.high[1], node.low[2]}, V3{x, node.low[1], node.high[2]}}) {
                points.insert(points.end(), p.begin(), p.end());
                normals.insert(normals.end(), {0, 1, 0});
                indices.push_back(static_cast<std::uint32_t>(indices.size()));
            }
        }
        for (int b = 0; b < node.boxes_across && node.loose == 0; b++) {
            const V3 low = {node.low[0] + step * static_cast<float>(b), node.low[1], node.low[2]};
            const V3 high = {low[0] + step, node.high[1], node.high[2]};
            for (int axis = 0; axis < 3; axis++) {
                for (int side = 0; side < 2; side++) {
                    const int a = (axis + 1) % 3, c = (axis + 2) % 3;
                    const auto first = static_cast<std::uint32_t>(points.size() / 3);
                    for (const auto &[u, v] : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 1}}) {
                        V3 p{};
                        p[axis] = side ? high[axis] : low[axis];
                        p[a] = u ? high[a] : low[a];
                        p[c] = v ? high[c] : low[c];
                        V3 n{};
                        n[axis] = side ? 1.0F : -1.0F;
                        points.insert(points.end(), p.begin(), p.end());
                        normals.insert(normals.end(), n.begin(), n.end());
                    }
                    const std::array<std::uint32_t, 6> front = {0, 1, 2, 0, 2, 3}, back = {0, 2, 1, 0, 3, 2};
                    for (const std::uint32_t i : side ? front : back) {
                        indices.push_back(first + i);
                    }
                }
            }
        }
        const int position = accessor(points, "VEC3", 5126, static_cast<int>(points.size() / 3), true);
        const int normal = accessor(normals, "VEC3", 5126, static_cast<int>(normals.size() / 3), false);
        const int index = accessor(indices, "SCALAR", 5125, static_cast<int>(indices.size()), false);
        materials_ += std::string(materials_.empty() ? "" : ",") + "{\"pbrMetallicRoughness\":{\"baseColorFactor\":[" +
                      std::to_string(node.colour[0]) + "," + std::to_string(node.colour[1]) + "," + std::to_string(node.colour[2]) + ",1]}}";
        meshes_ += std::string(meshes_.empty() ? "" : ",") + "{\"primitives\":[{\"attributes\":{\"POSITION\":" + std::to_string(position) +
                   ",\"NORMAL\":" + std::to_string(normal) + "},\"indices\":" + std::to_string(index) + ",\"material\":" +
                   std::to_string(mesh_count_) + "}]}";
        return mesh_count_++;
    }

    template <typename T>
    int accessor(const std::vector<T> &values, const char *type, int component, int count, bool bounds) {
        const std::size_t at = bin_.size();
        bin_.resize(at + values.size() * sizeof(T));
        std::memcpy(bin_.data() + at, values.data(), values.size() * sizeof(T));
        views_ += std::string(views_.empty() ? "" : ",") + "{\"buffer\":0,\"byteOffset\":" + std::to_string(at) +
                  ",\"byteLength\":" + std::to_string(values.size() * sizeof(T)) + "}";
        std::string text = "{\"bufferView\":" + std::to_string(view_count_++) + ",\"componentType\":" + std::to_string(component) +
                           ",\"count\":" + std::to_string(count) + ",\"type\":\"" + type + "\"";
        if constexpr (std::is_same_v<T, float>) {
            if (bounds) {
                V3 low = {1e9F, 1e9F, 1e9F}, high = {-1e9F, -1e9F, -1e9F};
                for (std::size_t i = 0; i < values.size(); i++) {
                    low[i % 3] = std::min(low[i % 3], values[i]);
                    high[i % 3] = std::max(high[i % 3], values[i]);
                }
                text += ",\"min\":[" + std::to_string(low[0]) + "," + std::to_string(low[1]) + "," + std::to_string(low[2]) +
                        "],\"max\":[" + std::to_string(high[0]) + "," + std::to_string(high[1]) + "," + std::to_string(high[2]) + "]";
            }
        }
        accessors_ += std::string(accessors_.empty() ? "" : ",") + text + "}";
        return accessor_count_++;
    }

    std::string json_, nodes_, meshes_, materials_, accessors_, views_;
    std::vector<std::uint8_t> bin_;
    int node_count_ = 0, mesh_count_ = 0, accessor_count_ = 0, view_count_ = 0;
};

// A sword standing up, its edge marked, the hand a little up from the end of the handle
std::vector<Node> sword(V3 move = {}) {
    const auto at = [&](V3 p) { return V3{p[0] + move[0], p[1] + move[1], p[2] + move[2]}; };
    return {box("Blade", at({-0.03F, 0.12F, -0.006F}), at({0.03F, 1.0F, 0.006F}), {0.7F, 0.7F, 0.8F}),
            box("Handle", at({-0.02F, -0.15F, -0.02F}), at({0.02F, 0.12F, 0.02F}), {0.4F, 0.2F, 0.1F}), marker("Grip", at({0, 0, 0})),
            marker("EdgeStart", at({0, 0.12F, 0})), marker("EdgeEnd", at({0, 1.0F, 0}))};
}

std::optional<ItemModel> read(const std::vector<Node> &nodes, ItemShape shape, std::string *error = nullptr) {
    return ItemModel::read(Glb(nodes).bytes(), shape, error);
}

// ---- The other weapon's .arm: a texture, a model of six parts (the blade's is the fifth, the last three points), a motion
Blob other_weapon() {
    constexpr std::size_t kParts = 6, kPartsAt = 0x210, kHead = 0x40;
    Blob model(kPartsAt + kParts * 0x10);
    put16(model, 4, kParts);
    for (std::size_t i = 0; i < kParts; i++) {
        put32(model, kPartsAt + i * 0x10, static_cast<std::uint32_t>(model.size()));
        put16(model, kPartsAt + i * 0x10 + 4, 1);
        const std::size_t at = model.size();
        model.resize(at + 0x40);
        put16(model, at, 3); // one block of four quadwords
        model[at + 0x20] = static_cast<std::uint8_t>(0xA0 + i);
    }
    put32(model, 0, static_cast<std::uint32_t>(model.size()));
    const Blob texture(0x100, 1), motion(0x80, 2);
    Blob out(kHead);
    const auto part = [&out](std::size_t size_at, std::size_t offset_at, const Blob &bytes) {
        put32(out, size_at, static_cast<std::uint32_t>(bytes.size()));
        put32(out, offset_at, static_cast<std::uint32_t>(out.size()));
        out.insert(out.end(), bytes.begin(), bytes.end());
    };
    part(0x00, 0x14, texture);
    part(0x04, 0x18, model);
    part(0x08, 0x1C, motion);
    return out;
}

float bone(const Blob &model, std::size_t bone, std::size_t axis) {
    return get_float(model, 0x10 + bone * 0x10 + axis * 4);
}

// ---- The tests -------------------------------------------------------------------------------------------------------
void a_weapon() {
    std::string error;
    const auto made = read(sword(), ItemShape::weapon, &error);
    check("a sword reads: " + error, made.has_value());
    if (!made) {
        return;
    }
    const TexturedModel lying = made->lying();
    check("lying: a model and its texture (256 x 128, 256 colours)", lying.model.size() > 0x100 && lying.textures.size() == 0x8520 &&
                                                                        get32(lying.model, 0) == lying.model.size());
    const Blob picture = made->menu_picture();
    check("its menu picture: a square and 256 x 128 pixels", picture.size() > 256 * 128 * 4 && get32(picture, 0) + get32(picture, 8) <= picture.size());

    const Blob like = other_weapon();
    const auto held = made->held(like);
    check("in the hand, in the other's bones", held.has_value());
    if (!held) {
        return;
    }
    const std::size_t model_at = get32(*held, 0x18), motion_at = get32(*held, 0x1C);
    const Blob model(held->begin() + static_cast<std::ptrdiff_t>(model_at), held->begin() + static_cast<std::ptrdiff_t>(model_at + get32(*held, 4)));
    check("the other's motion, as it was", get32(*held, 8) == 0x80 && (*held)[motion_at] == 2 && (*held)[motion_at + 0x7F] == 2);
    check("its texture table", get32(*held, 0) == 0x8520);
    check("the parts but the blade's and the last have nothing", get16(model, 0x210 + 0 * 0x10 + 4) == 0 && get16(model, 0x210 + 3 * 0x10 + 4) == 0 &&
                                                                     get16(model, 0x210 + 4 * 0x10 + 4) > 0);
    const std::size_t last = get32(model, 0x210 + 5 * 0x10);
    check("the last part's three points as the other's", get16(model, 0x210 + 5 * 0x10 + 4) == 1 && model[last + 0x20] == 0xA5);
    // the edge from 12 cm to 1 m from the hand, along -z, in centimetres
    check("what cuts: from the edge's start to its end", std::abs(bone(model, 0, 2) + 12) < 0.5F && std::abs(bone(model, 1, 2) + 100) < 0.5F &&
                                                             std::abs(bone(model, 0, 0)) < 0.5F && std::abs(bone(model, 1, 1)) < 0.5F);
    check("the streak goes past the tip", bone(model, 31, 2) < bone(model, 1, 2) && model[0x10 + 31 * 0x10 + 12] == 4);

    const auto moved = read(sword({0.3F, -0.2F, 0.1F}), ItemShape::weapon);
    const auto held_moved = moved ? moved->held(like) : std::nullopt;
    const auto same_bones = [&](const Blob &other) {
        const Blob there(other.begin() + get32(other, 0x18), other.begin() + get32(other, 0x18) + get32(other, 4));
        for (const std::size_t b : {0, 1, 30, 31}) {
            for (std::size_t axis = 0; axis < 3; axis++) {
                if (std::abs(bone(there, b, axis) - bone(model, b, axis)) > 0.01F) {
                    return false;
                }
            }
        }
        return true;
    };
    check("the hand is where Grip is, wherever it is in the file", held_moved && same_bones(*held_moved));

    check("a thing is held by no one", !read(sword(), ItemShape::thing)->held(like));
    check("nor in another's model that is too short", !made->held(Blob(like.begin(), like.begin() + 0x100)));
    Blob no_blade = like;
    put16(no_blade, get32(like, 0x18) + 0x210 + 4 * 0x10 + 4, 0);
    check("nor in one whose blade part is empty (a bow)", !made->held(no_blade));
}

void views() {
    std::vector<Node> nodes = sword();
    const auto plain = read(nodes, ItemShape::weapon);
    nodes.push_back(group("Lying", {box("Flat", {-0.2F, 0, -0.2F}, {0.2F, 0.01F, 0.2F})}));
    nodes.push_back(group("Menu", {box("Card", {-0.1F, -0.1F, 0}, {0.1F, 0.1F, 0.01F}, {1, 0, 0})}));
    const auto viewed = read(nodes, ItemShape::weapon);
    check("a file with views reads", plain && viewed);
    if (!plain || !viewed) {
        return;
    }
    check("its own model lying", viewed->lying().model != plain->lying().model);
    check("its own menu picture", viewed->menu_picture() != plain->menu_picture());
    const Blob like = other_weapon();
    const auto a = plain->held(like), b = viewed->held(like);
    const auto model = [](const Blob &arm) { return Blob(arm.begin() + get32(arm, 0x18), arm.begin() + get32(arm, 0x18) + get32(arm, 4)); };
    check("not in the hand", a && b && model(*a) == model(*b));
}

void on_the_doll() {
    Blob like(0x200);
    for (std::size_t i = 0; i < 0x30; i++) {
        like[0x20 + i] = static_cast<std::uint8_t>(i + 1);
    }
    const auto shield = read({box("Front", {-0.22F, -0.28F, -0.02F}, {0.22F, 0.28F, 0.02F}, {0, 0, 1})}, ItemShape::shield);
    const auto doll = shield ? shield->on_doll(like) : std::nullopt;
    check("a shield on the doll", doll.has_value());
    check("where the other's was", doll && std::memcmp(doll->data() + 0x20, like.data() + 0x20, 0x30) == 0);
    check("not on a doll that is damaged", shield && !shield->on_doll(Blob(0x30)));
    const auto thing = read({box("Lamp", {-0.1F, 0, -0.1F}, {0.1F, 0.3F, 0.1F})}, ItemShape::thing);
    check("a thing has none of its own", thing && !thing->on_doll(like));
    const auto hat = read({group("Doll", {box("Hat", {-0.1F, 0, -0.1F}, {0.1F, 0.2F, 0.1F})}), box("Hat", {-0.1F, 0, -0.1F}, {0.1F, 0.2F, 0.1F})},
                          ItemShape::thing);
    check("unless it says how it is worn", hat && hat->on_doll(like));
    Node many = box("Many", {-0.5F, 0, 0}, {0.5F, 0.1F, 0.1F});
    many.loose = 500; // 1,500 points
    const auto big = read({many}, ItemShape::shield);
    check("one with more points than the menu has room for is not on the doll", big && !big->on_doll(like));
}

bool refused(const std::vector<std::uint8_t> &glb, const char *about) {
    std::string error;
    const bool right = !ItemModel::read(glb, ItemShape::thing, &error) && error.find(about) != std::string::npos;
    if (!right) {
        std::printf("     said: %s\n", error.c_str());
    }
    return right;
}

void refusals() {
    check("no meshes", refused(Glb({marker("Grip", {})}).bytes(), "no mesh"));
    check("only views of it", refused(Glb({group("Lying", {box("Flat", {0, 0, 0}, {1, 1, 1})})}).bytes(), "no mesh"));
    check("over ten metres", refused(Glb({box("Tower", {0, 0, 0}, {1, 20, 1})}).bytes(), "metre"));
    Node many = box("Many", {0, 0, 0}, {1, 1, 1});
    many.boxes_across = 130; // 1,560 triangles
    check("too many triangles", refused(Glb({many}).bytes(), "triangles"));
    std::vector<Node> colours;
    for (int i = 0; i < 40; i++) {
        colours.push_back(box("Box" + std::to_string(i), {0, 0, 0}, {0.1F, 0.1F, 0.1F}, {static_cast<float>(i) / 40, 0.5F, 0.2F}));
    }
    check("more than 32 colours and textures", refused(Glb(colours).bytes(), "textures and colours"));
    check("not glTF", refused({1, 2, 3, 4}, ""));

    const std::vector<std::uint8_t> glb = Glb(sword()).bytes();
    int read_cut = 0;
    for (std::size_t size = 0; size < glb.size(); size += 3) {
        read_cut += ItemModel::read(std::span(glb).first(size), ItemShape::weapon, nullptr).has_value();
    }
    check("a file cut short is refused", read_cut == 0);
    for (std::size_t at = 0; at < glb.size(); at += 3) {
        std::vector<std::uint8_t> damaged = glb;
        damaged[at] ^= 0x5A;
        if (const auto made = ItemModel::read(damaged, ItemShape::weapon, nullptr)) {
            (void)made->lying();
            (void)made->menu_picture();
            (void)made->held(other_weapon());
        }
    }
    check("damaged files are read without harm", true);
}

} // namespace

int main() {
    a_weapon();
    views();
    on_the_doll();
    refusals();
    std::printf("%d of %d checks failed\n", failed, checked);
    return failed != 0;
}
