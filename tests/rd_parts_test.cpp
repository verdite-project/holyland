// Checks port/render/render.cpp's rd_parts_of: which batches of a mesh the native draws may send as one part.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "render_internal.hpp"

static int checks, failures;

// The batches of a mesh joined into parts (rd_parts_of): alike ones, one after another
static void check_part(const char *what, bool ok) {
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL: parts: %s\n", what);
    }
}

int main() {
    const auto batch = [](uint32_t start, uint32_t first, uint64_t tex0, bool sphere, uint64_t tex0_2) {
        RdBatch b{};
        b.start = start;
        b.first = first;
        b.count = 4;
        b.tag[0] = uint64_t(0x7C) << 47;
        b.ad = {0x06, tex0};
        b.triangles = {0, 1, 2, 1, 2, 3};
        b.sphere = sphere;
        if (sphere) {
            b.tag2[0] = uint64_t(0x27C) << 47;
            b.ad2 = {0x07, tex0_2};
        }
        return b;
    };
    const uint32_t next = RD_PROGRAM_CONTINUE;
    std::vector<RdPart> parts = rd_parts_of({batch(0x280, 0, 1, true, 9), batch(next, 4, 1, true, 9), batch(next, 8, 1, true, 9)}, false);
    check_part("three alike are one", parts.size() == 1 && parts[0].batch_count == 3 && parts[0].count == 12 && parts[0].triangle_count == 6);
    parts = rd_parts_of({batch(0x280, 0, 1, true, 9), batch(next, 4, 2, true, 9)}, false);
    check_part("another skin's texture", parts.size() == 2 && parts[1].first_batch == 1 && parts[1].first == 4 && parts[1].first_triangle == 2);
    parts = rd_parts_of({batch(0x280, 0, 1, true, 9), batch(next, 4, 1, true, 8)}, false);
    check_part("another shine's texture", parts.size() == 2);
    parts = rd_parts_of({batch(0x280, 0, 1, true, 9), batch(next, 4, 1, false, 0)}, false);
    check_part("one without a shine", parts.size() == 2);
    parts = rd_parts_of({batch(0x280, 0, 1, false, 0), batch(next, 5, 1, false, 0)}, false);
    check_part("vertices not one after another", parts.size() == 2);
    printf("rd_parts: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
