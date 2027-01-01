// SPDX-License-Identifier: GPL-2.0-only
#include "updater.hpp"
#include "package.hpp"

#include <sys/stat.h>
#include <cstring>
#include <memory>
#include <new>

extern "C" {
#include "http.h"
}

namespace {

constexpr const char* OverlayPath = "sdmc:/switch/.overlays/kaihen-reload.ovl";
constexpr const char* WorkFolder = "sdmc:/config/kaihen-reload";
constexpr const char* NewPath = "sdmc:/config/kaihen-reload/update.tmp";
constexpr const char* OldPath = "sdmc:/config/kaihen-reload/previous.ovl";
constexpr const char* ZipPath = "sdmc:/config/kaihen-reload/kaihen.zip";
constexpr const char* UnpackFolder = "sdmc:/config/kaihen-reload/kaihen";
constexpr size_t MaxAnswer = 256 * 1024;

/// As small as Ultrahand's: the overlay shares its memory with the loader.
constexpr SocketInitConfig SocketConfig = {
    .tcp_tx_buf_size = 16 * 1024,
    .tcp_rx_buf_size = 32 * 1024,
    .tcp_tx_buf_max_size = 64 * 1024,
    .tcp_rx_buf_max_size = 128 * 1024,
    .udp_tx_buf_size = 512,
    .udp_rx_buf_size = 512,
    .sb_efficiency = 1,
    .bsd_service_type = BsdServiceType_Auto,
};

bool isOnline() {
    if (R_FAILED(nifmInitialize(NifmServiceType_User))) return false;
    NifmInternetConnectionType type;
    u32 strength = 0;
    NifmInternetConnectionStatus status;
    const bool online = R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status)) &&
        status == NifmInternetConnectionStatus_Connected;
    nifmExit();
    return online;
}

}  // namespace

struct Updater::Download {
    Updater* updater;
    std::FILE* file;
    u64 size;
    Sha256Context hash;
    bool write_failed;
};

void Updater::start(State state) {
    if (busy()) return;
    join();
    m_abort = false;
    m_percent = 0;
    m_error = Error::None;
    m_state = state;
    const auto body = [](void* self) { static_cast<Updater*>(self)->run(); };
    if (R_SUCCEEDED(threadCreate(&m_thread, body, this, nullptr, 0x10000, 0x2c, -2))) {
        if (R_SUCCEEDED(threadStart(&m_thread))) {
            m_made = true;
            return;
        }
        threadClose(&m_thread);
    }
    m_error = Error::Memory;
    m_state = State::Failed;
}

void Updater::join() {
    if (!m_made) return;
    threadWaitForExit(&m_thread);
    threadClose(&m_thread);
    m_made = false;
}

void Updater::stop() {
    m_abort = true;
    join();
}

void Updater::run() {
    State next = State::Installed;
    Error error = Error::Offline;
    if (isOnline() && R_SUCCEEDED(socketInitialize(&SocketConfig))) {
        error = m_state == State::Checking ? checkRelease(next) : installRelease();
        socketExit();
    }
    m_error = error;
    m_state = error == Error::None ? next : State::Failed;
}

Updater::Error Updater::get(const char* url, bool (*sink)(void*, const void*, size_t), void* context) {
    char error[256] = "";  // Only in English: the overlay has its own texts.
    return httpGet(url, sink, context, error, sizeof(error)) ? Error::None : Error::Server;
}

Updater::Error Updater::checkRelease(State& next) {
    struct Answer {
        Updater* updater;
        std::string text;
    } answer = {this, {}};
    const auto sink = [](void* context, const void* bytes, size_t size) {
        auto* out = static_cast<Answer*>(context);
        if (out->updater->m_abort || size > MaxAnswer - out->text.size()) return false;
        out->text.append(static_cast<const char*>(bytes), size);
        return true;
    };
    const Error error = get(m_source.latest, sink, &answer);
    if (error != Error::None) return error;
    Release release;
    // A latest release that has no file for this updater is not an update.
    const bool usable = parseRelease(answer.text, m_source, release);
    if (!usable && release.version.empty()) return Error::Server;
    m_release = release;
    VersionParts parts;
    const bool newer = !parseVersion(m_installed, parts) || isNewer(release.version, m_installed);
    next = usable && newer ? State::Available : State::Current;
    return Error::None;
}

