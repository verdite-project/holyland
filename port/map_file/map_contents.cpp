#include "map_contents.hpp"

#include <algorithm>
#include <functional>

#include "little_endian.hpp"

namespace port::map {
namespace {

// ---- The header (decomp: MapSlotUnk08) -----------------------------------------------------------------------------
constexpr std::size_t kFileSizeAt = 0x00;
constexpr std::size_t kRoomModelsAt = 0x04, kRoomCollisionAt = 0x08, kPlainModelsAt = 0x0C, kJointedModelsAt = 0x10,
                      kObjectCollisionAt = 0x14, kMotionsAt = 0x18, kItemModelsAt = 0x20, kTexturesAt = 0x24,
                      kSoundBankAt = 0x28, kScriptAt = 0x4C;
constexpr std::size_t kRoomModelCountAt = 0x2C, kRoomCollisionCountAt = 0x2E, kPlainModelCountAt = 0x30,
                      kJointedModelCountAt = 0x32, kObjectCollisionCountAt = 0x34, kMotionCountAt = 0x36,
                      kItemModelCountAt = 0x3A, kRoomCountAt = 0x3C, kFlagBlockCountAt = 0x3E, kObjectCountAt = 0x40,
                      kEnemyCountAt = 0x42, kItemCountAt = 0x44;

constexpr std::size_t kQword = 16, kRoom = 0x80, kFlagBlock = 0x40, kObject = 0x80, kEnemy = 0x60, kItem = 0x40;
constexpr std::size_t kItemKindsSize = 0x40;
// the sound bank's own two offsets from the start of the file
constexpr std::array<std::size_t, 2> kSoundBankOffsets = {0x04, 0x0C};

// Takes parts off a file one after the other; once one does not fit, all that follow are empty and good() is false
class Reader {
public:
    explicit Reader(Bytes file) : file_(file) {}

    bool good() const { return good_; }
    void seek(std::size_t at) { at_ = at; }

