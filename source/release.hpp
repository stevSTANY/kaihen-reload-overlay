// SPDX-License-Identifier: GPL-2.0-only
// What GitHub says about the overlay's latest release. Also built on the host.
#pragma once
#include <cJSON.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>

#define RELOAD_REPOSITORY "stevSTANY/kaihen-reload-overlay"

struct Release {
    std::string version;
    std::string url;
    std::string sha256;  ///< Of the overlay's file, in lower case.
    uint64_t size = 0;
};

using VersionParts = std::array<unsigned long, 3>;

/// Reads "1.2.3" and nothing else.
inline bool parseVersion(const std::string& text, VersionParts& out) {
    const char* next = text.c_str();
    for (size_t i = 0; i < out.size(); i++) {
        if (*next < '0' || *next > '9') return false;
        char* end = nullptr;
        out[i] = std::strtoul(next, &end, 10);
        if (end - next > 6) return false;
        if (i + 1 < out.size() && *end++ != '.') return false;
        next = end;
    }
    return !*next;
}

inline bool isNewer(const std::string& version, const std::string& installed) {
    VersionParts a, b;
    return parseVersion(version, a) && parseVersion(installed, b) && a > b;
}

/// Finds the overlay's own file in GitHub's answer. A release without it, or
/// without its SHA-256, does not count: the zip also has a kaiHEN, which an
/// update of the overlay must not touch.
inline bool parseRelease(const std::string& json, Release& out) {
    constexpr const char* FileName = "kaihen-reload.ovl";
    constexpr const char* UrlStart = "https://github.com/" RELOAD_REPOSITORY "/releases/download/";
    constexpr double MaxSize = 8 * 1024 * 1024;
    const auto text = [](const cJSON* object, const char* key) {
        const cJSON* value = cJSON_GetObjectItemCaseSensitive(object, key);
        return std::string(cJSON_IsString(value) && value->valuestring ? value->valuestring : "");
    };
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) return false;
    out = {};
    out.version = text(root, "tag_name");
    VersionParts parts;
    bool found = false;
    const cJSON* asset = nullptr;
    if (parseVersion(out.version, parts)) {
        cJSON_ArrayForEach(asset, cJSON_GetObjectItemCaseSensitive(root, "assets")) {
            const std::string digest = text(asset, "digest");
            const cJSON* size = cJSON_GetObjectItemCaseSensitive(asset, "size");
            out.url = text(asset, "browser_download_url");
            if (text(asset, "name") != FileName || out.url.rfind(UrlStart, 0) != 0 ||
                digest.rfind("sha256:", 0) != 0 || digest.size() != 7 + 64 ||
                !cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > MaxSize)
                continue;
            out.sha256 = digest.substr(7);
            out.size = static_cast<uint64_t>(size->valuedouble);
            found = true;
            break;
        }
    }
    cJSON_Delete(root);
    return found;
}
