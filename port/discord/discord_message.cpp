#include "discord_message.hpp"

#include <algorithm>
#include <memory>
#include <tuple>

#include "cJSON.h"

namespace port::discord {

namespace {

struct JsonDelete {
    void operator()(cJSON *json) const { cJSON_Delete(json); }
};
using Json = std::unique_ptr<cJSON, JsonDelete>;

constexpr const char *kDot = " \xC2\xB7 "; // " · "

std::string printed(const Json &json) {
    std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_PrintUnformatted(json.get()), cJSON_free);
    return text ? text.get() : "";
}

void put_u32(std::string &out, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
        out += char(value >> shift & 0xFF);
}

std::uint32_t get_u32(std::string_view bytes) {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; i++)
        value |= std::uint32_t(static_cast<unsigned char>(bytes[std::size_t(i)])) << (8 * i);
    return value;
}

constexpr std::size_t kMostSecret = 128, kMostId = 20; // (Discord's own)

Json command(const char *name, std::uint64_t nonce) {
    Json json(cJSON_CreateObject());
    cJSON_AddStringToObject(json.get(), "cmd", name);
    cJSON_AddStringToObject(json.get(), "nonce", std::to_string(nonce).c_str());
    return json;
}

// "" when it is not there, or no text
std::string text_of(const cJSON *object, const char *key) {
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, key));
    return text != nullptr ? text : "";
}

// The bytes of the character that starts `text`, 0 when it is none: a control character, one that turns the text around it, or
// not UTF-8
std::size_t character_bytes(std::string_view text) {
    const unsigned first = static_cast<unsigned char>(text[0]);
    const std::size_t bytes = first < 0x80 ? 1 : first >= 0xC2 && first < 0xE0 ? 2 : first >= 0xE0 && first < 0xF0 ? 3 : first >= 0xF0 && first < 0xF5 ? 4 : 0;
    if (bytes == 0 || bytes > text.size() || first < 0x20 || first == 0x7F)
        return 0;
    std::uint32_t code = bytes == 1 ? first : first & (0x7Fu >> bytes);
    for (std::size_t i = 1; i < bytes; i++) {
        const unsigned next = static_cast<unsigned char>(text[i]);
        if ((next & 0xC0) != 0x80)
            return 0;
        code = code << 6 | (next & 0x3F);
    }
    const bool control = code >= 0x80 && code < 0xA0, turns = (code >= 0x200B && code <= 0x200F) || (code >= 0x2028 && code <= 0x202E) || (code >= 0x2060 && code <= 0x206F);
    const bool wrong = (bytes == 3 && code < 0x800) || (bytes == 4 && (code < 0x10000 || code > 0x10FFFF)) || (code >= 0xD800 && code < 0xE000);
    return control || turns || wrong ? 0 : bytes;
}

// Another person's name, as it may be shown
std::string shown_name(std::string_view name) {
    std::string shown;
    while (!name.empty()) {
        const std::size_t bytes = character_bytes(name);
        if (shown.size() + bytes > kMostName)
            break;
        shown += name.substr(0, bytes);
        name.remove_prefix(std::max<std::size_t>(bytes, 1));
    }
    return shown.find_first_not_of(' ') != std::string::npos ? shown : "";
}

void add_party(cJSON *activity, const Party &party) {
    cJSON *json = cJSON_AddObjectToObject(activity, "party");
    cJSON_AddStringToObject(json, "id", party.id.c_str());
    cJSON *size = cJSON_AddArrayToObject(json, "size");
    cJSON_AddItemToArray(size, cJSON_CreateNumber(party.players));
    cJSON_AddItemToArray(size, cJSON_CreateNumber(party.most));
    if (!party.join.empty())
        cJSON_AddStringToObject(cJSON_AddObjectToObject(activity, "secrets"), "join", party.join.c_str());
}

std::string first_line(const Played &played) {
    if (!played.in_game)
        return "At the title screen";
    std::string line = "Level " + std::to_string(played.level);
    return played.map.empty() ? line : line + kDot + played.map;
}

std::string second_line(const Played &played) {
    std::string line = played.party ? std::string("Co-op") + kDot : "";
    if (played.in_menu)
        line += std::string("In the menu") + kDot;
    line += "HP " + std::to_string(played.hp) + "/" + std::to_string(played.hp_max) + kDot + "MP " +
            std::to_string(played.mp) + "/" + std::to_string(played.mp_max);
    if (played.to_next_level > 0)
        line += kDot + std::to_string(played.to_next_level) + " EXP to next level";
    return line;
}

} // namespace