Updater::Error Updater::installRelease() {
    mkdir("sdmc:/config", 0777);
    mkdir(WorkFolder, 0777);
    const bool overlay = &m_source == &OverlayReleases;
    const char* path = overlay ? NewPath : ZipPath;
    Error error = download(path);
    if (error == Error::None) error = overlay ? replaceOverlay() : replaceKaihen();
    std::remove(path);
    return error;
}

Updater::Error Updater::download(const char* path) {
    std::unique_ptr<Download> download(new (std::nothrow) Download{});
    if (!download) return Error::Memory;
    download->updater = this;
    download->file = std::fopen(path, "wb");
    if (!download->file) return Error::SdCard;
    sha256ContextCreate(&download->hash);

    const auto sink = [](void* context, const void* bytes, size_t size) {
        auto* d = static_cast<Download*>(context);
        const Release& release = d->updater->m_release;
        if (d->updater->m_abort || size > release.size - d->size) return false;
        if (std::fwrite(bytes, 1, size, d->file) != size) {
            d->write_failed = true;
            return false;
        }
        sha256ContextUpdate(&d->hash, bytes, size);
        d->size += size;
        d->updater->m_percent = static_cast<int>(d->size * 100 / release.size);
        return true;
    };
    Error error = get(m_release.url.c_str(), sink, download.get());
    if (std::fclose(download->file)) download->write_failed = true;
    if (download->write_failed) error = Error::SdCard;

    if (error == Error::None) {
        u8 hash[SHA256_HASH_SIZE];
        char hex[2 * SHA256_HASH_SIZE + 1];
        sha256ContextGetHash(&download->hash, hash);
        for (size_t i = 0; i < sizeof(hash); i++) std::snprintf(hex + 2 * i, 3, "%02x", hash[i]);
        if (download->size != m_release.size || m_release.sha256 != hex) error = Error::Damaged;
    }
    return error == Error::None && m_abort ? Error::Server : error;
}

Updater::Error Updater::replaceKaihen() {
    m_percent = 0;
    m_state = State::Unpacking;
    switch (installKaihen(ZipPath, m_release.version, "sdmc:", UnpackFolder, m_abort, m_percent)) {
    case PackageResult::Installed: return Error::None;
    case PackageResult::SdCard: return Error::SdCard;
    case PackageResult::Damaged: return Error::Damaged;
    default: return Error::Server;
    }
}

Updater::Error Updater::replaceOverlay() {
    // What nx-ovlloader wants: an NRO, with a signature at its end.
    u8 start[0x14] = {};
    char end[5] = {};
    std::FILE* file = std::fopen(NewPath, "rb");
    if (!file) return Error::SdCard;
    const bool read = std::fread(start, 1, sizeof(start), file) == sizeof(start) &&
        !std::fseek(file, -static_cast<long>(sizeof(end)), SEEK_END) &&
        std::fread(end, 1, sizeof(end), file) == sizeof(end);
    std::fclose(file);
    if (!read || std::memcmp(start + 0x10, "NRO0", 4) || std::memcmp(end, "ULTR2", sizeof(end)))
        return Error::Damaged;

    // The loader read all of the open overlay's file: it can be replaced. A
    // rename does not replace a file on the SD card, so the old one goes first.
    std::remove(OldPath);
    struct stat info;
    const bool had_old = !stat(OverlayPath, &info);
    if (had_old && std::rename(OverlayPath, OldPath)) return Error::SdCard;
    if (std::rename(NewPath, OverlayPath)) {
        if (had_old) std::rename(OldPath, OverlayPath);
        return Error::SdCard;
    }
    std::remove(OldPath);
    return Error::None;
}
