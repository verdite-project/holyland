// One file of another disc (port/include/port/disc_file.hpp), from extracted discs' folders made here: the name each
// release gives the opening, sectors read whole and past the end, and what is refused.
//
//   disc_file_test <folder to make them in>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "port/disc_file.hpp"

namespace fs = std::filesystem;

namespace {

int failed;

void check(const char *what, bool ok) {
    failed += !ok;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

void write(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

const char OPENING[] = "\\DATA\\KF4OP.PSS";

} // namespace

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    fs::path root = argv[1];
    fs::remove_all(root);
    const std::string movie = std::string(2048, 'a') + std::string(100, 'b');
    write(root / "jp" / "system.cnf", "BOOT2 = cdrom0:\\SLPS_250.57;1\r\n");
    write(root / "jp" / "data" / "kf4.dat", "x");
    write(root / "jp" / "data" / "kf4op.pss", movie);
    write(root / "eu" / "SYSTEM.CNF", "BOOT2 = cdrom0:\\SLES_509.20;1\r\n");
    write(root / "eu" / "DATA" / "KF4_ENG.DAT", "x");
    write(root / "eu" / "DATA" / "KF4OP_E.PSS", "english");
    write(root / "none" / "readme.txt", "x");

    auto japanese = port::DiscFile::open(root / "jp", DISC_LANGUAGE_JAPANESE, OPENING);
    check("the Japanese disc's opening, names in small letters", japanese && japanese->size() == movie.size());
    if (japanese) {
        std::vector<char> two(2 * 2048, 'z');
        check("both sectors read", japanese->read(0, 2, two.data()) && std::string(two.data(), movie.size()) == movie);
        check("the last one's rest is zeros", two[movie.size()] == 0 && two.back() == 0);
        check("the second alone", japanese->read(1, 1, two.data()) && two[0] == 'b' && two[100] == 0);
        check("past the end: refused", !japanese->read(1, 2, two.data()) && !japanese->read(3, 1, two.data()));
        check("a count that would wrap: refused", !japanese->read(1, UINT32_MAX, two.data()));
    }
    auto european = port::DiscFile::open(root / "eu", DISC_LANGUAGE_ENGLISH, OPENING);
    check("the European disc's English opening by its own name", european && european->size() == 7);
    check("a language the disc lacks: refused", !port::DiscFile::open(root / "jp", DISC_LANGUAGE_ENGLISH, OPENING));
    check("a file the disc lacks: refused",
          !port::DiscFile::open(root / "jp", DISC_LANGUAGE_JAPANESE, "\\DATA\\KF4ED.PSS"));
    check("a folder that is no disc: refused", !port::DiscFile::open(root / "none", DISC_LANGUAGE_ENGLISH, OPENING));
    check("a file that is no image: refused",
          !port::DiscFile::open(root / "none" / "readme.txt", DISC_LANGUAGE_ENGLISH, OPENING));
    check("nothing there: refused", !port::DiscFile::open(root / "gone.iso", DISC_LANGUAGE_ENGLISH, OPENING));
    japanese.reset(); // (Windows deletes no file that is open)
    european.reset();
    fs::remove_all(root);
    return failed ? 1 : 0;
}
