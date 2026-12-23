// What a mod's file names: anything by "<mod>/<name>" or by number, its own by name alone too. No state: any thread.
#pragma once

#include <string>
#include <string_view>

#include "param_fields.hpp"

namespace port::content {

struct NamesOfMod final : Names {
    NamesOfMod(const Names &all, const std::string &mod) : all(all), mod(mod) {}
    int number(std::string_view name) const override { return found(&Names::number, name); }
    int magic(std::string_view name) const override { return found(&Names::magic, name); }
    int effect(std::string_view name) const override { return found(&Names::effect, name); }

private:
    int found(int (Names::*ask)(std::string_view) const, std::string_view name) const {
        const int found = (all.*ask)(name);
        return found >= 0 ? found : (all.*ask)(mod + "/" + std::string(name));
    }

    const Names &all;
    const std::string &mod;
};

} // namespace port::content
