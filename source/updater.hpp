// SPDX-License-Identifier: GPL-2.0-only
// Updates the overlay or kaiHEN from their GitHub releases, on a thread of its own.
#pragma once
#include <switch.h>
#include <atomic>
#include <cstdio>
#include "release.hpp"

class Updater {
public:
    enum class State { Idle, Checking, Current, Available, Downloading, Unpacking, Installed, Failed };
    enum class Error { None, Offline, Server, Damaged, SdCard, Memory };

    explicit Updater(const ReleaseSource& source) : m_source(source) {}
    /// installed is the version now, or nothing when it is not known.
    void check(const std::string& installed) {
        if (busy()) return;
        m_installed = installed;
        start(State::Checking);
    }
    /// Only when Available.
    void install() { start(State::Downloading); }
    /// Waits for the thread, which gives up at the next bytes. Files that are
    /// already being replaced are all replaced first.
    void stop();

    State state() const { return m_state; }
    bool busy() const { return state() == State::Checking || state() == State::Downloading ||
        state() == State::Unpacking; }
    // Set before the state that they belong to.
    Error error() const { return m_error; }
    const std::string& version() const { return m_release.version; }
    int percent() const { return m_percent; }

private:
    struct Download;
    void start(State state);
    void join();
    void run();
    Error checkRelease(State& next);
    Error installRelease();
    Error download(const char* path);
    Error replaceOverlay();
    Error replaceKaihen();
    Error get(const char* url, bool (*sink)(void*, const void*, size_t), void* context);

    const ReleaseSource& m_source;
    std::string m_installed;
    Thread m_thread = {};
    bool m_made = false;
    std::atomic<State> m_state{State::Idle};
    std::atomic<bool> m_abort{false};
    std::atomic<int> m_percent{0};
    Error m_error = Error::None;
    Release m_release;
};
