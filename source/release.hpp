// SPDX-License-Identifier: GPL-2.0-only
// What GitHub says about the latest release of the overlay or of kaiHEN. Also built on the host.
#pragma once
#include <cJSON.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>

#define RELOAD_REPOSITORY "stevSTANY/kaihen-reload-overlay"
#define KAIHEN_REPOSITORY "ouncebrew/kaihen"

#ifndef RELOAD_LATEST_URL  // Another one tests an update before its release.
#define RELOAD_LATEST_URL "https://api.github.com/repos/" RELOAD_REPOSITORY "/releases/latest"
#endif

struct Release {
    std::string version;
    std::string url;
    std::string sha256;  ///< Of the file, in lower case.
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

/// The overlay's own file. The zip beside it also has a kaiHEN, which an update
/// of the overlay must not touch.
inline bool isOverlayFile(std::string name, const std::string&) {
    return name == "kaihen-reload.ovl";
}

/// kaiHEN's zip, such as kaihen_1_0_0.zip for 1.0.0.
inline bool isKaihenFile(std::string name, const std::string& version) {
    for (char& c : name) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 'a' - 'A');
        if (c == '_' || c == '-') c = '.';
    }
    return name == "kaihen." + version + ".zip";
}

struct ReleaseSource {
    const char* latest;     ///< GitHub's answer about the latest release.
    const char* url_start;  ///< Of every file of its releases.
    bool (*is_file)(std::string name, const std::string& version);
    double max_size;
};

/// Finds the file to install in GitHub's answer. A release without it, or
/// without its SHA-256, does not count.
inline bool parseRelease(const std::string& json, const ReleaseSource& source, Release& out) {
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
            if (!source.is_file(text(asset, "name"), out.version) || out.url.rfind(source.url_start, 0) != 0 ||
                digest.rfind("sha256:", 0) != 0 || digest.size() != 7 + 64 ||
                !cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > source.max_size)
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

inline constexpr ReleaseSource OverlayReleases = {
    RELOAD_LATEST_URL,
    "https://github.com/" RELOAD_REPOSITORY "/releases/download/", isOverlayFile, 8.0 * 1024 * 1024};
inline constexpr ReleaseSource KaihenReleases = {
    "https://api.github.com/repos/" KAIHEN_REPOSITORY "/releases/latest",
    "https://github.com/" KAIHEN_REPOSITORY "/releases/download/", isKaihenFile, 128.0 * 1024 * 1024};
