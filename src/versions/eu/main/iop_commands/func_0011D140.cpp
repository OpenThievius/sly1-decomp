// SPDX-License-Identifier: CC0-1.0
// PAL: each debug print is skipped when the PAL-only flag D_eu_0025D6B8 is set.
extern s32 D_eu_0025D6B8;

s32 LoadSoundBankAtLocation(s32 location, s32 word1)
{
    s32 discBusy;
    s32 callResult;
    s32 result;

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
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[1] = word1;
    g_soundBankLoadArgs[0] = location;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_rpcCollisionMessage);
        }
        PollIopCommands();
        SyncDataCache(0);
    }
    callResult = CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT, g_soundBankLoadArgs,
                                   2 * sizeof(s32), &g_soundBankLoadResult.result, sizeof(s32), 0, 0);
    result = g_soundBankLoadResult.result;
    if (callResult < 0) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_bankLoadFailureMessages);
        }
        g_soundBankLoadError = SOUND_BANK_ERROR_RPC_FAILED;
        return 0;
    }
    if ((u32)result == IOP_RESULT_PENDING) {
        do {
            SyncDataCache(0);
        } while (g_soundBankLoadResult.result == IOP_RESULT_PENDING);
    }
    return g_soundBankLoadResult.result;
}
