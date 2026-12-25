#include "strips.hpp"

#include <algorithm>
#include <array>
#include <unordered_map>

namespace port::map {
namespace {

using Corners = std::array<std::uint32_t, 3>;

std::uint64_t edge_key(std::uint32_t a, std::uint32_t b) {
    return static_cast<std::uint64_t>(std::min(a, b)) << 32 | std::max(a, b);
}

class Stripper {
public:
    explicit Stripper(std::span<const std::uint32_t> triangles) {
        for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
            const Corners t = {triangles[i], triangles[i + 1], triangles[i + 2]};
            if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) {
                continue;
            }
            for (std::size_t k = 0; k < 3; k++) {
                by_edge_.emplace(edge_key(t[k], t[(k + 1) % 3]), triangles_.size());
            }
            triangles_.push_back(t);
        }
        used_.resize(triangles_.size());
    }

    std::vector<Strip> strips(std::size_t longest) {
        std::vector<Strip> out;
        for (std::size_t seed = 0; seed < triangles_.size(); seed++) {
            if (used_[seed]) {
                continue;
            }
            Walk best;
            for (std::size_t turn = 0; turn < 3; turn++) {
                Walk walk = walk_from(seed, turn, longest);
                if (walk.points.size() > best.points.size()) {
                    best = std::move(walk);
                }
            }
            for (const std::size_t triangle : best.triangles) {
                used_[triangle] = true;
            }
            out.push_back(std::move(best.points));
        }
        return out;
    }

private:
    struct Walk {
        Strip points;
        std::vector<std::size_t> triangles;
    };

    // From a triangle on over the edge of its last two points, as far as there are unused ones
    Walk walk_from(std::size_t seed, std::size_t turn, std::size_t longest) const {
        const Corners &t = triangles_[seed];
        Walk walk{{t[turn], t[(turn + 1) % 3], t[(turn + 2) % 3]}, {seed}};
        while (walk.points.size() < longest) {
            const std::uint32_t a = walk.points[walk.points.size() - 2], b = walk.points.back();
            const auto [from, to] = by_edge_.equal_range(edge_key(a, b));
            const auto next = std::find_if(from, to, [&](const auto &entry) {
                return !used_[entry.second] &&
                       std::find(walk.triangles.begin(), walk.triangles.end(), entry.second) == walk.triangles.end();
            });
            if (next == to) {
                break;
            }
            const Corners &found = triangles_[next->second];
            walk.points.push_back(*std::find_if(found.begin(), found.end(),
                                                [&](std::uint32_t point) { return point != a && point != b; }));
            walk.triangles.push_back(next->second);
        }
        return walk;
    }

    std::vector<Corners> triangles_;
    std::vector<bool> used_;
    std::unordered_multimap<std::uint64_t, std::size_t> by_edge_;
};

} // namespace

std::vector<Strip> make_strips(std::span<const std::uint32_t> triangles, std::size_t longest) {
    return Stripper(triangles).strips(longest);
}

} // namespace port::map
