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

int main() {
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
