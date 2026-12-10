// SPDX-License-Identifier: CC0-1.0
// PAL: each debug print is skipped while the debug prints are off.
extern s32 g_iopDebugPrintsOff;

void StartSoundBankLoad(s32 location, s32 word1, IopCallbackFn callback, s64 callbackArg)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        if (g_iopDebugPrintsOff == 0) {
            PrintFormatted(g_bankLoadInProgressMessage);
        }
        return;
    }
    if (SyncDiscRead(1) == 1) {
        if (g_iopDebugPrintsOff == 0) {
            PrintFormatted(g_bankLoadCdBusyMessage);
        }
        return;
    }
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[0] = location;
    g_soundBankLoadArgs[1] = word1;
    g_soundBankLoadCallback.fn = callback;
    g_soundBankLoadCallback.arg = callbackArg;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        if (g_iopDebugPrintsOff == 0) {
            PrintFormatted(g_rpcCollisionMessage);
        }
        PollIopCommands();
        SyncDataCache(0);
    }
    g_soundBankLoadBusy.busy = 1;
    CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT, g_soundBankLoadArgs, 2 * sizeof(s32),
                      &g_soundBankLoadResult.result, sizeof(s32), 0, 0);
}
