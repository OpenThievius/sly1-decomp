// SPDX-License-Identifier: CC0-1.0
// PAL: the debug print is skipped when the PAL-only flag D_eu_0025D6B8 is set.
extern s32 D_eu_0025D6B8;

void FlushIopCommandBuffer(void)
{
    ArmIopReplyBuffer(g_iopReplyTables[g_iopBufferIndex], *g_iopCommandBuffers[g_iopBufferIndex]);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        if (D_eu_0025D6B8 == 0) {
            PrintFormatted(g_rpcCollisionMessage);
        }
        SyncDataCache(0);
    }
    (void)CallRemoteService(&g_iopCommandRpc, 0x4D, 1, g_iopCommandBuffers[g_iopBufferIndex],
                  0x1000 - g_iopCommandSpace[g_iopBufferIndex], g_iopReplyTables[g_iopBufferIndex],
                  *g_iopCommandBuffers[g_iopBufferIndex] * 4 + 8, 0, 0);
    s32 next = (g_iopBufferIndex ^ 1) != 0;
    g_iopBufferIndex = next;
    *g_iopCommandBuffers[next] = 0;
    g_iopCommandSpace[next] = 0xFFC;
}
