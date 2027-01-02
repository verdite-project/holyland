// coop_listing_test: a public room's note out and back, and what another player's service row must not get past it.
#include "coop_listing.hpp"

#include <cstdio>
#include <cstdlib>

using namespace port::coop;

#define CHECK(x) ((x) ? (void)0 : (std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), std::exit(1)))

int main() {
    for (int map = 0; map < map_tags; ++map)
        for (int health = 0; health < enemy_healths; ++health)
            for (int wait = 0; wait < longest_waits; ++wait)
                for (const bool go : {false, true}) {
                    const Listing listing{static_cast<std::uint8_t>(map), Rules{static_cast<std::uint8_t>(health), static_cast<std::uint8_t>(wait), go, static_cast<std::uint8_t>((map + wait) % enemy_damages)}};
                    CHECK(listing_note(listing).size() <= 32 && read_listing_note(listing_note(listing)) == listing);
                }
    for (const char *wrong : {"", "1", "1,2,1,1", "1,2,1,1,", "1,2,1,2,0", "1,4,1,1,0", "1,2,3,1,0", "1,2,1,1,4", "1,2,1,1,0,", "1,2,1,1,0 ", " 1,2,1,1,0", "-1,2,1,1,0", "256,0,0,0,0", "128,0,0,0,0", ",,,,", "1;2;1;1;0", "1,2,1,1,0,0", "99999999999999999999,0,0,0,0"})
        CHECK(!read_listing_note(wrong));
    CHECK(listed_name("Guyra") == "Guyra" && listed_name("Andr\xC3\xA9 B") == "Andr B" && listed_name("\xE3\x82\xA2") == "Player");
    CHECK(listed_name("") == "Player" && listed_name("   ") == "Player" && listed_name("  <b>A</b> ") == "bAb");
    CHECK(listed_name("0123456789abcde  fghij") == "0123456789abcde");
    std::printf("coop_listing_test: ok\n");
}