bool Party::operator==(const Party &o) const {
    return std::tie(id, players, most, join) == std::tie(o.id, o.players, o.most, o.join);
}

bool Played::operator==(const Played &o) const {
    return std::tie(in_game, in_menu, map, level, hp, hp_max, mp, mp_max, to_next_level, started_unix_s, party) ==
           std::tie(o.in_game, o.in_menu, o.map, o.level, o.hp, o.hp_max, o.mp, o.mp_max, o.to_next_level,
                    o.started_unix_s, o.party);
}

std::string frame(Opcode opcode, std::string_view json) {
    std::string out;
    put_u32(out, std::uint32_t(opcode));
    put_u32(out, std::uint32_t(json.size()));
    out += json;
    return out;
}

std::optional<Header> read_header(std::string_view bytes) {
    if (bytes.size() < kHeaderSize)
        return std::nullopt;
    std::uint32_t opcode = get_u32(bytes), length = get_u32(bytes.substr(4));
    if (opcode > std::uint32_t(Opcode::pong) || length > kMostPayload)
        return std::nullopt;
    return Header{Opcode(opcode), length};
}

std::string handshake_json(std::string_view application) {
    Json json(cJSON_CreateObject());
    cJSON_AddNumberToObject(json.get(), "v", 1);
    cJSON_AddStringToObject(json.get(), "client_id", std::string(application).c_str());
    return printed(json);
}

std::string activity_json(const Played *played, long pid, std::uint64_t nonce) {
    Json json = command("SET_ACTIVITY", nonce);
    cJSON *args = cJSON_AddObjectToObject(json.get(), "args");
    cJSON_AddNumberToObject(args, "pid", double(pid));
    if (played != nullptr) {
        cJSON *activity = cJSON_AddObjectToObject(args, "activity");
        cJSON_AddStringToObject(activity, "details", first_line(*played).c_str());
        if (played->in_game) {
            cJSON_AddStringToObject(activity, "state", second_line(*played).c_str());
            cJSON *times = cJSON_AddObjectToObject(activity, "timestamps");
            cJSON_AddNumberToObject(times, "start", double(played->started_unix_s));
        }
        cJSON *assets = cJSON_AddObjectToObject(activity, "assets");
        cJSON_AddStringToObject(assets, "large_image", "holyland");
        cJSON_AddStringToObject(assets, "large_text", "Holyland");
        cJSON_AddBoolToObject(activity, "instance", false);
        if (played->party)
            add_party(activity, *played->party);
    }
    return printed(json);
}

std::string subscribe_json(const char *event, std::uint64_t nonce) {
    Json json = command("SUBSCRIBE", nonce);
    cJSON_AddStringToObject(json.get(), "evt", event);
    return printed(json);
}

std::string invite_json(std::string_view user_id, std::uint64_t nonce) {
    Json json = command("SEND_ACTIVITY_JOIN_INVITE", nonce);
    cJSON *args = cJSON_AddObjectToObject(json.get(), "args");
    cJSON_AddStringToObject(args, "user_id", std::string(user_id).c_str());
    return printed(json);
}

std::optional<Event> read_event(std::string_view text) {
    Json json(cJSON_ParseWithLength(text.data(), text.size()));
    const std::string event = text_of(json.get(), "evt");
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(json.get(), "data");
    if (event == "ACTIVITY_JOIN") {
        std::string secret = text_of(data, "secret");
        if (secret.empty() || secret.size() > kMostSecret)
            return std::nullopt;
        return Join{std::move(secret)};
    }
    if (event != "ACTIVITY_JOIN_REQUEST")
        return std::nullopt;
    const cJSON *user = cJSON_GetObjectItemCaseSensitive(data, "user");
    Asker asker{text_of(user, "id"), shown_name(text_of(user, "global_name"))};
    if (asker.name.empty()) // (an account without a display name)
        asker.name = shown_name(text_of(user, "username"));
    const bool number = !asker.user_id.empty() && asker.user_id.size() <= kMostId &&
                        asker.user_id.find_first_not_of("0123456789") == std::string::npos;
    if (!number || asker.name.empty())
        return std::nullopt;
    return asker;
}

} // namespace port::discord
