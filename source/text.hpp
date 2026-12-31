// SPDX-License-Identifier: GPL-2.0-only
// What the overlay says, in English and French.
#pragma once
#include <switch.h>
#include <kaihen/protocol.h>
#include <cstdio>
#include <string>

struct Text {
    const char *reload, *confirm, *cancel, *installed, *state, *count, *plugins, *failed, *unknown;
    const char *ready, *waiting, *running, *reloadFailed, *done, *partly, *restart;
    const char *busy, *starting, *unsupported, *tooLate, *noHen, *refused, *details, *report;
};

inline constexpr Text English = {
    "Reload kaiHEN", "Press A again", "Cancel the reload", "Installed version", "State",
    "Reloads since startup", "Plugins started", "failed", "Unknown",
    "Ready", "Close the game first", "Reloading...", "Failed", "Reloaded", "Reloaded, with a problem",
    "Restart the console",
    "kaiHEN is busy: try again", "kaiHEN is still starting: try again",
    "This kaiHEN cannot be reloaded from an overlay: see the README", "Too late to cancel",
    "Could not connect to kaiHEN", "kaiHEN refused", "Step", "See /kaihen/hen-reload.txt",
};

inline constexpr Text French = {
    "Recharger kaiHEN", "Encore A", "Annuler le rechargement", "Version installée", "État",
    "Recharges depuis l'allumage", "Plugins démarrés", "en échec", "Inconnue",
    "Prêt", "Ferme d'abord le jeu", "Rechargement...", "Échec", "Rechargé", "Rechargé, avec un souci",
    "Redémarre la console",
    "kaiHEN est occupé : réessaie", "kaiHEN démarre encore : réessaie",
    "Ce kaiHEN ne se recharge pas depuis un overlay : voir le README", "Trop tard pour annuler",
    "Connexion à kaiHEN impossible", "kaiHEN a refusé", "Étape", "Voir /kaihen/hen-reload.txt",
};

inline std::string withCode(const char* text, Result rc) {
    char code[16];
    std::snprintf(code, sizeof(code), " (0x%x)", rc);
    return std::string(text) + code;
}

/// Why HEN did not accept the request.
inline std::string refusalText(const Text& text, Result rc) {
    if (rc == KAIHEN_RESULT_UNKNOWN_COMMAND) return text.unsupported;
    if (rc == KAIHEN_RESULT_PLUGIN_BUSY) return text.busy;
    if (rc == MAKERESULT(Module_Libnx, LibnxError_NotInitialized)) return text.starting;
    return withCode(text.refused, rc);
}

/// A reload that the user cancelled is not a failure.
inline bool isIdle(const HenReloadStatus& status) {
    return status.phase == HenReloadPhase_None ||
        (status.phase == HenReloadPhase_Failed && status.result == KERNELRESULT(Cancelled));
}

inline const char* stateText(const Text& text, const HenReloadStatus& status) {
    if (isIdle(status)) return text.ready;
    switch (status.phase) {
    case HenReloadPhase_Waiting: return text.waiting;
    // Without RO nothing else can be loaded.
    case HenReloadPhase_Failed:
        return status.stage == HenReloadStage_ReplaceRo ? text.restart : text.reloadFailed;
    case HenReloadPhase_Finished: return R_SUCCEEDED(status.result) ? text.done : text.partly;
    default: return text.running;
    }
}

/// The line under the state, or nothing.
inline std::string detailText(const Text& text, const HenReloadStatus& status) {
    const bool problem = (status.phase == HenReloadPhase_Failed && !isIdle(status)) ||
        (status.phase == HenReloadPhase_Finished && R_FAILED(status.result));
    if (!problem) return "";
    return withCode((std::string(text.details) + " " + std::to_string(status.stage)).c_str(),
                    status.result) + ". " + text.report;
}
