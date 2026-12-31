// SPDX-License-Identifier: GPL-2.0-only
// Host test of the update check. With an argument, reads GitHub's answer in that file:
//   gcc -c lib/libultrahand/common/cJSON.c -o cJSON.o
//   g++ -std=gnu++20 -Ilib/libultrahand/common tests/release_test.cpp cJSON.o -o release_test
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "../source/release.hpp"

static std::string answer(const std::string& tag, const std::string& name, const std::string& url,
                          const std::string& digest, const std::string& size = "626749") {
    return R"({"tag_name":")" + tag + R"(","assets":[{"name":"other.zip"},{"name":")" + name +
        R"(","browser_download_url":")" + url + R"(","digest":")" + digest + R"(","size":)" + size + "}]}";
}

int main(int argc, char** argv) {
    Release r;
    if (argc > 1) {
        std::ifstream file(argv[1]);
        const std::string json{std::istreambuf_iterator<char>(file), {}};
        const bool ok = parseRelease(json, r);
        std::printf("usable %d version %s size %llu sha256 %s\n%s\n", ok, r.version.c_str(),
                    static_cast<unsigned long long>(r.size), r.sha256.c_str(), r.url.c_str());
        return 0;
    }
    assert(isNewer("0.2.1", "0.2.0") && isNewer("0.10.0", "0.9.9") && isNewer("1.0.0", "0.9.9"));
    assert(!isNewer("0.2.0", "0.2.0") && !isNewer("0.1.9", "0.2.0") && !isNewer("0.9.9", "0.10.0"));
    for (const char* bad : {"", "1", "1.2", "1.2.3.4", "v1.2.3", "1.2.3-beta", "1..3", "-1.2.3", "9999999.0.0"})
        assert(!isNewer(bad, "0.0.0"));

    const std::string name = "kaihen-reload.ovl", hash(64, 'a'), digest = "sha256:" + hash;
    const std::string url = "https://github.com/" RELOAD_REPOSITORY "/releases/download/0.3.0/" + name;
    assert(parseRelease(answer("0.3.0", name, url, digest), r));
    assert(r.version == "0.3.0" && r.url == url && r.sha256 == hash && r.size == 626749);
    assert(!parseRelease(answer("0.3.0", "kaihen-reload.zip", url, digest), r));
    assert(!parseRelease(answer("0.3.0", name, "https://example.com/" + name, digest), r));
    assert(!parseRelease(answer("0.3.0", name, "http" + url.substr(5), digest), r));
    assert(!parseRelease(answer("0.3.0", name, url, ""), r));
    assert(!parseRelease(answer("0.3.0", name, url, "sha256:abc"), r));
    assert(!parseRelease(answer("0.3.0", name, url, digest, "0"), r));
    assert(!parseRelease(answer("0.3.0", name, url, digest, "99999999"), r));
    assert(!parseRelease(answer("latest", name, url, digest), r));
    for (const char* bad : {"", "{", "[]", "null", "{\"message\":\"API rate limit exceeded\"}",
                            "{\"tag_name\":\"0.3.0\"}", "{\"tag_name\":3,\"assets\":{}}"})
        assert(!parseRelease(bad, r));
    std::puts("release ok");
}
