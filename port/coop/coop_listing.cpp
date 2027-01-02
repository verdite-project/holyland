#include "coop_listing.hpp"

#include <array>
#include <charconv>

namespace port::coop {
namespace {

constexpr std::size_t listed_name_most = 16;

bool ascii_alphanumeric(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

} // namespace

std::string listing_note(const Listing &listing) {
    return std::to_string(listing.map) + ',' + std::to_string(listing.rules.enemy_health) + ',' + std::to_string(listing.rules.longest_wait) + ',' +
           (listing.rules.go_to_friend ? '1' : '0') + ',' + std::to_string(listing.rules.enemy_damage);
}

std::optional<Listing> read_listing_note(std::string_view note) {
    std::array<std::uint8_t, 5> numbers{};
    const char *at = note.data(), *const end = at + note.size();
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        if (i > 0) {
            if (at == end || *at != ',')
                return std::nullopt;
            ++at;
        }
        const auto [after, error] = std::from_chars(at, end, numbers[i]);
        if (error != std::errc{})
            return std::nullopt;
        at = after;
    }
    const auto [map, health, wait, go, damage] = numbers;
    if (at != end || map >= map_tags || health >= enemy_healths || wait >= longest_waits || go > 1 || damage >= enemy_damages)
        return std::nullopt;
    return Listing{map, Rules{health, wait, go == 1, damage}};
}

std::string listed_name(std::string_view name) {
    std::string listed;
    for (const char c : name)
        if (listed.size() < listed_name_most && (ascii_alphanumeric(c) || c == '_' || c == '-' || (c == ' ' && !listed.empty())))
            listed += c;
    while (!listed.empty() && listed.back() == ' ')
        listed.pop_back();
    return listed.empty() ? "Player" : listed;
}

} // namespace port::coop
