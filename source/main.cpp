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
/// How long no button is down before a reload begins: libtesla's host thread
/// gives the input back only then, and needs a few calls for it.
constexpr u64 ReleaseNs = 300'000'000ULL;

Hen g_hen;
Updater g_updater(OverlayReleases);
Updater g_kaihen(KaihenReleases);
const Text* g_text = &English;

/// While the overlay is shown, libtesla takes the buttons from the HOME Menu
/// and the game. A reload ends the overlay without letting it give them back,
/// and then nothing on the screen reacts. So they are given back before.
bool g_hasInput = true;
bool g_sending = false;  ///< The reload is confirmed, and waits for that.

void setInput(bool take) {
    if (take == g_hasInput) return;
    g_hasInput = take;
    tsl::hlp::requestForeground(take);
}

bool applicationRuns() {
    u64 process = 0;
    if (R_FAILED(pmdmntInitialize())) return false;
    const Result rc = pmdmntGetApplicationProcessId(&process);
    pmdmntExit();
    return R_SUCCEEDED(rc) && process;
}

bool updating() { return g_updater.busy() || g_kaihen.busy(); }

/// How much memory the system processes can still get: this one, the other
/// plugins and HEN share it. A reload needs some for a second HEN.
std::string freeMemory() {
    u64 total = 0, used = 0;
    if (R_FAILED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) ||
        R_FAILED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0)))
        return "-";
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f MiB", total > used ? (total - used) / 1048576.0 : 0.0);
    return text;
}

/// What an update of kaiHEN may break, before it is installed.
class WarningGui : public tsl::Gui {
public:
    tsl::elm::Element* createUI() override {
        const Text& text = *g_text;
        auto* frame = new tsl::elm::OverlayFrame("KaiHEN Reload", "kaiHEN " + g_kaihen.version());
        auto* list = new tsl::elm::List();
        list->addItem(new tsl::elm::CategoryHeader(text.warning));
        constexpr s32 LineHeight = 24;
        list->addItem(new tsl::elm::CustomDrawer([](tsl::gfx::Renderer* renderer, s32 x, s32 y, s32, s32) {
            const auto& lines = g_text->risks;
            for (size_t i = 0; i < lines.size(); i++)
                renderer->drawString(lines[i], false, x + 4, y + 24 + static_cast<s32>(i) * LineHeight, 16,
                                     i < 2 ? tsl::warningTextColor : tsl::defaultTextColor);
        }), LineHeight * text.risks.size() + 16);

        // The first one has the focus: a second press of A does not install.
        list->addItem(button(text.goBack, [] {}));
        list->addItem(button(text.installAnyway, [] {
            if (!updating() && g_kaihen.state() == Updater::State::Available) g_kaihen.install();
        }));
        frame->setContent(list);
        return frame;
    }

private:
    static tsl::elm::ListItem* button(const char* text, void (*action)()) {
        auto* item = new tsl::elm::ListItem(text);
        item->setClickListener([action](u64 keys) {
            if (!(keys & KEY_A)) return false;
            action();
            tsl::goBack();
            return true;
        });
        return item;
    }
};

class MainGui : public tsl::Gui {
public:
    tsl::elm::Element* createUI() override {
        const Text& text = *g_text;
        auto* frame = new tsl::elm::OverlayFrame("KaiHEN Reload", APP_VERSION);
        auto* list = new tsl::elm::List();
        // Another kaiHEN may have been installed since the overlay was last open.
        readVersion();

        list->addItem(new tsl::elm::CategoryHeader("kaiHEN"));
        m_action = new tsl::elm::ListItem(text.reload);
        m_action->setClickListener([this](u64 keys) {
            if (!(keys & KEY_A)) return false;
            press();
            return true;
        });
        list->addItem(m_action);

        list->addItem(m_installed = new tsl::elm::ListItem(text.installed));
        m_kaihenUpdate = new tsl::elm::ListItem(text.checkKaihen);
        m_kaihenUpdate->setClickListener([this](u64 keys) {
            if (!(keys & KEY_A)) return false;
            pressKaihenUpdate();
            return true;
        });
        list->addItem(m_kaihenUpdate);

        list->addItem(new tsl::elm::CategoryHeader(text.state));
        // Long ones scroll while they have the focus.
        list->addItem(m_state = new tsl::elm::ListItem(""));
        if (!m_supported) list->addItem(new tsl::elm::ListItem(text.update));
        list->addItem(m_count = new tsl::elm::ListItem(text.count));
        list->addItem(m_plugins = new tsl::elm::ListItem(text.plugins));
        list->addItem(m_memory = new tsl::elm::ListItem(text.freeMemory));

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
        if (g_sending && now - m_lastHeld >= ReleaseNs) {
            g_sending = false;
            sendReload();
        }
        if (now - m_lastPoll >= PollNs) refresh();
    }

    bool handleInput(u64, u64 held, const HidTouchState&, HidAnalogStickState, HidAnalogStickState) override {
        if (held || ult::stillTouching.load(std::memory_order_acquire)) m_lastHeld = ult::nowNs();
        return g_sending;  // B does not close the overlay then.
    }

private:
    void readVersion() {
        m_version = ult::getStringFromJsonFile("sdmc:/kaihen/system.json", "version");
        m_supported = isSupported(m_version);
    }

