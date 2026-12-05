// SPDX-License-Identifier: CC0-1.0
// PAL: each debug print is skipped when the PAL-only flag D_eu_0025D6B8 is set.
extern s32 D_eu_0025D6B8;

void StartSoundBankLoad(s32 location, s32 word1, IopCallbackFn callback, s64 callbackArg)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_bankLoadInProgressMessage);
        }
        return;
    }
    if (SyncDiscRead(1) == 1) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_bankLoadCdBusyMessage);
        }
        return;
    }
    (*(u32*)&g_iopChannel2Result.result) = 0xFFFFFFFF;
    (*(WordPairArgs*)&g_iopChannel2Args).first = location;
    (*(WordPairArgs*)&g_iopChannel2Args).second = word1;
    g_soundBankLoadCallback.fn = callback;
    g_soundBankLoadCallback.arg = callbackArg;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_rpcCollisionMessage);
        }
        PollIopCommands();
        SyncDataCache(0);
    }
    g_soundBankLoadBusy.busy = 1;
    CallRemoteService(&g_iopBankLoadRpc, 3, 1, ((WordPairArgs*)&g_iopChannel2Args), 8, ((u32*)&g_iopChannel2Result.result), 4, 0, 0);
}
