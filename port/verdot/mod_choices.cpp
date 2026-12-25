// A mod's settings and keys for its scripts (mod_choices.hpp).
#include "mod_choices.hpp"

#include <algorithm>
#include <cstring>

extern "C" {
#include "port/controls.h"
#include "port/mods.h"
#include "port/settings.h"
}

namespace port::verdot {
namespace {

// (a mod and the name of one of its settings or keys)
bool names_two(const PortVerdotValue *args, int count, int wanted) {
    return count == wanted && args[0].type == PORT_VERDOT_TEXT && args[1].type == PORT_VERDOT_TEXT;
}

PortModSetting *setting_named(const PortVerdotValue *args) {
    PortMod *mod = port_mods_by_id(args[0].text);
    for (int i = 0; mod != nullptr && i < mod->setting_count; i++) {
        if (std::strcmp(mod->settings[i].key, args[1].text) == 0) {
            return &mod->settings[i];
        }
    }
    return nullptr;
}

// -1: the mod has no such key
int action_named(const PortVerdotValue *args) {
    const PortMod *mod = port_mods_by_id(args[0].text);
    for (int i = 0; mod != nullptr && i < mod->key_count; i++) {
        if (std::strcmp(mod->keys[i].key, args[1].text) == 0) {
            return mod->keys[i].action;
        }
    }
    return -1;
}

const char *ask_setting(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const PortModSetting *setting = names_two(args, count, 2) ? setting_named(args) : nullptr;
    if (setting == nullptr) {
        return "the mod's mod.json has no such setting";
    }
    result->type = PORT_VERDOT_INT;
    result->number = setting->value;
    return nullptr;
}

const char *ask_set_setting(const PortVerdotValue *args, int count, PortVerdotValue *) {
    PortModSetting *setting = names_two(args, count, 3) && args[2].type == PORT_VERDOT_INT ? setting_named(args) : nullptr;
    if (setting == nullptr) {
        return "the mod's mod.json has no such setting";
    }
    setting->value = static_cast<int>(std::clamp<int64_t>(args[2].number, setting->min, setting->max));
    port_settings_changed();
    return nullptr;
}

const char *ask_key_held(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int action = names_two(args, count, 2) ? action_named(args) : -1;
    if (action < 0) {
        return "the mod's mod.json has no such key";
    }
    result->type = PORT_VERDOT_BOOL;
    result->number = port_controls_mod_held(action) != 0;
    return nullptr;
}

const char *ask_key_bound(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    static char text[64]; // (good during the call)
    int action = names_two(args, count, 2) ? action_named(args) : -1;
    if (action < 0) {
        return "the mod's mod.json has no such key";
    }
    text[0] = 0;
    if (int binding = port_controls_binding(action, 0); binding != BINDING_NONE) {
        port_controls_binding_label(binding, text, sizeof(text));
    }
    result->type = PORT_VERDOT_TEXT;
    result->text = text;
    return nullptr;
}

constexpr PortVerdotFunction kFunctions[] = {
    {"setting", ask_setting},
    {"set_setting", ask_set_setting},
    {"key_held", ask_key_held},
    {"key_bound", ask_key_bound},
};

} // namespace

const std::span<const PortVerdotFunction> kChoiceFunctions{kFunctions};

void take_key_presses(std::span<const ModFolder> mods, const std::function<void(const std::string &, const std::string &)> &pressed) {
    for (const ModFolder &folder : mods) {
        const PortMod *mod = port_mods_by_id(folder.id.c_str());
        for (int i = 0; mod != nullptr && i < mod->key_count; i++) {
            if (port_controls_mod_presses(mod->keys[i].action) > 0) {
                pressed(folder.id, mod->keys[i].key);
            }
        }
    }
}

} // namespace port::verdot