    void press() {
        const Text& text = *g_text;
        if (g_sending) return;
        if (m_status.phase == HenReloadPhase_Waiting) {
            m_message = R_SUCCEEDED(g_hen.cancel()) ? "" : text.tooLate;
        } else if (!m_supported || !m_connected || busy() || updating()) {
            return;
        } else if (!m_confirmUntil) {
            m_confirmUntil = ult::nowNs() + ConfirmNs;
            m_message.clear();
        } else {
            m_confirmUntil = 0;
            m_message.clear();
            // With a game open the reload waits, and the overlay goes on as usual.
            if (applicationRuns()) {
                sendReload();
            } else {
                g_sending = true;
                m_lastHeld = ult::nowNs();
            }
        }
        refresh();
    }

    void sendReload() {
        const Result rc = g_hen.reload();
        m_message = R_SUCCEEDED(rc) ? "" : refusalText(*g_text, rc);
    }

    void pressUpdate() {
        // A reload would end the overlay in the middle of the update.
        if (g_sending || busy() || m_status.phase == HenReloadPhase_Waiting || updating()) return;
        const auto state = g_updater.state();
        if (state == Updater::State::Available) g_updater.install();
        else if (state != Updater::State::Installed) g_updater.check(APP_VERSION);
        showUpdates();
    }

    void pressKaihenUpdate() {
        if (g_sending || busy() || m_status.phase == HenReloadPhase_Waiting || updating()) return;
        const auto state = g_kaihen.state();
        if (state == Updater::State::Available) tsl::changeTo<WarningGui>();
        else if (state != Updater::State::Installed) g_kaihen.check(m_version);
        showUpdates();
    }

    void showUpdates() {
        const Text& text = *g_text;
        showUpdate(m_update, g_updater, text.check, APP_VERSION, text.updateTo, text.reopen);
        showUpdate(m_kaihenUpdate, g_kaihen, text.checkKaihen, "",
                   std::string("kaiHEN : ") + text.updateTo, text.restartNow);
    }

    static void showUpdate(tsl::elm::ListItem* item, const Updater& updater, const char* check,
                           const char* version, const std::string& to, const char* installed) {
        const Text& text = *g_text;
        const std::string percent = std::to_string(updater.percent()) + "%";
        switch (updater.state()) {
        case Updater::State::Idle: set(item, check, version); break;
        case Updater::State::Checking: set(item, check, text.checking); break;
        case Updater::State::Current: set(item, check, text.current); break;
        case Updater::State::Available: set(item, to + " " + updater.version(), text.pressA); break;
        case Updater::State::Downloading: set(item, to + " " + updater.version(), percent); break;
        case Updater::State::Unpacking: set(item, text.installingNow, percent); break;
        case Updater::State::Installed: set(item, installed, text.installedNow); break;
        case Updater::State::Failed: set(item, updateError(updater), ""); break;
        }
    }

    static const char* updateError(const Updater& updater) {
        const Text& text = *g_text;
        switch (updater.error()) {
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
        // HEN begins as soon as no application runs.
        setInput(!g_sending && !busy() &&
                 (status.phase != HenReloadPhase_Waiting || applicationRuns()));
        // The reload must not go on into the kaiHEN that was just installed.
        if (g_kaihen.state() == Updater::State::Installed && !m_updated) {
            m_updated = true;
            readVersion();
        }
        showAction();
        showUpdates();
        set(m_installed, text.installed, m_version.empty() ? text.unknown : m_version);
        set(m_memory, text.freeMemory, freeMemory());

        // An official kaiHEN from before hot reload has no status either.
        std::string state = !m_supported && !m_connected ? incompatibleText(text, m_version)
            : rc == KAIHEN_RESULT_UNKNOWN_COMMAND ? text.unsupported
            : !m_connected ? withCode(text.noHen, rc)
            : g_sending ? text.running
            : !m_message.empty() ? m_message
            : blocked() ? incompatibleText(text, m_version) : stateText(text, status);
        const std::string detail = m_connected && !g_sending && m_message.empty() && !blocked() ? detailText(text, status) : "";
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
        *m_update = nullptr, *m_installed = nullptr, *m_kaihenUpdate = nullptr, *m_memory = nullptr;
    HenReloadStatus m_status = {};
    std::string m_message;  ///< What came of the last press, until the next one.
    std::string m_version;  ///< Of the kaiHEN on the SD card.
    bool m_supported = false;
    bool m_updated = false;
    bool m_connected = false;
    u64 m_lastPoll = 0, m_confirmUntil = 0, m_lastHeld = 0;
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
        g_kaihen.stop();
        g_hen.close();
    }
    /// libtesla gives the input back now, and takes it when it shows the overlay again.
    void onHide() override {
        g_sending = false;
        g_hasInput = true;
    }
    std::unique_ptr<tsl::Gui> loadInitialGui() override { return initially<MainGui>(); }
};

}  // namespace

int main(int argc, char** argv) { return tsl::loop<ReloadOverlay>(argc, argv); }
