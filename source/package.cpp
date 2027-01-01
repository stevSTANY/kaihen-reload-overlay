// SPDX-License-Identifier: GPL-2.0-only
// After kaihen-updater's update.c (GPL-2.0).
#include "package.hpp"

#include <cJSON.h>
#include <dirent.h>
#include <minizip/unzip.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {

constexpr size_t CopySize = 0x8000;
constexpr size_t MaxName = 256;
constexpr size_t MaxFiles = 4096;
constexpr size_t MaxSystemFile = 0x10000;
constexpr const char* ZipFolder = "sdcard/";
constexpr const char* SystemFile = "kaihen/system.json";
constexpr const char* HenFile = "kaihen/bin/hen/main";
constexpr const char* Plugins = "kaihen/plugins/";
/// Loaders read the bootstrap in either place: both get it.
constexpr const char* Bootstraps[] = {"kaihen/bin/bootstrap.bin", "kaihen/bootstrap.bin"};

using File = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;
using Names = std::vector<std::string>;

File openFile(const std::string& path, const char* mode) {
    return File(std::fopen(path.c_str(), mode), std::fclose);
}

bool exists(const std::string& path) {
    struct stat info;
    return !stat(path.c_str(), &info);
}

bool startsWith(const std::string& text, const char* start) { return text.rfind(start, 0) == 0; }

bool has(const Names& names, const std::string& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

/// Makes the folders of a file that is below root.
bool makeParents(const std::string& root, const std::string& name) {
    for (size_t at = name.find('/'); at != std::string::npos; at = name.find('/', at + 1)) {
        const std::string folder = root + "/" + name.substr(0, at);
        if (mkdir(folder.c_str(), 0777) && errno != EEXIST && !exists(folder)) return false;
    }
    return true;
}

/// A relative path that stays below the folder it is put in.
bool isSafe(const std::string& name) {
    if (name.empty() || name.size() >= MaxName || name.find_first_of("\\:*?\"<>|") != std::string::npos)
        return false;
    for (size_t at = 0; at <= name.size();) {
        const size_t end = std::min(name.find('/', at), name.size());
        const std::string part = name.substr(at, end - at);
        if (part.empty() || part == "." || part == "..") return false;
        at = end + 1;
    }
    return true;
}

/// What the user may have changed is only installed when it is missing.
bool isKept(const std::string& root, const std::string& name) {
    if (startsWith(name, "kaihen/config/")) return exists(root + "/" + name);
    if (!startsWith(name, Plugins)) return false;
    const size_t folder = name.find('/', std::strlen(Plugins));
    if (folder == std::string::npos) return false;
    // A plugin's flags/manual.flag turns it off: none means that it is on.
    if (name.compare(folder, 7, "/flags/") == 0) return exists(root + "/" + name.substr(0, folder));
    return name.compare(folder, std::string::npos, "/toolbox.json") == 0 && exists(root + "/" + name);
}

/// Whether every byte went to the file.
bool closeFile(File& file) { return !std::fclose(file.release()); }

PackageResult unpackFile(unzFile zip, const std::vector<std::string>& paths, char* buffer,
                         const std::atomic<bool>& cancel) {
    if (unzOpenCurrentFile(zip) != UNZ_OK) return PackageResult::Damaged;
    std::vector<File> files;
    PackageResult result = PackageResult::Installed;
    for (const std::string& path : paths) {
        files.push_back(openFile(path, "wb"));
        if (!files.back()) result = PackageResult::SdCard;
    }
    while (result == PackageResult::Installed) {
        const int size = unzReadCurrentFile(zip, buffer, CopySize);
        if (size < 0) result = PackageResult::Damaged;
        if (size <= 0) break;
        for (File& file : files)
            if (std::fwrite(buffer, 1, size, file.get()) != static_cast<size_t>(size))
                result = PackageResult::SdCard;
        if (cancel) result = PackageResult::Cancelled;
    }
    for (File& file : files)
        if (file && !closeFile(file) && result == PackageResult::Installed) result = PackageResult::SdCard;
    // Also checks the file's CRC.
    if (unzCloseCurrentFile(zip) != UNZ_OK && result == PackageResult::Installed)
        result = PackageResult::Damaged;
    return result;
}

PackageResult unpack(const std::string& zip_path, const std::string& sd_root,
                     const std::string& folder, Names& names, const std::atomic<bool>& cancel,
                     std::atomic<int>& percent) {
    std::unique_ptr<void, int (*)(unzFile)> zip(unzOpen64(zip_path.c_str()), unzClose);
    std::unique_ptr<char[]> buffer(new (std::nothrow) char[CopySize]);
    unz_global_info64 global;
    if (!zip || !buffer || unzGetGlobalInfo64(zip.get(), &global) != UNZ_OK ||
        global.number_entry > MaxFiles)
        return PackageResult::Damaged;
    for (size_t i = 0; i < global.number_entry; i++) {
        if (cancel) return PackageResult::Cancelled;
        percent = static_cast<int>(i * 100 / global.number_entry);
        char entry[2 * MaxName] = "";
        unz_file_info64 info;
        if ((i ? unzGoToNextFile(zip.get()) : unzGoToFirstFile(zip.get())) != UNZ_OK ||
            unzGetCurrentFileInfo64(zip.get(), &info, entry, sizeof(entry) - 1, nullptr, 0, nullptr, 0) !=
                UNZ_OK)
            return PackageResult::Damaged;
        std::string name = entry;
        if (name.empty() || name.back() == '/') continue;
        Names targets;
        if (name == "bootstrap.bin") {
            targets.assign(std::begin(Bootstraps), std::end(Bootstraps));
        } else if (startsWith(name, ZipFolder) && startsWith(name.substr(std::strlen(ZipFolder)), "kaihen/")) {
            targets.push_back(name.substr(std::strlen(ZipFolder)));
        } else {
            continue;
        }
        std::vector<std::string> paths;
        for (const std::string& target : targets) {
            if (info.size_filename >= sizeof(entry) - 1 || !isSafe(target) || has(names, target))
                return PackageResult::Damaged;
            if (isKept(sd_root, target)) continue;
            if (!makeParents(folder, target)) return PackageResult::SdCard;
            paths.push_back(folder + "/" + target);
            names.push_back(target);
        }
        if (paths.empty()) continue;
        const PackageResult result = unpackFile(zip.get(), paths, buffer.get(), cancel);
        if (result != PackageResult::Installed) return result;
    }
    return PackageResult::Installed;
}

std::string readText(const std::string& path, size_t limit) {
    File file = openFile(path, "rb");
    std::string text(file ? limit : 0, '\0');
    if (file) text.resize(std::fread(text.data(), 1, limit, file.get()));
    return text;
}

/// A rename does not replace a file on the SD card, so the old one goes first.
bool replaceFiles(const Names& names, const std::string& sd_root, const std::string& new_folder,
                  const std::string& old_folder, std::atomic<int>& percent) {
    const auto source = [&](size_t i) { return new_folder + "/" + names[i]; };
    const auto target = [&](size_t i) { return sd_root + "/" + names[i]; };
    const auto backup = [&](size_t i) { return old_folder + "/" + std::to_string(i); };
    if (mkdir(old_folder.c_str(), 0777)) return false;
    size_t done = 0;
    bool ok = true;
    for (; ok && done < names.size(); done++) {
        percent = static_cast<int>(done * 100 / names.size());
        ok = makeParents(sd_root, names[done]) &&
            (!exists(target(done)) || !std::rename(target(done).c_str(), backup(done).c_str())) &&
            !std::rename(source(done).c_str(), target(done).c_str());
    }
    while (!ok && done) {
        done--;
        if (exists(backup(done))) {
            std::remove(target(done).c_str());
            std::rename(backup(done).c_str(), target(done).c_str());
        } else if (!exists(source(done))) {
            std::remove(target(done).c_str());  // It was new, and is in place.
        }
    }
    return ok;
}

}  // namespace

