#include "script_text.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

#include "little_endian.hpp"

namespace port::map {
namespace {

// What is wrong with a script. Thrown and caught in this file only.
struct Wrong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---- The words (decomp: script/script.h) ---------------------------------------------------------------------------
enum Word : std::uint32_t { kLabel = 0x190, kEnd, kIf, kTogether = 0x194, kStart, kSet, kJump };
constexpr std::uint32_t kLastLabel = 0x7FFE, kSetEnd = 0xFF, kSetOperator = 4;
constexpr std::uint32_t kConstant = 0, kGame = 1, kLocal = 2, kShared = 3, kAnswer = 0x10;
constexpr std::uint32_t kWhole = 4, kFloat = 6;
constexpr std::size_t kMostArguments = 16, kMostQuestions = 32;

constexpr std::array<std::string_view, 7> kTypes = {"s8", "u8", "s16", "u16", "s32", "u32", "f32"};
constexpr std::array<std::string_view, 6> kComparisons = {"==", "!=", ">", "<", ">=", "<="};
constexpr std::array<std::string_view, 9> kOperators = {"+", "-", "*", "/", "%", "<<", ">>", "&", "|"};
constexpr std::pair<std::uint32_t, std::string_view> kGameBlocks[] = {
    {2, "player"}, {4, "items"}, {10, "map_flags"}, {11, "story_flags"}};
constexpr std::uint32_t kGameBlockCount = 64, kLocalSize = 0x200, kSharedSize = 0x400;
constexpr std::uint32_t kMapFlags = 10, kMapFlagsSize = 64; // the block with the bytes the saves keep, so many a map

struct Command {
    std::uint32_t number;
    std::string_view name;
};
constexpr Command kCommands[] = {
    {1, "wait"}, {2, "run_script"}, {5, "stop_all_scripts"}, {29, "set_camera_unk48"},
    {30, "advance_recollection_page"}, {31, "get_recollection_page"}, {32, "set_recollection_page"},
    {33, "show_splash"}, {34, "set_volumes"}, {35, "set_se_volume"}, {36, "set_bgm_volume"}, {37, "kill_player"},
    {38, "move_recollection_page"}, {39, "mark_message_heard"}, {40, "request_sound_load"}, {41, "show_splash_timed"},
    {42, "get_entity_counter"}, {43, "empty_player_gauges"}, {100, "place_map_item"}, {101, "start_item_pickup"},
    {102, "move_item_to"}, {103, "turn_item_to"}, {104, "drop_item_from_entity"}, {105, "move_item_by"},
    {106, "turn_item_by"}, {107, "get_item_position"}, {108, "get_item_rotation"}, {110, "activate_map_object"},
    {111, "deactivate_map_object"}, {112, "move_map_object_to"}, {113, "turn_map_object_to"},
    {114, "break_map_object"}, {115, "is_map_object_open"}, {116, "set_map_object_scripted"},
    {117, "play_map_object_anim_running"}, {118, "wait_map_object_motion"}, {119, "is_map_object_motion_done"},
    {120, "move_player_to"}, {121, "turn_player_to"}, {122, "add_item"}, {123, "get_item_count"},
    {124, "add_player_hp"}, {125, "add_player_mp"}, {126, "set_player_can_run"}, {127, "get_player_step_counter"},
    {128, "get_player_hp"}, {129, "get_player_mp"}, {130, "start_effect"}, {131, "flash_screen_red"},
    {132, "start_effect_at_player"}, {133, "launch_shot"}, {140, "set_camera_mode"}, {141, "set_camera_look_at"},
    {142, "move_camera_to"}, {143, "turn_camera_to"}, {144, "shake_camera"}, {147, "set_prop_color"},
    {148, "load_map"}, {149, "commit_map_load"}, {150, "set_prop_solid"}, {151, "move_prop_to"},
    {152, "turn_prop_to"}, {153, "move_prop_by"}, {154, "turn_prop_by"}, {155, "get_prop_position"},
    {156, "get_prop_rotation"}, {157, "set_map_fog"}, {158, "set_map_light"}, {159, "set_map_ambient_light"},
    {160, "play_sound_at"}, {161, "play_sound_at_point"}, {162, "play_voice_sound_at"}, {163, "stop_sound"},
    {164, "play_moving_sound"}, {166, "play_sound"}, {167, "play_voice_sound"},
    {168, "play_voice_sound_at_with_mode"}, {169, "play_moving_sound_with_mode"}, {170, "open_menu"},
    {171, "open_trade"}, {172, "open_smith"}, {173, "open_save_screen"}, {174, "change_map"}, {175, "exit_main_loop"},
    {176, "hold_frame_on_start"}, {180, "set_map_object_color"}, {181, "set_map_object_part_shown"},
    {182, "signal_map_object"}, {183, "get_map_object_params"}, {184, "set_map_object_params"},
    {185, "move_map_object_by"}, {186, "turn_map_object_by"}, {187, "get_map_object_position"},
    {188, "get_map_object_rotation"}, {189, "play_map_object_anim"}, {190, "resume_map_object_anim"},
    {191, "pause_map_object_anim"}, {195, "reload_arm_models"}, {196, "set_hud_shown"}, {197, "set_screen_color"},
    {198, "rumble_pad"}, {199, "is_script_running"}, {218, "sin"}, {219, "cos"}, {226, "random_float"},
    {227, "get_point_from_player"}, {228, "atan2"}, {229, "random"}, {230, "give_player_control"},
    {231, "take_player_control"}, {232, "show_message_box"}, {233, "show_notice"}, {234, "start_entity_motion"},
    {235, "play_entity_motion"}, {236, "wait_entity_motion"}, {237, "blend_entity_motion"},
    {238, "turn_entity_to_player"}, {239, "walk_entity_to"}, {240, "walk_entity_to_flat"}, {241, "turn_entity_by"},
    {242, "turn_entity_toward"}, {243, "turn_entity_back"}, {244, "set_entities_flag5"}, {245, "is_entity_facing"},
    {246, "set_entity_anim_speed"}, {247, "get_entity_position"}, {248, "get_entity_rotation"},
    {249, "get_entity_spawn_position"}, {250, "get_entity_spawn_rotation"}, {251, "distance2_d"}, {252, "distance"},
    {253, "set_entity_flags"}, {254, "get_entity_flags"}, {255, "set_entity_position"}, {256, "set_entity_rotation"},
    {257, "try_set_entity_flag18"}, {258, "clear_entity_flag18"},
};

template <typename Table> std::optional<std::uint32_t> place_in(const Table &table, std::string_view name) {
    const auto found = std::find(std::begin(table), std::end(table), name);
    return found == std::end(table) ? std::nullopt : std::optional(static_cast<std::uint32_t>(found - std::begin(table)));
}

struct Value {
    std::uint32_t kind = 0, value = 0; // as the script has them
};

// ---- To text ---------------------------------------------------------------------------------------------------------
class Teller {
public:
    explicit Teller(Bytes script) {
        for (std::size_t i = 0; i + 4 <= script.size(); i += 4) {
            words_.push_back(get32(script, i));
        }
    }

