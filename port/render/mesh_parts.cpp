// Which batches of a mesh are drawn alike, one after another (render_internal.hpp, RdPart)
#include "render_internal.hpp"

std::vector<RdPart> rd_parts_of(const std::vector<RdBatch> &batches, bool silhouette) {
    std::vector<RdPart> parts;
    uint32_t triangles = 0;
    for (uint32_t i = 0; i < uint32_t(batches.size()); i++) {
        const RdBatch &b = batches[i];
        const uint32_t n = uint32_t(b.triangles.size() / 3);
        const bool alpha_is_one = !silhouette && b.alpha_lo == 0x80 && b.alpha_hi == 0x80;
        const RdBatch *head = parts.empty() ? nullptr : &batches[parts.back().first_batch];
        // (an MSCAL writes the draw's FOGCOL: the same again after an MSCAL's part, a change after an MSCNT's)
        const bool alike = head && b.ad == head->ad && ((b.tag[0] ^ head->tag[0]) >> 47 & 0x7FF) == 0 &&
                           b.sphere == head->sphere && b.ad2 == head->ad2 &&
                           ((b.tag2[0] ^ head->tag2[0]) >> 47 & 0x7FF) == 0 &&
                           (b.start == RD_PROGRAM_CONTINUE || head->start != RD_PROGRAM_CONTINUE) &&
                           parts.back().alpha_is_one == alpha_is_one &&
                           parts.back().first + parts.back().count == b.first;
        if (alike) {
            parts.back().batch_count++;
            parts.back().count += b.count;
            parts.back().triangle_count += n;
        } else {
            parts.push_back({i, 1, b.first, b.count, triangles, n, alpha_is_one});
        }
        triangles += n;
    }
    return parts;
}
