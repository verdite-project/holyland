#include "text_entry.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace ui {

namespace {

// whether a byte goes on with a letter begun before it (UTF-8)
bool continues(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

} // namespace

void TextEntry::begin(const char *field, std::string text, Look look, std::size_t most_bytes, Done done) {
    field_ = field;
    text_ = std::move(text);
    look_ = look;
    most_bytes_ = most_bytes;
    done_ = std::move(done);
}

void TextEntry::type(std::string_view utf8) {
    if (!active())
        return;
    std::string typed;
    std::copy_if(utf8.begin(), utf8.end(), std::back_inserter(typed),
                 [](char c) { return static_cast<unsigned char>(c) >= 0x20 && c != 0x7F; });
    if (text_.size() + typed.size() <= most_bytes_)
        text_ += typed;
}

void TextEntry::erase() {
    while (!text_.empty() && continues(text_.back()))
        text_.pop_back();
    if (!text_.empty())
        text_.pop_back();
}

void TextEntry::accept() {
    if (!active())
        return;
    const Done done = std::move(done_);
    const std::string text = std::move(text_);
    end(); // (done may begin the next line)
    done(text);
}

void TextEntry::cancel() { end(); }

void TextEntry::end() {
    field_ = nullptr;
    text_.clear();
    done_ = nullptr;
}

std::string TextEntry::shown() const {
    if (look_ == Look::plain)
        return text_ + "_";
    return std::string(std::size_t(std::count_if(text_.begin(), text_.end(), [](char c) { return !continues(c); })), '*') +
           "_";
}

TextEntry &text_entry() {
    static TextEntry entry;
    return entry;
}

} // namespace ui