    std::string tell() {
        find_targets();
        at_ = 0;
        while (word(at_) != (kLabel << 16 | kLastLabel)) {
            if (targets_.contains(at_)) {
                out_ += "L" + std::to_string(at_) + ":\n";
            }
            tell_one();
        }
        if (targets_.contains(at_)) {
            out_ += "L" + std::to_string(at_) + ":\n";
        }
        return std::move(out_);
    }

private:
    std::uint32_t word(std::size_t at) const {
        if (at >= words_.size()) {
            throw Wrong("it has no end");
        }
        return words_[at];
    }
    static std::size_t size_of(std::uint32_t word) {
        const std::size_t operand = word & 0xFFFF;
        switch (word >> 16) {
        case kLabel:
        case kEnd:
        case kTogether:
        case kStart:
        case kJump: return 1;
        case kIf: return 2 + (operand >> 8) * 5;
        case kSet: return 1 + operand;
        default: return 1 + operand * 2;
        }
    }
    std::size_t jump_target(std::size_t at) const {
        return at + 1 + static_cast<std::size_t>(static_cast<std::int16_t>(word(at) & 0xFFFF));
    }
    std::size_t if_target(std::size_t at) const { return at + size_of(word(at)) + word(at + 1); }

    void find_targets() {
        std::set<std::size_t> starts;
        std::size_t at = 0;
        for (; word(at) != (kLabel << 16 | kLastLabel); at += size_of(word(at))) {
            starts.insert(at);
            if (word(at) >> 16 == kJump) {
                targets_.insert(jump_target(at));
            } else if (word(at) >> 16 == kIf) {
                targets_.insert(if_target(at));
            }
        }
        starts.insert(at);
        if (!std::includes(starts.begin(), starts.end(), targets_.begin(), targets_.end())) {
            throw Wrong("it jumps to where nothing starts");
        }
    }

