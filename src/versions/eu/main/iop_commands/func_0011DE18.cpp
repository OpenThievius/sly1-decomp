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
    CallRemoteService(&g_iopCommandRpc, IOP_CMD_RUN_BUFFER, REMOTE_CALL_NO_WAIT, g_iopCommandBuffers[g_iopBufferIndex],
                      IOP_BUFFER_BYTES - g_iopCommandSpace[g_iopBufferIndex], g_iopReplyTables[g_iopBufferIndex],
                      *g_iopCommandBuffers[g_iopBufferIndex] * sizeof(s32) + 2 * sizeof(s32), 0, 0);
    // Fill the other buffer from now on.
    s32 next = g_iopBufferIndex != 1;  // the other buffer
    g_iopBufferIndex = next;
    *g_iopCommandBuffers[next] = 0;
    g_iopCommandSpace[next] = IOP_BUFFER_FREE_BYTES;
}
