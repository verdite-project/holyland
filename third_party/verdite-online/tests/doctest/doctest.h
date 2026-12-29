// The few of doctest's macros these tests use (the tests are Verdite1's, written for doctest, which Holyland does not
// have): every case runs, each failed check is printed, and the program fails if any did.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace doctest_small {
struct Case {
    const char *name;
    void (*run)();
};
inline std::vector<Case> &cases() {
    static std::vector<Case> all;
    return all;
}
inline int failed = 0;
struct Add {
    Add(const char *name, void (*run)()) { cases().push_back({name, run}); }
};
inline bool check(bool passed, const char *what, const char *file, int line) {
    if (!passed) {
        std::printf("%s:%d: %s\n", file, line, what);
        ++failed;
    }
    return passed;
}
} // namespace doctest_small

#define DOCTEST_JOIN2(a, b) a##b
#define DOCTEST_JOIN(a, b) DOCTEST_JOIN2(a, b)
#define TEST_CASE(name)                                                                                               \
    static void DOCTEST_JOIN(case_, __LINE__)();                                                                       \
    static const doctest_small::Add DOCTEST_JOIN(add_, __LINE__)(name, DOCTEST_JOIN(case_, __LINE__));                  \
    static void DOCTEST_JOIN(case_, __LINE__)()
#define CHECK(...) doctest_small::check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)
#define CHECK_FALSE(...) doctest_small::check(!static_cast<bool>(__VA_ARGS__), "not " #__VA_ARGS__, __FILE__, __LINE__)
#define REQUIRE(...)                                                                                                  \
    do {                                                                                                              \
        if (!CHECK(__VA_ARGS__))                                                                                      \
            std::exit(1);                                                                                             \
    } while (0)