    std::string value() {
        const std::uint32_t head = word(at_), number = word(at_ + 1), kind = head & 0xFF, type = head >> 16, block = head >> 8 & 0xFF;
        at_ += 2;
        std::array<char, 48> text{};
        if (kind == kConstant && block == 0 && type == kWhole) {
            return std::to_string(static_cast<std::int32_t>(number));
        }
        if (kind == kConstant && block == 0 && type == kFloat) {
            float f;
            std::memcpy(&f, &number, sizeof(f));
            if (!std::isfinite(f)) {
                throw Wrong("a number that is none");
            }
            std::snprintf(text.data(), text.size(), "%.9g", static_cast<double>(f));
            const std::string_view made = text.data();
            return std::string(made) + (made.find_first_of(".e") == std::string_view::npos ? ".0" : "");
        }
        const std::uint32_t plain = kind & ~kAnswer;
        if (plain < kGame || plain > kShared || type >= kTypes.size() || (plain != kGame && block != 0)) {
            throw Wrong("a value of a kind that is not known");
        }
        std::string name = plain == kLocal ? "local" : plain == kShared ? "shared" : "game" + std::to_string(block);
        for (const auto &[number_of, named] : kGameBlocks) {
            if (plain == kGame && block == number_of) {
                name = named;
            }
        }
        std::snprintf(text.data(), text.size(), "[0x%X]", number);
        return (kind & kAnswer ? ">" : "") + name + "." + std::string(kTypes[type]) + text.data();
    }

    void tell_one() {
        const std::size_t start = at_;
        const std::uint32_t head = word(at_), operand = head & 0xFFFF;
        at_++;
        switch (head >> 16) {
        case kLabel: out_ += "\nscript " + std::to_string(operand); break;
        case kEnd: out_ += "    end"; break;
        case kTogether: out_ += "    together"; break;
        case kStart: out_ += "    start"; break;
        case kJump: out_ += "    jump L" + std::to_string(jump_target(start)); break;
        case kIf: tell_if(start, operand); break;
        case kSet: tell_set(start, operand); break;
        default: tell_command(head >> 16, operand); break;
        }
        out_ += "\n";
        if (at_ != start + size_of(head) || (operand != 0 && (head >> 16 == kEnd || head >> 16 == kTogether || head >> 16 == kStart))) {
            throw Wrong("a word that says two things");
        }
    }

    void tell_if(std::size_t start, std::uint32_t operand) {
        const std::size_t count = operand >> 8, target = if_target(start);
        const bool all = (operand & 0xFF) != 0;
        if (count == 0 || (operand & 0xFF) > 1) {
            throw Wrong("an \"if\" of a kind that is not known");
        }
        out_ += "    if ";
        at_++;
        for (std::size_t i = 0; i < count; i++) {
            out_ += i == 0 ? "" : all ? " and " : " or ";
            out_ += value();
            const std::uint32_t comparison = word(at_++);
            if (comparison >= kComparisons.size()) {
                throw Wrong("a comparison that is not known");
            }
            out_ += " " + std::string(kComparisons[comparison]) + " " + value();
        }
        if (count == 1 && all) { // (one question has nothing to join, but the disc's scripts say how at times)
            out_ += " and";
        }
        out_ += " else L" + std::to_string(target);
    }

