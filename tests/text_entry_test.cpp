// text_entry_test.cpp: a line typed into a row of the menu (port/ui/text_entry.hpp)
#include <cstdio>
#include <string>

#include "text_entry.hpp"

using ui::TextEntry;

namespace {

int failures;

void check(bool good, const char *what) {
    if (!good) {
        std::printf("failed: %s\n", what);
        failures++;
    }
}

} // namespace

// A controller's way: letters stepped through, added and taken off
static void letters() {
    ui::TextEntry entry;
    std::string got;
    entry.begin("code", "", ui::TextEntry::Look::plain, 3, [&](const std::string &text) { got = text; }, "ABC");
    entry.step_letter(1);
    check(entry.shown() == "A_", "entry.shown() == 'A_'"); // (the first press gives a letter)
    entry.step_letter(-1);
    check(entry.shown() == "C_", "entry.shown() == 'C_'");
    entry.step_letter(1);
    entry.step_letter(1);
    entry.add_letter();
    entry.add_letter();
    entry.add_letter(); // (no room for it)
    check(entry.shown() == "BBB_", "entry.shown() == 'BBB_'");
    entry.erase();
    entry.type("z");
    entry.step_letter(1); // (none of its letters, and full: it stays)
    check(entry.shown() == "BBz_", "entry.shown() == 'BBz_'");
    entry.accept();
    check(got == "BBz" && !entry.has_letters(), "got == 'BBz' && !entry.has_letters()");
    entry.begin("name", "a", ui::TextEntry::Look::plain, 3, [](const std::string &) {});
    entry.step_letter(1);
    entry.add_letter();
    check(entry.shown() == "a_", "entry.shown() == 'a_'"); // (typed only)
}

int main() {
    letters();
    TextEntry entry;
    std::string got = "-";
    auto keep = [&got](const std::string &text) { got = text; };

    entry.type("x");
    entry.accept();
    check(!entry.active() && got == "-", "nothing typed into nothing");

    entry.begin("name", "Al", TextEntry::Look::plain, 8, keep);
    entry.type("é\n\t");
    check(entry.typing("name") && !entry.typing("password") && entry.shown() == "Alé_", "typed, control characters left out");
    entry.erase();
    check(entry.shown() == "Al_", "a letter of two bytes erased whole");
    entry.type("1234567");
    check(entry.shown() == "Al_", "past the most: not taken");
    entry.accept();
    check(got == "Al" && !entry.active(), "Enter gives it");

    entry.begin("password", "", TextEntry::Look::hidden, 64, keep);
    entry.erase();
    entry.type("pä");
    check(entry.shown() == "**_", "a star a letter");
    entry.cancel();
    check(got == "Al" && !entry.active(), "cancelled: nothing done");
    entry.begin("next", "", TextEntry::Look::plain, 8, keep);
    check(entry.shown() == "_", "nothing left of the last line");

    entry.begin("first", "a", TextEntry::Look::plain, 8,
                [&](const std::string &) { entry.begin("second", "", TextEntry::Look::hidden, 8, keep); });
    entry.accept();
    check(entry.typing("second"), "one line's end begins the next");
    std::printf("%d failures\n", failures);
    return failures != 0;
}
