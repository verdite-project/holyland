// A line the player types into a row of the menu (a user name, a password): the row's action begins it, the menu's
// events write it (port/ui/player_ui.cpp), and Enter gives it back. One at a time. No SDL and no RmlUi here
// (tests/text_entry_test.cpp). On the menus' thread.
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace ui {

// What a controller steps through for a name, and for a co-op room's code (port/coop/coop_wire.cpp's letters)
inline constexpr std::string_view name_letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ";
inline constexpr std::string_view code_letters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

class TextEntry {
public:
    enum class Look { plain, hidden }; // hidden: a star for each letter
    using Done = std::function<void(const std::string &text)>;

    // `field`: whose line it is (field()), a name that outlives the entry
    // `letters`: the ASCII ones a controller steps through; empty: typed only
    void begin(const char *field, std::string text, Look look, std::size_t most_bytes, Done done, std::string_view letters = {});
    void type(std::string_view utf8); // (control characters, a pasted line's end among them, are left out)
    void erase();                     // the last letter
    // With a controller (has_letters()): the last letter changed for the one `by` places on, and one more like it added
    void step_letter(int by);
    void add_letter();
    bool has_letters() const { return !letters_.empty(); }
    void accept();                    // ends it: Done has the text
    void cancel();                    // ends it: nothing is done

    bool active() const { return field_ != nullptr; }
    // whether that field is being typed into now
    bool typing(std::string_view field) const { return active() && field == field_; }
    // the line as the row shows it, with the place typed at after it
    std::string shown() const;

private:
    void end();

    const char *field_ = nullptr; // (nullptr: none)
    std::string text_;
    Look look_ = Look::plain;
    std::size_t most_bytes_ = 0;
    Done done_;
    std::string_view letters_; // (outlives the entry)
};

// The menu's own
TextEntry &text_entry();

} // namespace ui