    void tell_set(std::size_t start, std::uint32_t operand) {
        out_ += "    " + value() + " = " + value();
        while (at_ < start + operand) {
            const std::uint32_t head = word(at_++);
            if ((head & 0xFF) != kSetOperator || head >> 8 >= kOperators.size()) {
                throw Wrong("an operator that is not known");
            }
            out_ += " " + std::string(kOperators[head >> 8]) + " " + value();
        }
        if (word(at_++) != kSetEnd) {
            throw Wrong("a sum without an end");
        }
    }

    void tell_command(std::uint32_t number, std::uint32_t arguments) {
        const auto *known = std::find_if(std::begin(kCommands), std::end(kCommands), [&](const Command &c) { return c.number == number; });
        out_ += "    " + (known != std::end(kCommands) ? std::string(known->name) : "command " + std::to_string(number));
        for (std::uint32_t i = 0; i < arguments; i++) {
            out_ += " " + value();
        }
    }

    std::vector<std::uint32_t> words_;
    std::set<std::size_t> targets_;
    std::size_t at_ = 0;
    std::string out_;
};

// ---- From text -------------------------------------------------------------------------------------------------------
// Where the text in quotes that starts the line ends, after its closing quote
std::size_t end_of_quoted(std::string_view line) {
    for (std::size_t i = 1; i < line.size(); i++) {
        if (line[i] == '\\') {
            i++;
        } else if (line[i] == '"') {
            return i + 1;
        }
    }
    throw Wrong("text without a closing quote");
}

std::vector<std::string_view> pieces_of(std::string_view line) {
    std::vector<std::string_view> out;
    while (true) {
        const std::size_t from = line.find_first_not_of(" \t\r");
        if (from == std::string_view::npos || line[from] == '#') {
            return out;
        }
        line.remove_prefix(from);
        const std::size_t to = line[0] == '"' ? end_of_quoted(line) : std::min(line.find_first_of(" \t\r#"), line.size());
        out.push_back(line.substr(0, to));
        line.remove_prefix(to);
    }
}

std::string unquoted(std::string_view quoted) {
    std::string out;
    quoted = quoted.substr(1, quoted.size() - 2);
    for (std::size_t i = 0; i < quoted.size(); i++) {
        const bool special = quoted[i] == '\\' && i + 1 < quoted.size();
        i += special ? 1 : 0;
        out += special && quoted[i] == 'n' ? '\n' : quoted[i];
    }
    return out;
}

std::optional<std::int64_t> whole(std::string_view text) {
    const bool minus = text.starts_with('-');
    text.remove_prefix(minus ? 1 : 0);
    const bool hex = text.starts_with("0x");
    text.remove_prefix(hex ? 2 : 0);
    std::uint32_t number = 0;
    const auto [end, problem] = std::from_chars(text.data(), text.data() + text.size(), number, hex ? 16 : 10);
    if (problem != std::errc() || end != text.data() + text.size() || text.empty()) {
        return std::nullopt;
    }
    return minus ? -std::int64_t{number} : std::int64_t{number};
}

std::uint32_t small_number(std::string_view text, std::uint32_t most, const char *what) {
    const auto number = whole(text);
    if (!number || *number < 0 || *number > most) {
        throw Wrong("\"" + std::string(text) + "\" is not " + what);
    }
    return static_cast<std::uint32_t>(*number);
}

Value constant(std::string_view text) {
    if (const auto number = whole(text)) {
        if (*number < INT32_MIN) {
            throw Wrong("\"" + std::string(text) + "\" is too large a number");
        }
        return {kWhole << 16, static_cast<std::uint32_t>(*number)};
    }
    // (a float in the C locale: from_chars for floats is not in every library the port is built with)
    const std::string copy(text);
    if (copy.empty() || copy.find_first_not_of("0123456789.e+-") != std::string::npos) {
        throw Wrong("\"" + copy + "\" is not a value");
    }
    char *end = nullptr;
    const float f = std::strtof(copy.c_str(), &end);
    if (*end != 0 || !std::isfinite(f)) {
        throw Wrong("\"" + copy + "\" is not a value");
    }
    std::uint32_t bits;
    std::memcpy(&bits, &f, sizeof(bits));
    return {kFloat << 16, bits};
}

Value variable(std::string_view text, const OwnMapWords *own) {
    const std::string whole_text(text);
    const bool answer = text.starts_with('>');
    text.remove_prefix(answer ? 1 : 0);
    const std::size_t dot = text.find('.'), open = text.find('[');
    if (dot == std::string_view::npos || open == std::string_view::npos || open < dot || !text.ends_with(']')) {
        throw Wrong("\"" + whole_text + "\" is not a variable (local.s32[0])");
    }
    const std::string_view name = text.substr(0, dot);
    const auto type = place_in(kTypes, text.substr(dot + 1, open - dot - 1));
    const std::string_view where = text.substr(open + 1, text.size() - open - 2);
    if (!type) {
        throw Wrong("\"" + whole_text + "\": its type is none of s8 u8 s16 u16 s32 u32 f32");
    }
    std::uint32_t kind = 0, block = 0, most = 0xFFFF;
    if (name == "local" || name == "shared") {
        kind = name == "local" ? kLocal : kShared;
        most = (name == "local" ? kLocalSize : kSharedSize) - 4; // (it is read four bytes at a time at most)
    } else if (name == "here") {
        if (own == nullptr) {
            throw Wrong("\"here\" is only for a map of a mod's own");
        }
        const std::uint32_t at = small_number(where, kMapFlagsSize - 1, "one of the map's 64 bytes");
        return {*type << 16 | kMapFlags << 8 | kGame | (answer ? kAnswer : 0), static_cast<std::uint32_t>(own->map) * kMapFlagsSize + at};
    } else {
        kind = kGame;
        const auto *named = std::find_if(std::begin(kGameBlocks), std::end(kGameBlocks), [&](const auto &b) { return b.second == name; });
        if (named != std::end(kGameBlocks)) {
            block = named->first;
        } else if (name.starts_with("game")) {
            block = small_number(name.substr(4), kGameBlockCount - 1, "one of game0 to game63");
        } else {
            throw Wrong("there are no variables \"" + std::string(name) + "\"");
        }
    }
    return {*type << 16 | block << 8 | kind | (answer ? kAnswer : 0), small_number(where, most, "a place in those variables")};
}

Value message(std::string_view quoted, const OwnMapWords *own) {
    if (own == nullptr || !own->message) {
        throw Wrong("text in quotes is only for a map of a mod's own");
    }
    const int number = own->message(unquoted(quoted));
    if (number <= 0) {
        throw Wrong("there is no room for more messages");
    }
    return {kWhole << 16, static_cast<std::uint32_t>(number)};
}

Value value_of(std::string_view text, const OwnMapWords *own) {
    if (text.starts_with('"')) {
        return message(text, own);
    }
    if (own != nullptr && own->item && text.find('/') != std::string_view::npos) {
        const int item = own->item(std::string(text));
        if (item < 0) {
            throw Wrong("there is no item \"" + std::string(text) + "\": the mod that has it is not on");
        }
        return {kWhole << 16, static_cast<std::uint32_t>(item)};
    }
    const bool number = !text.empty() && std::string_view("0123456789-.").find(text[0]) != std::string_view::npos;
    return number ? constant(text) : variable(text, own);
}

class Writer {
public:
    explicit Writer(const OwnMapWords *own) : own_(own) {}