std::string systemVersion(const std::string& json) {
    cJSON* root = cJSON_Parse(json.c_str());
    const cJSON* value = cJSON_GetObjectItemCaseSensitive(root, "version");
    const std::string version = cJSON_IsString(value) && value->valuestring ? value->valuestring : "";
    cJSON_Delete(root);
    return version;
}

void removeTree(const std::string& path) {
    for (;;) {
        // Deleting while reading a folder can skip entries: start again.
        std::string child;
        DIR* folder = opendir(path.c_str());
        if (!folder) break;
        while (const dirent* entry = readdir(folder)) {
            if (!std::strcmp(entry->d_name, ".") || !std::strcmp(entry->d_name, "..")) continue;
            child = path + "/" + entry->d_name;
            break;
        }
        closedir(folder);
        if (child.empty()) break;
        struct stat info;
        if (stat(child.c_str(), &info)) return;
        if (S_ISDIR(info.st_mode)) removeTree(child);
        else std::remove(child.c_str());
        if (exists(child)) return;
    }
    rmdir(path.c_str());
}

PackageResult installKaihen(const std::string& zip_path, const std::string& version,
                            const std::string& sd_root, const std::string& work_folder,
                            const std::atomic<bool>& cancel, std::atomic<int>& percent) {
    const std::string new_folder = work_folder + "/new", old_folder = work_folder + "/old";
    removeTree(work_folder);
    Names names;
    PackageResult result = mkdir(work_folder.c_str(), 0777) || mkdir(new_folder.c_str(), 0777)
        ? PackageResult::SdCard : unpack(zip_path, sd_root, new_folder, names, cancel, percent);
    if (result == PackageResult::Installed &&
        (!has(names, HenFile) || !has(names, Bootstraps[0]) || !has(names, SystemFile) ||
         systemVersion(readText(new_folder + "/" + SystemFile, MaxSystemFile)) != version))
        result = PackageResult::Damaged;
    if (result == PackageResult::Installed && cancel) result = PackageResult::Cancelled;
    if (result == PackageResult::Installed) {
        // The version last: after a power cut the update is offered again.
        std::iter_swap(std::find(names.begin(), names.end(), SystemFile), names.end() - 1);
        if (!replaceFiles(names, sd_root, new_folder, old_folder, percent)) result = PackageResult::SdCard;
    }
    removeTree(work_folder);
    return result;
}
