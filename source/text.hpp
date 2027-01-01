// SPDX-License-Identifier: GPL-2.0-only
// What the overlay says, in English and French.
#pragma once
#include <switch.h>
#include <kaihen/protocol.h>
#include <array>
#include <cstdio>
#include <string>

struct Text {
    const char *reload, *confirm, *cancel, *installed, *state, *count, *plugins, *failed, *unknown;
    const char *ready, *waiting, *running, *reloadFailed, *done, *partly, *restart;
    const char *busy, *starting, *unsupported, *tooLate, *noHen, *refused, *details, *report;
    const char *unavailable, *incompatible, *update;
    const char *check, *checking, *current, *updateTo, *pressA, *reopen, *installedNow;
    const char *offline, *server, *damaged, *sdCard, *memory;
    const char *checkKaihen, *installingNow, *restartNow, *freeMemory;
    const char *warning, *installAnyway, *goBack;
    std::array<const char*, 11> risks;  ///< Lines that fit the overlay's width.
};

inline constexpr Text English = {
    "Reload kaiHEN", "Press A again", "Cancel the reload", "Installed version", "State",
    "Reloads since startup", "Plugins started", "failed", "Unknown",
    "Ready", "Close the game first", "Reloading...", "Failed", "Reloaded", "Reloaded, with a problem",
    "Restart the console",
    "kaiHEN is busy: try again", "kaiHEN is still starting: try again",
    "This kaiHEN cannot be reloaded from an overlay: see the README", "Too late to cancel",
    "Could not connect to kaiHEN", "kaiHEN refused", "Step", "See /kaihen/hen-reload.txt",
    "Unavailable", "Not compatible with kaiHEN", "Update the overlay below",
    "Check for an update", "Checking...", "Up to date", "Update to", "Press A",
    "Close and reopen the overlay", "Updated",
    "No Internet connection", "GitHub could not be reached: try again",
    "The download is damaged: try again", "Could not write to the SD card", "Not enough memory",
    "Check for a kaiHEN update", "Installing", "Restart the console to use it", "Free system memory",
    "Warning", "Install it anyway", "Cancel",
    {"This overlay may no longer be able to",
     "reload kaiHEN after this update.",
     "",
     "The official kaiHEN replaces the patched",
     "file that the overlay needs. Reloading",
     "will then need a new overlay version,",
     "or KaiHEN Updater from hbmenu.",
     "",
     "Keep the overlay open until the end, then",
     "restart the console. Mods, plugins and",
     "settings stay."},
};

inline constexpr Text French = {
    "Recharger kaiHEN", "Encore A", "Annuler le rechargement", "Version installée", "État",
    "Recharges depuis l'allumage", "Plugins démarrés", "en échec", "Inconnue",
    "Prêt", "Ferme d'abord le jeu", "Rechargement...", "Échec", "Rechargé", "Rechargé, avec un souci",
    "Redémarre la console",
    "kaiHEN est occupé : réessaie", "kaiHEN démarre encore : réessaie",
    "Ce kaiHEN ne se recharge pas depuis un overlay : voir le README", "Trop tard pour annuler",
    "Connexion à kaiHEN impossible", "kaiHEN a refusé", "Étape", "Voir /kaihen/hen-reload.txt",
    "Indisponible", "Incompatible avec kaiHEN", "Mets l'overlay à jour ci-dessous",
    "Chercher une mise à jour", "Recherche...", "À jour", "Mettre à jour en", "Appuie sur A",
    "Ferme et rouvre l'overlay", "Mis à jour",
    "Pas de connexion Internet", "GitHub ne répond pas : réessaie",
    "Téléchargement abîmé : réessaie", "Écriture impossible sur la carte SD", "Pas assez de mémoire",
    "Chercher une mise à jour de kaiHEN", "Installation", "Redémarre la console pour l'utiliser",
    "Mémoire système libre",
    "Attention", "Installer quand même", "Annuler",
    {"Après cette mise à jour, cet overlay ne",
     "pourra sûrement plus recharger kaiHEN.",
     "",
     "Le kaiHEN officiel remplace le fichier",
     "modifié dont l'overlay a besoin. Il faudra",
     "alors une nouvelle version de l'overlay,",
     "ou KaiHEN Updater depuis hbmenu.",
     "",
     "Garde l'overlay ouvert jusqu'à la fin, puis",
     "redémarre la console. Les mods, plugins et",
     "réglages restent."},
};

/// The kaiHEN that the patch is for. A reload into another one would load a HEN
/// without the command, so the overlay does not offer it.
inline constexpr const char* SupportedVersion = "1.0.0";

/// Whether the overlay may reload into the kaiHEN on the SD card. version is
/// empty when it could not be read.
inline bool isSupported(const std::string& version) { return version == SupportedVersion; }

inline std::string incompatibleText(const Text& text, const std::string& version) {
    return std::string(text.incompatible) + " " + (version.empty() ? "?" : version);
}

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
