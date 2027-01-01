// SPDX-License-Identifier: GPL-2.0-only
// Host test of the kaiHEN installation, run by tests/package_test.py with the release's zip:
//   package_test ZIP VERSION SD_ROOT [cancel]
#include "../source/package.hpp"
#include <cstdio>

int main(int argc, char** argv) {
    std::atomic<bool> cancel{argc > 4};
    std::atomic<int> percent{0};
    const std::string root = argv[3];
    const auto result = installKaihen(argv[1], argv[2], root, root + "/work", cancel, percent);
    std::printf("%d\n", static_cast<int>(result));
}
