// coop_message_test: every co-op message there and back, each cut short and with a byte too many refused, fields out of
// range refused, and random changes of real ones, which must decode to something in range or not at all.
#include "coop_message.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using namespace port::coop;

#define CHECK(x) ((x) ? (void)0 : (std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), std::exit(1)))

namespace {

std::vector<Message> samples() {
    Pose pose;
    pose.number = 65535;
    pose.told_ms = 0xFFFFFFF0;
    pose.map = 127;
    pose.place = {1.5f, -2.0f, 99999.0f};
    pose.heading = -3.1f;
    pose.act = acts - 1;
    pose.act_frame = 40;
    pose.look = -1.0f;
    pose.health = 100;
    pose.fighting = true;
    pose.hurt = true;
    pose.worn = {69, 29, 54, 79, 104, 129};
    Creatures creatures;
    creatures.map = 9;
    for (std::size_t i = 0; i < creatures_most; ++i)
        creatures.creatures.push_back({static_cast<std::uint8_t>(i * 4), 72, {1, 2, 3}, 0.5f, 3, 1, 500, 300});
    return {Hello{"Andr\xC3\xA9", 0xFEDCBA9876543210}, Welcome{5, 9, {1, 2, 3}, 1, 65535}, World{{1, 2, 3}}, pose, creatures, Hit{9, 127, 72, 9999}, Wipe{}, Save{}, SentAway{}, Taken{}, Saved{}, Ended{}, Rules{3, 2, false, 3}, Shot{9, 127, 72, 255, {1, 2, 3}, 1, -1}, News{2, 379, 99, 0}, News{0, 0, 0, gold_most}, Wear{{219, 249, 274, 299, 324, 349, 359, 369, 379}},
            Wearers{{{0xFEDCBA9876543210, {151, 0, 251}}, {2, {152, 0, 252}}}}, Seats{{0xFEDCBA9876543210, 0, 2, 3}},
            Cast{0xFFFFFFF0, 127, cast_magics - 1, strength_most, {1, 2, 3}, 1, -1}};
}

// What a decoded message must be, whoever sent it
void check_in_range(const Message &message) {
    if (const auto *pose = std::get_if<Pose>(&message)) {
        CHECK(pose->map < map_tags && pose->act < acts && pose->health <= 100 && worn_valid(pose->worn));
        for (const float axis : pose->place)
            CHECK(std::fabs(axis) <= place_most);
        CHECK(std::fabs(pose->heading) <= angle_most && std::fabs(pose->look) <= angle_most);
    } else if (const auto *creatures = std::get_if<Creatures>(&message)) {
        CHECK(!creatures->creatures.empty() && creatures->creatures.size() <= creatures_most);
        for (const Creature &each : creatures->creatures)
            CHECK(each.spawn < spawns_of_map && std::fabs(each.place[0]) <= place_most);
    } else if (const auto *hit = std::get_if<Hit>(&message)) {
        CHECK(hit->damage >= 1 && hit->damage <= 9999 && hit->spawn < spawns_of_map);
    } else if (const auto *shot = std::get_if<Shot>(&message)) {
        CHECK(shot->map < map_tags && shot->spawn < spawns_of_map && std::isfinite(shot->pitch) && std::isfinite(shot->place[1]));
    } else if (const auto *cast = std::get_if<Cast>(&message)) {
        CHECK(cast->map < map_tags && cast->magic >= 1 && cast->magic < cast_magics && cast->strength <= strength_most);
        CHECK(std::fabs(cast->place[2]) <= place_most && std::fabs(cast->heading) <= angle_most && std::fabs(cast->pitch) <= angle_most);
    } else if (const auto *rules = std::get_if<Rules>(&message)) {
        CHECK(rules->enemy_health < enemy_healths && rules->longest_wait < longest_waits && rules->enemy_damage < enemy_damages);
    } else if (const auto *hello = std::get_if<Hello>(&message)) {
        CHECK(name_valid(hello->name));
    }
}

void there_and_back() {
    for (const Message &message : samples()) {
        auto bytes = encode(message);
        const auto back = decode(bytes);
        CHECK(back && encode(*back) == bytes);
        const bool any_length = std::holds_alternative<World>(message);
        for (std::size_t size = 0; size < bytes.size(); ++size)
            CHECK(!decode(std::span(bytes).first(size)) || (any_length && size > 2));
        bytes.push_back(0);
        CHECK(any_length || !decode(bytes));
    }
}

void out_of_range() {
    const auto refused = [](const Message &message) { return !decode(encode(message)); };
    CHECK(refused(News{}) && refused(News{0, 380, 1, 0}) && refused(News{0, 5, 1, 1}) && refused(News{0, 5, 0, 0}) && refused(News{0, 5, 100, 0}));
    CHECK(refused(News{0, 0, 0, gold_most + 1}) && refused(News{0, 0, 0, -1}) && refused(News{1, 0, 0, 5}) && refused(News{3, 5, 1, 0}));
    CHECK(refused(Wear{{150}}) && refused(Wear{{220}}) && refused(Wear{{0, 151}}) && refused(Wear{{0, 0, 250}}) && refused(Wear{{0, 0, 0, 0, 0, 0, 0, 0, 380}}));
    CHECK(refused(Wearers{{{1, {151}}, {2, {151}}}}) && refused(Wearers{{{1, {}}, {1, {}}}}) && refused(Wearers{{{0, {}}}}));
    CHECK(refused(Seats{{0, 1}}) && refused(Seats{{1, 2, 2}})); // (a host there is, and no one sits twice)
    CHECK(refused(Wearers{{{1, {}}, {2, {}}, {3, {}}, {4, {}}, {5, {}}}}));
    CHECK(refused(Shot{128}) && refused(Shot{0, 128}) && refused(Shot{0, 0, 0, 0, {}, 0, NAN}) && refused(Shot{0, 0, 0, 0, {NAN, 0, 0}}));
    CHECK(!refused(Cast{}) && refused(Cast{0, 128}) && refused(Cast{0, 0, 0}) && refused(Cast{0, 0, cast_magics}) && refused(Cast{0, 0, 1, strength_most + 1}));
    CHECK(refused(Cast{0, 0, 1, 0, {0, INFINITY, 0}}) && refused(Cast{0, 0, 1, 0, {}, NAN}) && refused(Cast{0, 0, 1, 0, {}, 0, angle_most * 2}));
    CHECK(refused(Rules{enemy_healths, 0, true}) && refused(Rules{0, longest_waits, true}) && refused(Rules{0, 0, true, enemy_damages}));
    Pose pose;
    CHECK(!refused(pose));
    pose.place[1] = std::numeric_limits<float>::quiet_NaN();
    CHECK(refused(pose));
    pose.place[1] = std::numeric_limits<float>::infinity();
    CHECK(refused(pose));
    pose = {};
    pose.look = std::numeric_limits<float>::quiet_NaN();
    CHECK(refused(pose));
    pose = {};
    pose.worn.weapon = 70;
    CHECK(refused(pose));
    pose = {};
    pose.worn.head = 29;
    CHECK(refused(pose));
    pose = {};
    pose.act = acts;
    CHECK(refused(pose));
    CHECK(refused(Hit{0, 128, 0, 1}) && refused(Hit{0, 0, 0, 0}) && refused(Hit{0, 0, 0, 10000}) && refused(Hit{128, 0, 0, 1}));
    CHECK(refused(Creatures{}));
    Creatures twice;
    twice.creatures.resize(2);
    CHECK(refused(twice)); // one creature named twice
    CHECK(refused(World{}) && refused(World{std::vector<std::uint8_t>(world_bytes_most + 1)}));
    CHECK(!decode(std::vector<std::uint8_t>{4, 200}) && !decode(std::vector<std::uint8_t>{1, 6}));
}

void names() {
    CHECK(name_valid("Seath") && name_valid("\xE3\x83\x80\xE3\x83\xBC\xE3\x82\xAF") && name_valid("a b"));
    CHECK(!name_valid("") && !name_valid("   ") && !name_valid("12345678901234567"));
    CHECK(!name_valid("a\nb") && !name_valid("a\x1B[2J") && !name_valid("\xC0\x80") && !name_valid("\xED\xA0\x80"));
    CHECK(!name_valid("\xE2\x80\xAE" "gnp") && !name_valid("\xE3\x83") && !name_valid("\xFF")); // turned round, cut short
}

void random_changes() {
    std::mt19937 random(1);
    const auto all = samples();
    int taken = 0;
    for (int round = 0; round < 300000; ++round) {
        auto bytes = encode(all[random() % all.size()]);
        for (unsigned change = random() % 5; change > 0; --change)
            bytes[random() % bytes.size()] = static_cast<std::uint8_t>(random());
        if (random() % 8 == 0)
            bytes.resize(random() % (bytes.size() + 4));
        if (const auto message = decode(bytes)) {
            check_in_range(*message);
            ++taken;
        }
    }
    CHECK(taken > 1000);
}

} // namespace

int main() {
    there_and_back();
    out_of_range();
    names();
    random_changes();
    return 0;
}
