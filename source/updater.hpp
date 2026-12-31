// SPDX-License-Identifier: GPL-2.0-only
// Updates the overlay itself from its GitHub releases, on a thread of its own.
#pragma once
#include <switch.h>
#include <atomic>
#include <cstdio>
#include "release.hpp"

class Updater {
public:
    enum class State { Idle, Checking, Current, Available, Downloading, Installed, Failed };
    enum class Error { None, Offline, Server, Damaged, SdCard, Memory };

    void check() { start(State::Checking); }
    /// Only when Available.
    void install() { start(State::Downloading); }
    /// Waits for the thread, which gives up at the next bytes.
    void stop();

    State state() const { return m_state; }
    bool busy() const { return state() == State::Checking || state() == State::Downloading; }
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
    Error get(const char* url, bool (*sink)(void*, const void*, size_t), void* context);

    Thread m_thread = {};
    bool m_made = false;
    std::atomic<State> m_state{State::Idle};
    std::atomic<bool> m_abort{false};
    std::atomic<int> m_percent{0};
    Error m_error = Error::None;
    Release m_release;
};
