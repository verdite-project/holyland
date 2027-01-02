// (coop_wardrobe.hpp)
#include "coop_wardrobe.hpp"

#include <algorithm>

namespace port::coop {

PeerId wearer_of(const std::vector<Wearer> &wearers, int item) {
    for (const Wearer &each : wearers)
        if (item != 0 && std::ranges::find(each.gear, item) != each.gear.end())
            return each.peer;
    return 0;
}

void Wardrobe::settle() {
    std::vector<Wearer> now;
    for (const auto &[peer, gear] : wanted_) // what each has and still wants stays its own
        now.push_back({peer, {}});
    for (Wearer &each : now)
        for (std::size_t slot = 0; slot < each.gear.size(); ++slot)
            if (const int item = wanted_[each.peer][slot]; wearer_of(wearers_, item) == each.peer)
                each.gear[slot] = wanted_[each.peer][slot];
    for (Wearer &each : now)
        for (std::size_t slot = 0; slot < each.gear.size(); ++slot)
            if (wearer_of(now, wanted_[each.peer][slot]) == 0)
                each.gear[slot] = wanted_[each.peer][slot];
    wearers_ = std::move(now);
}

void Wardrobe::wants(PeerId peer, const Gear &gear) {
    wanted_[peer] = gear;
    settle();
}

void Wardrobe::left(PeerId peer) {
    wanted_.erase(peer);
    settle();
}

void Wardrobe::clear() {
    wanted_.clear();
    wearers_.clear();
}

} // namespace port::coop
