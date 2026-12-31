// SPDX-License-Identifier: GPL-2.0-only
// KaiHEN Reload: reloads kaiHEN from an Ultrahand overlay.
//
// The reload ends every plugin, nx-ovlloader and this overlay with it. So HEN
// does all of the work, and the overlay shows how the last one went when it is
// opened again.
#define NDEBUG
#define TESLA_INIT_IMPL
#include <exception_wrap.hpp>
#include <tesla.hpp>

#include <string>

#include "hen.hpp"
#include "text.hpp"
#include "updater.hpp"

namespace {

constexpr u64 PollNs = 200'000'000ULL;
constexpr u64 ConfirmNs = 3'000'000'000ULL;

Hen g_hen;
Updater g_updater;
const Text* g_text = &English;

class MainGui : public tsl::Gui {
public:
    tsl::elm::Element* createUI() override {
        const Text& text = *g_text;
        auto* frame = new tsl::elm::OverlayFrame("KaiHEN Reload", APP_VERSION);
        auto* list = new tsl::elm::List();
        // Another kaiHEN may have been installed since the overlay was last open.
        m_version = ult::getStringFromJsonFile("sdmc:/kaihen/system.json", "version");
        m_supported = isSupported(m_version);

        list->addItem(new tsl::elm::CategoryHeader("kaiHEN"));
        m_action = new tsl::elm::ListItem(text.reload);
        m_action->setClickListener([this](u64 keys) {
            if (!(keys & KEY_A)) return false;
            press();
            return true;
        });
        list->addItem(m_action);

        list->addItem(new tsl::elm::ListItem(text.installed, m_version.empty() ? text.unknown : m_version));

        list->addItem(new tsl::elm::CategoryHeader(text.state));
        // Long ones scroll while they have the focus.
        list->addItem(m_state = new tsl::elm::ListItem(""));
        if (!m_supported) list->addItem(new tsl::elm::ListItem(text.update));
        list->addItem(m_count = new tsl::elm::ListItem(text.count));
        list->addItem(m_plugins = new tsl::elm::ListItem(text.plugins));

        list->addItem(new tsl::elm::CategoryHeader("Overlay"));
        m_update = new tsl::elm::ListItem(text.check, APP_VERSION);
        m_update->setClickListener([this](u64 keys) {
            if (!(keys & KEY_A)) return false;
            pressUpdate();
            return true;
        });
        list->addItem(m_update);

        frame->setContent(list);
        refresh();
        return frame;
    }

    void update() override {
        const u64 now = ult::nowNs();
        if (m_confirmUntil && now >= m_confirmUntil) {
            m_confirmUntil = 0;
            showAction();
        }
        if (now - m_lastPoll >= PollNs) refresh();
    }

private:
    void press() {
        const Text& text = *g_text;
        if (m_status.phase == HenReloadPhase_Waiting) {
            m_message = R_SUCCEEDED(g_hen.cancel()) ? "" : text.tooLate;
        } else if (!m_supported || !m_connected || busy() || g_updater.busy()) {
            return;
        } else if (!m_confirmUntil) {
            m_confirmUntil = ult::nowNs() + ConfirmNs;
            m_message.clear();
        } else {
            m_confirmUntil = 0;
            const Result rc = g_hen.reload();
            m_message = R_SUCCEEDED(rc) ? "" : refusalText(text, rc);
        }
        refresh();
    }

    void pressUpdate() {
        // A reload would end the overlay in the middle of the update.
        if (busy() || m_status.phase == HenReloadPhase_Waiting) return;
        const auto state = g_updater.state();
        if (state == Updater::State::Available) g_updater.install();
        else if (state != Updater::State::Installed) g_updater.check();
        showUpdate();
    }

