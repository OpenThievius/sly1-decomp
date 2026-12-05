// SPDX-License-Identifier: CC0-1.0
// PAL prints the RPC collision message only while a PAL-only flag is clear.
extern s32 D_eu_0025D6B8;

s32 SendIopCommandAndWait(s32 id, s32 size, void* data)
{
    s32 i;
    s32 result;
    // Copy the arguments, wait for any reply in flight, then call and spin until this reply
    // arrives.
    for (i = 0; i < size; i++)
        g_iopCommandArgs[i] = ((u8*)data)[i];
    while (g_iopReplyBuffer != 0) {
        PollIopCommands();
        SyncDataCache(0);
    }
    ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        if (D_eu_0025D6B8 == 0)
            PrintFormatted(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    if (size)
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, g_iopCommandArgs, size, &g_iopCommandReply, IOP_COMMAND_REPLY_BYTES, 0, 0);
    else
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, 0, 0, &g_iopCommandReply, IOP_COMMAND_REPLY_BYTES, 0, 0);
    while (!IsIopReplyReady()) {
    }
    result = g_iopCommandReply.result;
    if (*g_iopCommandBuffers[g_iopBufferIndex] != 0 && g_iopFlushDeferred == 0)
        FlushIopCommandBuffer();
    return result;
}
