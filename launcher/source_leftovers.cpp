// The files an older release left in content/src (source_leftovers.h)
#include "source_leftovers.h"

#include <optional>
#include <set>
#include <string_view>
#include <system_error>

#include "launcher_files.h"

namespace launcher {

namespace {

std::string lower_ascii(std::string text) {
    for (char &c : text)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return text;
}

// the manifest's paths in lower case ("sha256  path" a line, or "sha256 *path" from Windows' sha256sum); nullopt when
// a line is not one, or the last is cut short: what it does not list would be taken for a leftover
std::optional<std::set<std::string>> manifest_paths(std::string_view text) {
    constexpr std::size_t kHash = 64;
    std::set<std::string> paths;
    while (!text.empty()) {
        std::size_t end = text.find('\n');
        if (end == std::string_view::npos)
            return std::nullopt;
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end + 1);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        if (line.size() <= kHash + 2 || line.find_first_not_of("0123456789abcdef") != kHash || line[kHash] != ' ' ||
            (line[kHash + 1] != ' ' && line[kHash + 1] != '*'))
            return std::nullopt;
        std::string_view path = line.substr(kHash + 2);
        if (path.substr(0, 2) == "./")
            path.remove_prefix(2);
        paths.insert(lower_ascii(std::string(path)));
    }
    return paths;
}

} // namespace

Leftovers remove_source_leftovers(const fs::path &content) {
    Leftovers leftovers;
    auto listed = manifest_paths(read_file(content / "manifest.txt").value_or(""));
    if (!listed || listed->count("src/cmakelists.txt") == 0)
        return leftovers;
    const fs::path source = content / "src";
    std::vector<fs::path> found;
    std::error_code error;
    for (fs::recursive_directory_iterator it(source, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (it->is_symlink(ignored) || it->is_directory(ignored)) // (the manifest lists no links)
            continue;
        if (listed->count(lower_ascii("src/" + it->path().lexically_relative(source).generic_u8string())) == 0)
            found.push_back(it->path());
    }
    if (error)
        leftovers.kept.push_back(source.u8string() + ": " + error.message());
    for (const fs::path &file : found) {
        const std::string name = "src/" + file.lexically_relative(source).generic_u8string();
        // (remove_tree takes a file too, a read-only one as well)
        if (std::string why = remove_tree(file); why.empty())
            leftovers.removed.push_back(name);
        else
            leftovers.kept.push_back(why);
    }
    return leftovers;
}

} // namespace launcher