    Blob write(std::string_view text) {
        int line_number = 0;
        try {
            while (!text.empty()) {
                const std::size_t end = std::min(text.find('\n'), text.size());
                line_number++;
                write_line(pieces_of(text.substr(0, end)));
                text.remove_prefix(std::min(end + 1, text.size()));
            }
            line_number = 0;
            if (!ended_) {
                throw Wrong("the last script has no \"end\"");
            }
        } catch (const Wrong &wrong) {
            throw Wrong((line_number > 0 ? "line " + std::to_string(line_number) + ": " : "") + wrong.what());
        }
        words_.push_back(kLabel << 16 | kLastLabel);
        words_.push_back(kEnd << 16);
        join();
        Blob out(words_.size() * 4);
        for (std::size_t i = 0; i < words_.size(); i++) {
            put32(out, i * 4, words_[i]);
        }
        out.resize((out.size() + 15) / 16 * 16);
        return out;
    }

private:
    using Pieces = std::span<const std::string_view>;

    struct Jump {
        std::string label;
        std::size_t word, from; // where its distance goes, and what it is counted from
        bool is_if;
    };

    void write_line(const std::vector<std::string_view> &pieces) {
        if (pieces.empty()) {
            return;
        }
        const std::string_view first = pieces[0];
        const Pieces rest = Pieces(pieces).subspan(1);
        if (pieces.size() == 1 && first.size() > 1 && first.ends_with(':')) {
            if (!labels_.emplace(first.substr(0, first.size() - 1), words_.size()).second) {
                throw Wrong("a second \"" + std::string(first) + "\"");
            }
            return;
        }
        if (first == "script") {
            write_script(rest);
            return;
        }
        if (words_.empty()) {
            throw Wrong("before the first \"script\"");
        }
        ended_ = first == "end" || first == "jump";
        constexpr std::pair<std::string_view, std::uint32_t> kAlone[] = {{"end", kEnd}, {"together", kTogether}, {"start", kStart}};
        for (const auto &[name, word] : kAlone) {
            if (first == name) {
                want(rest.empty(), "nothing goes after it");
                words_.push_back(word << 16);
                return;
            }
        }
        if (first == "jump") {
            want(rest.size() == 1, "\"jump\" wants a label");
            words_.push_back(kJump << 16);
            jumps_.push_back({std::string(rest[0]), words_.size() - 1, words_.size(), false});
        } else if (first == "if") {
            write_if(rest);
        } else if (pieces.size() >= 3 && pieces[1] == "=") {
            write_set(pieces);
        } else {
            write_command(first, rest);
        }
    }

