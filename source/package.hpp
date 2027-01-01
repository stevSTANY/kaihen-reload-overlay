// SPDX-License-Identifier: GPL-2.0-only
// Installs kaiHEN from its release zip, as kaihen-updater does. Also built on the host.
#pragma once
#include <atomic>
#include <string>

enum class PackageResult {
    Installed,
    Cancelled,
    Damaged,     ///< Not a kaiHEN release of that version, or a broken zip.
    SdCard,      ///< Could not write. The installed files are as they were.
};

/// Unpacks kaiHEN into work_folder, and then moves it over the one on the SD
/// card. Hbmenu and the apps of the release, the plugins' settings and
/// kaihen/config stay as they are. cancel counts until the first file is
/// replaced; a failure after that puts the old files back. work_folder, which must hold nothing else, is deleted.
PackageResult installKaihen(const std::string& zip_path, const std::string& version,
                            const std::string& sd_root, const std::string& work_folder,
                            const std::atomic<bool>& cancel,
                            std::atomic<int>& percent);

/// The version in a system.json, or nothing.
std::string systemVersion(const std::string& json);

/// Deletes a folder and all that is in it.
void removeTree(const std::string& path);
