// (party_view.hpp)
#include "party_view.hpp"

#include <algorithm>
#include <cstdio>

#include "port/own_text.h"
#include "rows_rml.hpp"

namespace ui {
namespace {

// The words after the health, and the class that colours them
struct Words {
    std::string text;
    const char *mood;
};

Words words_of(const PortCoopFriend &each) {
    switch (each.state) {
    case PORT_COOP_FRIEND_SILENT: return {port_own_text(OWN_WORD("Reconnecting")), "silent"};
    case PORT_COOP_FRIEND_DOWN: return {port_own_text(OWN_WORD("Down")), "down"};
    case PORT_COOP_FRIEND_UP: break;
    }
    return {each.where, "away"};
}

} // namespace

std::string party_rml(std::span<const PortCoopFriend> party) {
    std::string out;
    for (const PortCoopFriend &each : party) {
        const Words words = words_of(each);
        const int health = each.state == PORT_COOP_FRIEND_DOWN ? 0 : std::min<int>(each.health, 100);
        out += "<friend class=\"";
        out += words.mood;
        char colour[32];
        std::snprintf(colour, sizeof(colour), "#%02x%02x%02x", each.colour.red, each.colour.green, each.colour.blue);
        out += "\"><name style=\"color: ";
        out += colour;
        out += ";\">";
        rml_escaped(out, each.name);
        out += "</name>";
        if (!words.text.empty()) {
            out += "<word>";
            rml_escaped(out, words.text);
            out += "</word>";
        }
        out += "<health><fill style=\"width: " + std::to_string(health) + "%;\"></fill></health></friend>";
    }
    return out;
}

std::string fallen_rml(PortCoopFall fall, const std::string &watched, bool others, const std::string &next_button) {
    std::string out;
    if (fall == PORT_COOP_ALL_DOWN) {
        rml_escaped(out, port_own_text(OWN_WORD("Returning to the last save")));
    } else if (fall == PORT_COOP_WATCHING && !watched.empty()) {
        char text[160];
        std::snprintf(text, sizeof(text), port_own_text(OWN_WORD("Watching %s")), watched.c_str());
        rml_escaped(out, text);
        if (others) {
            out += "<next>" + next_button;
            rml_escaped(out, port_own_text(OWN_WORD("Next Player")));
            out += "</next>";
        }
    }
    return out;
}

} // namespace ui