    Value value(std::string_view text) const { return value_of(text, own_); }

    static void want(bool holds, const char *otherwise) {
        if (!holds) {
            throw Wrong(otherwise);
        }
    }

    void push(const Value &value) {
        words_.push_back(value.kind);
        words_.push_back(value.value);
    }

    void write_script(Pieces rest) {
        want(rest.size() == 1, "\"script\" wants a number");
        want(words_.empty() || ended_, "the script before it has no \"end\"");
        const std::uint32_t number = small_number(rest[0], 0x7FFF, "a script's number");
        want(number != 0 && number != kLastLabel, "a script may not have that number");
        words_.push_back(kLabel << 16 | number);
        ended_ = false;
    }

    void write_if(Pieces rest) {
        want(rest.size() >= 2 && rest[rest.size() - 2] == "else", "\"if\" wants \"else\" and a label at its end");
        const std::string label(rest.back());
        rest = rest.first(rest.size() - 2);
        const std::size_t head = words_.size();
        std::string_view join;
        std::uint32_t count = 0;
        words_.insert(words_.end(), 2, 0);
        while (!rest.empty()) {
            want(rest.size() >= 3, "\"if\" wants questions like: local.s32[0] == 1");
            const auto comparison = place_in(kComparisons, rest[1]);
            want(comparison.has_value(), "\"if\" compares with == != > < >= <=");
            push(value(rest[0]));
            words_.push_back(*comparison);
            push(value(rest[2]));
            count++;
            rest = rest.subspan(3);
            if (!rest.empty()) {
                want(rest[0] == "and" || rest[0] == "or", "\"and\" or \"or\" goes between questions");
                want(join.empty() || join == rest[0], "\"and\" and \"or\" in one \"if\"");
                join = rest[0];
                rest = rest.subspan(1);
            }
        }
        want(count > 0 && count <= kMostQuestions, "\"if\" wants 1 to 32 questions");
        words_[head] = kIf << 16 | count << 8 | (join == "and" ? 1 : 0);
        jumps_.push_back({label, head + 1, words_.size(), true});
    }