    Blob take(std::size_t size) {
        if (!good_ || at_ > file_.size() || size > file_.size() - at_) {
            good_ = false;
            return {};
        }
        const Bytes part = file_.subspan(at_, size);
        at_ += size;
        return {part.begin(), part.end()};
    }
    // A part that starts with its own size, `size_at` bytes in
    Blob take_sized(std::size_t size_at = 0) {
        const std::size_t size = good_ && at_ <= file_.size() && file_.size() - at_ >= size_at + 4
                                     ? get32(file_, at_ + size_at) : 0;
        good_ = good_ && size >= size_at + 4;
        return take(size);
    }
    TexturedModel take_textured() {
        Blob model = take_sized();
        return {std::move(model), take_sized()};
    }

private:
    Bytes file_;
    std::size_t at_ = 0;
    bool good_ = true;
};

std::size_t motion_file_size(Bytes file, std::size_t at) {
    const std::size_t motions = at <= file.size() && file.size() - at >= kQword ? get32(file, at + 4) : 0;
    if (motions > (file.size() - std::min(at, file.size())) / kQword) {
        return 0;
    }
    std::size_t size = kQword + motions * kQword;
    for (std::size_t i = 0; i < motions; i++) {
        if (at + size + 4 > file.size() || get32(file, at + size) == 0) {
            return 0;
        }
        size += get32(file, at + size);
        if (size > file.size()) {
            return 0;
        }
    }
    return size;
}

void append(Blob &out, Bytes bytes) { out.insert(out.end(), bytes.begin(), bytes.end()); }

void append(Blob &out, const TexturedModel &model) {
    append(out, Bytes(model.model));
    append(out, Bytes(model.textures));
}

} // namespace

MapContents::MapContents() : header(kHeaderSize), settings(kSettingsSize), links(kLinksSize), item_tables(kItemTablesSize) {
    std::fill_n(item_tables.begin(), kItemKindsSize, std::uint8_t{0xFF}); // no item model
}

std::optional<MapContents> MapContents::read(Bytes file, std::string *error) {
    const auto fail = [error](const char *what) {
        if (error != nullptr) {
            *error = what;
        }
        return std::nullopt;
    };
    if (file.size() < kHeaderSize + kSettingsSize) {
        return fail("too short for a map");
    }
    MapContents map;
    Reader in(file);
    const auto many = [&](auto &parts, std::size_t offset_at, std::size_t count_at, auto take) {
        const std::size_t count = get16(file, count_at);
        in.seek(get32(file, offset_at));
        for (std::size_t i = 0; i < count && in.good(); i++) {
            parts.push_back(take());
        }
    };
    const auto mesh = [&] { return in.take_sized(0x14); };
    const auto textured = [&] { return in.take_textured(); };

    map.header = in.take(kHeaderSize);
    map.settings = in.take(kSettingsSize);
    map.rooms = in.take(get16(file, kRoomCountAt) * kRoom);
    map.flag_blocks = in.take(get16(file, kFlagBlockCountAt) * kFlagBlock);
    map.links = in.take(kLinksSize);
    map.objects = in.take(get16(file, kObjectCountAt) * kObject);
    map.enemies = in.take(get16(file, kEnemyCountAt) * kEnemy);
    map.items = in.take(get16(file, kItemCountAt) * kItem);
    map.item_tables = in.take(kItemTablesSize);
    many(map.room_models, kRoomModelsAt, kRoomModelCountAt, [&] { return in.take_sized(); });
    many(map.room_collision, kRoomCollisionAt, kRoomCollisionCountAt, mesh);
    many(map.plain_models, kPlainModelsAt, kPlainModelCountAt, textured);
    many(map.jointed_models, kJointedModelsAt, kJointedModelCountAt, textured);
    many(map.object_collision, kObjectCollisionAt, kObjectCollisionCountAt, mesh);
    std::size_t motion_at = get32(file, kMotionsAt);
    many(map.motions, kMotionsAt, kMotionCountAt, [&] {
        const std::size_t size = motion_file_size(file, motion_at);
        motion_at += size;
        return size != 0 ? in.take(size) : in.take(file.size() + 1);
    });
    many(map.item_models, kItemModelsAt, kItemModelCountAt, textured);
    const std::size_t script = get32(file, kScriptAt), textures = get32(file, kTexturesAt),
                      sounds = get32(file, kSoundBankAt), size = get32(file, kFileSizeAt);
    if (!in.good() || script > textures || textures > sounds || sounds + kQword > size || size > file.size()) {
        return fail("its parts do not fit the file");
    }
    in.seek(script);
    map.script = in.take(textures - script);
    for (Blob &packet : map.texture_packets) {
        const Blob head = in.take(kQword);
        packet = in.take(in.good() ? get16(head, 0) * kQword : 0);
    }
    in.seek(sounds);
    map.sound_bank = in.take(size - sounds);
    if (!in.good()) {
        return fail("its textures or sounds do not fit the file");
    }
    for (const std::size_t at : kSoundBankOffsets) {
        put32(map.sound_bank, at, get32(map.sound_bank, at) - static_cast<std::uint32_t>(sounds));
    }
    return map;
}

Blob MapContents::write() const {
    Blob out = header;
    append(out, settings);
    for (const Blob *list : {&rooms, &flag_blocks, &links, &objects, &enemies, &items, &item_tables}) {
        append(out, *list);
    }
    const auto here = [&out](std::size_t offset_at) { put32(out, offset_at, static_cast<std::uint32_t>(out.size())); };
    const auto count = [&out](std::size_t at, std::size_t n) { put16(out, at, static_cast<std::uint16_t>(n)); };
    const auto many = [&](const auto &parts, std::size_t offset_at, std::size_t count_at) {
        put32(out, offset_at, parts.empty() ? 0 : static_cast<std::uint32_t>(out.size()));
        count(count_at, parts.size());
        for (const auto &part : parts) {
            append(out, part);
        }
    };
    count(kRoomCountAt, rooms.size() / kRoom);
    count(kFlagBlockCountAt, flag_blocks.size() / kFlagBlock);
    count(kObjectCountAt, objects.size() / kObject);
    count(kEnemyCountAt, enemies.size() / kEnemy);
    count(kItemCountAt, items.size() / kItem);
    many(room_models, kRoomModelsAt, kRoomModelCountAt);
    many(room_collision, kRoomCollisionAt, kRoomCollisionCountAt);
    many(plain_models, kPlainModelsAt, kPlainModelCountAt);
    many(jointed_models, kJointedModelsAt, kJointedModelCountAt);
    many(object_collision, kObjectCollisionAt, kObjectCollisionCountAt);
    many(motions, kMotionsAt, kMotionCountAt);
    many(item_models, kItemModelsAt, kItemModelCountAt);
    here(kScriptAt);
    append(out, script);
    here(kTexturesAt);
    for (const Blob &packet : texture_packets) {
        out.resize(out.size() + kQword);
        put16(out, out.size() - kQword, static_cast<std::uint16_t>(packet.size() / kQword));
        append(out, packet);
    }
    here(kSoundBankAt);
    const std::size_t sounds = out.size();
    append(out, sound_bank);
    for (const std::size_t at : kSoundBankOffsets) {
        if (sound_bank.size() >= at + 4) {
            put32(out, sounds + at, get32(sound_bank, at) + static_cast<std::uint32_t>(sounds));
        }
    }
    here(kFileSizeAt);
    return out;
}

} // namespace port::map
