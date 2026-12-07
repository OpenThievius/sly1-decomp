// SPDX-License-Identifier: CC0-1.0
// PAL: the debug print is skipped while the debug prints are off.
extern s32 g_iopDebugPrintsOff;

void FlushIopCommandBuffer(void)
{
    ArmIopReplyBuffer(g_iopReplyTables[g_iopBufferIndex], *g_iopCommandBuffers[g_iopBufferIndex]);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        if (g_iopDebugPrintsOff == 0) {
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