    void write_set(const std::vector<std::string_view> &pieces) {
        const std::size_t head = words_.size();
        const Value target = value(pieces[0]);
        want((target.kind & 0xFF) != kConstant && (target.kind & kAnswer) == 0, "only a variable can be set");
        words_.push_back(0);
        push(target);
        push(value(pieces[2]));
        for (std::size_t i = 3; i < pieces.size(); i += 2) {
            const auto operation = place_in(kOperators, pieces[i]);
            want(operation && i + 1 < pieces.size(), "wants + - * / % << >> & | between values");
            want(target.kind >> 16 != kFloat || *operation < 4, "a float has only + - * /");
            words_.push_back(*operation << 8 | kSetOperator);
            push(value(pieces[i + 1]));
        }
        words_.push_back(kSetEnd);
        words_[head] = kSet << 16 | static_cast<std::uint32_t>(words_.size() - head - 1);
    }

    void write_command(std::string_view name, Pieces rest) {
        std::uint32_t number = 0;
        if (name == "command") {
            want(!rest.empty(), "\"command\" wants a number");
            number = small_number(rest[0], 298, "a command's number");
            rest = rest.subspan(1);
        } else {
            const auto *known = std::find_if(std::begin(kCommands), std::end(kCommands), [&](const Command &c) { return c.name == name; });
            if (known == std::end(kCommands)) {
                throw Wrong("there is no command \"" + std::string(name) + "\"");
            }
            number = known->number;
        }
        want(rest.size() <= kMostArguments, "more than 16 values");
        words_.push_back(number << 16 | static_cast<std::uint32_t>(rest.size()));
        for (const std::string_view piece : rest) {
            push(value(piece));
        }
    }

    void join() {
        for (const Jump &jump : jumps_) {
            const auto found = labels_.find(jump.label);
            if (found == labels_.end()) {
                throw Wrong("there is no label \"" + jump.label + "\"");
            }
            const auto distance = static_cast<std::int64_t>(found->second) - static_cast<std::int64_t>(jump.from);
            if (jump.is_if) {
                want(distance >= 0, "\"if\" can only go on to a label below it");
                words_[jump.word] = static_cast<std::uint32_t>(distance);
            } else {
                want(distance >= INT16_MIN && distance <= INT16_MAX, "a jump too far");
                words_[jump.word] |= static_cast<std::uint32_t>(distance) & 0xFFFF;
            }
        }
    }

    const OwnMapWords *own_;
    std::vector<std::uint32_t> words_;
    std::map<std::string, std::size_t, std::less<>> labels_;
    std::vector<Jump> jumps_;
    bool ended_ = true;
};

template <typename Make> auto tried(Make make, std::string *error) -> std::optional<decltype(make())> {
    try {
        return make();
    } catch (const Wrong &wrong) {
        if (error != nullptr) {
            *error = wrong.what();
        }
        return std::nullopt;
    }
}

} // namespace

std::optional<Blob> script_from_text(std::string_view text, std::string *error, const OwnMapWords *own) {
    return tried([&] { return Writer(own).write(text); }, error);
}

std::optional<std::string> script_to_text(std::span<const std::uint8_t> script, std::string *error) {
    return tried([&] { return Teller(script).tell(); }, error);
}

} // namespace port::map
