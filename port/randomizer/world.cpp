#include "world.hpp"

namespace port::randomizer {
namespace {
#include "world_data.inc"
} // namespace

const World &world() {
    static constexpr World kWorld{kRegionCount, kFirstSpot, kGoalNeed,      kParts,   kNeeds,
                                  kSpends,      kSinks,     kWays,          kItemNumbers, kPlaces,
                                  kStartingItems, kNoModel, kSingle};
    return kWorld;
}

std::span<const ItemModel> item_models() { return kItemModels; }
std::span<const StandIn> stand_ins() { return kStandIns; }

} // namespace port::randomizer
