// SPDX-License-Identifier: GPL-2.0-only
#include "updater.hpp"

#include <sys/stat.h>
#include <cstring>
#include <memory>
#include <new>

extern "C" {
#include "http.h"
}

namespace {

#ifndef RELOAD_LATEST_URL  // Another one tests an update before its release.
#define RELOAD_LATEST_URL "https://api.github.com/repos/" RELOAD_REPOSITORY "/releases/latest"
#endif
constexpr const char* LatestUrl = RELOAD_LATEST_URL;
constexpr const char* OverlayPath = "sdmc:/switch/.overlays/kaihen-reload.ovl";
constexpr const char* WorkFolder = "sdmc:/config/kaihen-reload";
constexpr const char* NewPath = "sdmc:/config/kaihen-reload/update.tmp";
constexpr const char* OldPath = "sdmc:/config/kaihen-reload/previous.ovl";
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
    u8 start[0x14];  ///< Up to the NRO's magic.
    char end[5];     ///< The signature that nx-ovlloader wants.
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
    const Error error = get(LatestUrl, sink, &answer);
    if (error != Error::None) return error;
    Release release;
    // A latest release that has no file for this updater is not an update.
    const bool usable = parseRelease(answer.text, release);
    if (!usable && release.version.empty()) return Error::Server;
    m_release = release;
    next = usable && isNewer(release.version, APP_VERSION) ? State::Available : State::Current;
    return Error::None;
}

Updater::Error Updater::installRelease() {
    mkdir("sdmc:/config", 0777);
    mkdir(WorkFolder, 0777);
    std::unique_ptr<Download> download(new (std::nothrow) Download{});
    if (!download) return Error::Memory;
    download->updater = this;
    download->file = std::fopen(NewPath, "wb");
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
        const auto* data = static_cast<const u8*>(bytes);
        for (size_t i = 0; i < size; i++) {
            const u64 at = d->size + i;
            if (at < sizeof(d->start)) d->start[at] = data[i];
            if (at + sizeof(d->end) >= release.size)
                d->end[at + sizeof(d->end) - release.size] = static_cast<char>(data[i]);
        }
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
        if (download->size != m_release.size || m_release.sha256 != hex ||
            std::memcmp(download->start + 0x10, "NRO0", 4) || std::memcmp(download->end, "ULTR2", 5))
            error = Error::Damaged;
    }
    if (error != Error::None || m_abort) {
        std::remove(NewPath);
        return error != Error::None ? error : Error::Server;
    }

    // The loader read all of the open overlay's file: it can be replaced. A
    // rename does not replace a file on the SD card, so the old one goes first.
    std::remove(OldPath);
    struct stat info;
    const bool had_old = !stat(OverlayPath, &info);
    if (had_old && std::rename(OverlayPath, OldPath)) {
        std::remove(NewPath);
        return Error::SdCard;
    }
    if (std::rename(NewPath, OverlayPath)) {
        if (had_old) std::rename(OldPath, OverlayPath);
        std::remove(NewPath);
        return Error::SdCard;
    }
    std::remove(OldPath);
    return Error::None;
}
