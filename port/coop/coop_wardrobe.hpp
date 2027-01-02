// Who wears which of the party's one-of-a-kind gear. The pack is one, so a piece has one wearer: the host keeps this, and what it
// says is so. A piece wanted by two goes to who has it already, else to who asked first; the other gets it once it is free and
// still wanted. Pure; the caller's thread.
#pragma once

#include "coop_message.hpp"
#include "coop_owners.hpp"

#include <map>
#include <vector>

namespace port::coop {

class Wardrobe {
public:
    // All that a player has on now, in place of what it had before
    void wants(PeerId peer, const Gear &gear);
    void left(PeerId peer);
    void clear();
    const std::vector<Wearer> &wearers() const { return wearers_; }

private:
    void settle();
    std::map<PeerId, Gear> wanted_;
    std::vector<Wearer> wearers_;
};

// Who has the piece on; 0: no one
PeerId wearer_of(const std::vector<Wearer> &wearers, int item);

} // namespace port::coop
