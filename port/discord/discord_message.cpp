#include "discord_message.hpp"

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

std::string first_line(const Played &played) {
    if (!played.in_game)
        return "At the title screen";
    std::string line = "Level " + std::to_string(played.level);
    return played.map.empty() ? line : line + kDot + played.map;
}

std::string second_line(const Played &played) {
    std::string line = played.in_menu ? std::string("In the menu") + kDot : "";
    line += "HP " + std::to_string(played.hp) + "/" + std::to_string(played.hp_max) + kDot + "MP " +
            std::to_string(played.mp) + "/" + std::to_string(played.mp_max);
    if (played.to_next_level > 0)
        line += kDot + std::to_string(played.to_next_level) + " EXP to next level";
    return line;
}

} // namespace

bool Played::operator==(const Played &o) const {
    return std::tie(in_game, in_menu, map, level, hp, hp_max, mp, mp_max, to_next_level, started_unix_s) ==
           std::tie(o.in_game, o.in_menu, o.map, o.level, o.hp, o.hp_max, o.mp, o.mp_max, o.to_next_level,
                    o.started_unix_s);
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
    Json json(cJSON_CreateObject());
    cJSON_AddStringToObject(json.get(), "cmd", "SET_ACTIVITY");
    cJSON_AddStringToObject(json.get(), "nonce", std::to_string(nonce).c_str());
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
    }
    return printed(json);
}

} // namespace port::discord
