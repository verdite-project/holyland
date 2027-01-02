#include <doctest/doctest.h>

int main() {
    for (const auto &each : doctest_small::cases())
        each.run();
    std::printf("%zu cases, %d checks failed\n", doctest_small::cases().size(), doctest_small::failed);
    return doctest_small::failed == 0 ? 0 : 1;
}