    void showUpdate() {
        const Text& text = *g_text;
        switch (g_updater.state()) {
        case Updater::State::Idle: set(m_update, text.check, APP_VERSION); break;
        case Updater::State::Checking: set(m_update, text.check, text.checking); break;
        case Updater::State::Current: set(m_update, text.check, text.current); break;
        case Updater::State::Available:
            set(m_update, std::string(text.updateTo) + " " + g_updater.version(), text.pressA);
            break;
        case Updater::State::Downloading:
            set(m_update, std::string(text.updateTo) + " " + g_updater.version(),
                std::to_string(g_updater.percent()) + "%");
            break;
        case Updater::State::Installed: set(m_update, text.reopen, text.installedNow); break;
        case Updater::State::Failed: set(m_update, updateError(), ""); break;
        }
    }

    static const char* updateError() {
        const Text& text = *g_text;
        switch (g_updater.error()) {
        case Updater::Error::Offline: return text.offline;
        case Updater::Error::Damaged: return text.damaged;
        case Updater::Error::SdCard: return text.sdCard;
        case Updater::Error::Memory: return text.memory;
        default: return text.server;
        }
    }

    /// Nothing can be asked of HEN until this is over.
    bool busy() const {
        return m_status.phase == HenReloadPhase_Running || m_status.phase == HenReloadPhase_Plugins;
    }

    /// A reload that already waits or runs is still shown, and can be cancelled.
    bool blocked() const {
        return !m_supported && m_status.phase != HenReloadPhase_Waiting && !busy();
    }

    void refresh() {
        const Text& text = *g_text;
        m_lastPoll = ult::nowNs();
        HenReloadStatus status = {};
        const Result rc = g_hen.status(&status);
        m_connected = R_SUCCEEDED(rc);
        m_status = status;
        showAction();
        showUpdate();

        // An official kaiHEN from before hot reload has no status either.
        std::string state = !m_supported && !m_connected ? incompatibleText(text, m_version)
            : rc == KAIHEN_RESULT_UNKNOWN_COMMAND ? text.unsupported
            : !m_connected ? withCode(text.noHen, rc)
            : !m_message.empty() ? m_message
            : blocked() ? incompatibleText(text, m_version) : stateText(text, status);
        const std::string detail = m_connected && m_message.empty() && !blocked() ? detailText(text, status) : "";
        if (!detail.empty()) state += ". " + detail;
        set(m_state, state, "");
        set(m_count, text.count, m_connected ? std::to_string(status.reload_count) : "");
        std::string plugins;
        if (m_connected && status.phase == HenReloadPhase_Finished) {
            plugins = std::to_string(status.plugins_started);
            if (status.plugins_failed)
                plugins += ", " + std::to_string(status.plugins_failed) + " " + text.failed;
        }
        set(m_plugins, text.plugins, plugins.empty() ? "-" : plugins);
    }

    void showAction() {
        const Text& text = *g_text;
        const bool waiting = m_status.phase == HenReloadPhase_Waiting;
        set(m_action, waiting ? text.cancel : text.reload,
            waiting ? "" : blocked() ? text.unavailable : m_confirmUntil ? text.confirm : "");
    }

    /// Setting the same text again would restart its scrolling.
    static void set(tsl::elm::ListItem* item, const std::string& text, const std::string& value) {
        if (item->getText() != text) item->setText(text);
        if (item->getValue() != value) item->setValue(value);
    }

    tsl::elm::ListItem *m_action = nullptr, *m_state = nullptr, *m_count = nullptr, *m_plugins = nullptr,
        *m_update = nullptr;
    HenReloadStatus m_status = {};
    std::string m_message;  ///< What came of the last press, until the next one.
    std::string m_version;  ///< Of the kaiHEN on the SD card.
    bool m_supported = false;
    bool m_connected = false;
    u64 m_lastPoll = 0, m_confirmUntil = 0;
};

class ReloadOverlay : public tsl::Overlay {
public:
    void initServices() override {
        // Ultrahand's own language setting.
        if (ult::parseValueFromIniSection("sdmc:/config/ultrahand/config.ini", "ultrahand",
                                          "default_lang") == "fr")
            g_text = &French;
        g_hen.open();
    }
    void exitServices() override {
        g_updater.stop();
        g_hen.close();
    }
    std::unique_ptr<tsl::Gui> loadInitialGui() override { return initially<MainGui>(); }
};

}  // namespace

int main(int argc, char** argv) { return tsl::loop<ReloadOverlay>(argc, argv); }
