// SPDX-License-Identifier: GPL-2.0-only
// Host test of what the overlay says about a reload. tests/host/ has stand-ins for
// headers that the host lacks. With clang, or g++:
//   g++ -std=gnu++20 -D__SWITCH__ -D__SWITCH2__ -isystem $DEVKITPRO/libounce/include \
//       -Itests/host -Ilib/kaihen/include tests/text_test.cpp -o text_test && ./text_test
#undef NDEBUG
#include <cassert>
#include "../source/text.hpp"

static HenReloadStatus make(u32 phase, u32 stage = 0, Result result = 0) {
    HenReloadStatus status = {};
    status.phase = phase;
    status.stage = stage;
    status.result = result;
    return status;
}

int main() {
    const Text& t = English;
    assert(stateText(t, make(HenReloadPhase_None)) == t.ready);
    assert(stateText(t, make(HenReloadPhase_Waiting)) == t.waiting);
    assert(stateText(t, make(HenReloadPhase_Running, HenReloadStage_Plugins)) == t.running);
    assert(stateText(t, make(HenReloadPhase_Plugins)) == t.running);
    assert(stateText(t, make(HenReloadPhase_Finished)) == t.done);
    assert(stateText(t, make(HenReloadPhase_Finished, HenReloadStage_ReplaceRo, 0x10)) == t.partly);
    assert(stateText(t, make(HenReloadPhase_Failed, HenReloadStage_StartProcess, 0x202)) == t.reloadFailed);
    assert(stateText(t, make(HenReloadPhase_Failed, HenReloadStage_ReplaceRo, 0x10)) == t.restart);
    // Cancelled by the user.
    const auto cancelled = make(HenReloadPhase_Failed, HenReloadStage_CheckIdle, KERNELRESULT(Cancelled));
    assert(stateText(t, cancelled) == t.ready);
    assert(detailText(t, cancelled).empty());
    assert(detailText(t, make(HenReloadPhase_Finished)).empty());
    assert(detailText(t, make(HenReloadPhase_Failed, 2, 0x202)) ==
           "Step 2 (0x202). See /kaihen/hen-reload.txt");
    assert(refusalText(t, KAIHEN_RESULT_UNKNOWN_COMMAND) == t.unsupported);
    assert(refusalText(t, KAIHEN_RESULT_PLUGIN_BUSY) == t.busy);
    assert(refusalText(t, MAKERESULT(Module_Libnx, LibnxError_NotInitialized)) == t.starting);
    assert(refusalText(t, 0x1234) == "kaiHEN refused (0x1234)");
    assert(isSupported("1.0.0"));
    for (const char* version : {"", "1.0.1", "1.0.0.1", "1.1.0", "2.0.0", "11.0.0", "20261201.1", "dev"})
        assert(!isSupported(version));
    assert(incompatibleText(t, "1.1.0") == "Not compatible with kaiHEN 1.1.0");
    assert(incompatibleText(t, "") == "Not compatible with kaiHEN ?");
    std::puts("ok");
}
