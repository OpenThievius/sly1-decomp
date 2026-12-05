// SPDX-License-Identifier: CC0-1.0
// PAL: each debug print is skipped when the PAL-only flag D_eu_0025D6B8 is set.
extern s32 D_eu_0025D6B8;

s32 LoadSoundBankAtLocation(s32 location, s32 word1)
{
    s32 discBusy;
    s32 callResult;
    s32 result;
    u32 pendingMark;

    // Only one load at a time, and not while the disc is busy.
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_bankLoadInProgressMessage);
        }
        return 0;
    }
    discBusy = SyncDiscRead(1);
    if (discBusy == 1) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_bankLoadCdBusyMessage);
        }
        return 0;
    }
    // Mark the result pending, wait out any call in flight on the bank service, call it and spin
    // until the IOP writes the result.
    s32* resultWord = &g_iopChannel2Result.result;
    pendingMark = 0xFFFFFFFFu;
    *resultWord = (s32)pendingMark;
    g_iopChannel2Args[1] = word1;
    g_iopChannel2Args[0] = location;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_rpcCollisionMessage);
        }
        PollIopCommands();
        SyncDataCache(0);
    }
    callResult = CallRemoteService(&g_iopBankLoadRpc, 3, 1, g_iopChannel2Args, 8, &g_iopChannel2Result.result, 4, 0, 0);
    result = g_iopChannel2Result.result;
    if (callResult < 0) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_bankLoadFailureMessages);
        }
        g_soundBankLoadError = 0x106;
        return 0;
    }
    if ((u32)result == 0xFFFFFFFFu) {
        do {
            SyncDataCache(0);
        } while ((u32)g_iopChannel2Result.result == 0xFFFFFFFFu);
    }
    return g_iopChannel2Result.result;
}
