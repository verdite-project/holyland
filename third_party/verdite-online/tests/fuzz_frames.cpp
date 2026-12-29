// libFuzzer: the service's frames as the client reads them. Nothing may crash, and whatever the parser takes must be
// within the limits its header gives. Without libFuzzer (KF4_FUZZ_MAIN) a program that tries random changes to real
// frames, for the unit tests.
#include "signaling.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
    const auto frame = vo::parse_service_frame({reinterpret_cast<const char *>(data), size});
    if (frame && frame->rooms.size() > vo::listed_rooms_most) {
        std::fprintf(stderr, "a rooms frame over its most\n");
        std::abort();
    }
    return 0;
}

#ifdef KF4_FUZZ_MAIN
int main() {
    constexpr std::string_view seeds[] = {
        R"({"type":"welcome","protocol":1,"you":"00000000000000ff","peers":["00000000000000aa"]})",
        R"({"type":"join","peer":"00000000000000aa"})",
        R"({"type":"signal","from":"00000000000000ff","data":{"gen":0,"kind":"candidate","mid":"0","candidate":"candidate:1 1 UDP 1 1.2.3.4 9 typ relay"}})",
        R"({"type":"turn","seconds":3600,"iceServers":[{"urls":["turn:1.2.3.4:3478"],"username":"u","credential":"c"}]})",
        R"({"type":"rooms","rooms":[{"room":"PABCDEFG","host":"A","floor":1,"players":1,"most":4}]})",
    };
    std::mt19937 random(1);
    for (int round = 0; round < 200000; ++round) {
        std::string text(seeds[random() % std::size(seeds)]);
        for (unsigned change = random() % 6; change > 0 && !text.empty(); --change) {
            const std::size_t at = random() % text.size();
            switch (random() % 3) {
            case 0: text[at] = static_cast<char>(random()); break;
            case 1: text.erase(at, random() % 9); break;
            default: text.insert(at, text.substr(random() % text.size(), random() % 24)); break;
            }
        }
        LLVMFuzzerTestOneInput(reinterpret_cast<const std::uint8_t *>(text.data()), text.size());
    }
    return 0;
}
#endif
