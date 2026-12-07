// SPDX-License-Identifier: CC0-1.0
// PAL returns 0 early, before the final PrintFormatted call, while the debug prints are off.
extern s32 g_iopDebugPrintsOff;

s32 IsIopReplyReady(void)
{
    u32* table;

    SyncDataCache(0);
    if (g_iopReplyBuffer == 0) {
        return 1;
    }
    if (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
        return 0;
    }
    table = (u32*)g_iopReplyBuffer;
    if (table[0] == 0xFFFFFFFF) {
        if (table[g_iopReplyWordCount + 1] == table[0]) {
            g_iopReplyBuffer = 0;
            return 1;
        }
    }
    if (g_iopDebugPrintsOff != 0) {
        return 0;
    }
    PrintFormatted(g_rpcNotBusyMessage);
    return 0;
}
