// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch.h>
#include <kaihen.h>

/// The overlay's session with HEN.
class Hen {
public:
    /// The command that patches/ adds to kaiHEN. An official one answers
    /// KAIHEN_RESULT_UNKNOWN_COMMAND: its own ReloadHenFromApplication refuses
    /// plugins, and an overlay runs in one (nx-ovlloader).
    static constexpr u32 ReloadCommand = 1000;

    Result open() {
        close();
        Service ro = {};
        m_result = kaihenGetRoSession(&ro);
        if (R_SUCCEEDED(m_result)) m_result = kaihenOpenHomebrewSession(&ro, &m_service);
        return m_result;
    }
    void close() {
        if (R_SUCCEEDED(m_result)) serviceClose(&m_service);
        m_result = Closed;
    }

    /// HEN begins when no application runs, and ends this process with it.
    Result reload() { return R_FAILED(m_result) ? m_result : serviceDispatch(&m_service, ReloadCommand); }
    Result cancel() { return R_FAILED(m_result) ? m_result : henCancelReload(&m_service); }
    Result status(HenReloadStatus* out) {
        return R_FAILED(m_result) ? m_result : henGetReloadStatus(&m_service, out);
    }

private:
    static constexpr Result Closed = MAKERESULT(Module_Libnx, LibnxError_NotInitialized);
    Service m_service = {};
    Result m_result = Closed;
};
