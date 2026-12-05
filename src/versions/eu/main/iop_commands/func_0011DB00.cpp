// SPDX-License-Identifier: CC0-1.0
// PAL: the three debug messages are only printed while a global (US 0x25C3B8) is zero
extern s32 D_0025C3B8;

void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn callback, u64 callbackArg)
{
    s32 restoreDeferred = 0;
    s32 i;

    // Nothing in flight and nothing to carry: send it alone at once.
    if (g_iopFlushDeferred == 0 && g_iopReplyBuffer == 0 && len == 0 && callback == 0) {
        ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
        while (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
            if (D_0025C3B8 == 0)
                PrintFormatted("989snd.c: RPC collision!\n");
            PollIopCommands();
            SyncDataCache(0);
        }
        CallRemoteService(&g_iopCommandRpc, cmd, 1, 0, 0, (&g_iopCommandReply), 12, 0, 0);
        return;
    }

    // The command's size in the buffer: a halfword id and a halfword length, then the data, padded
    // to a word.
    s32 size = len + 4;
    i = 0;
    if ((size & 3) != 0)
    {
        s32 paddedEnd = len + 8;
        size = paddedEnd - size % 4;
    }

    // Wait (polling, deferred flushing allowed again) until the buffer has room and fewer than
    // 0x100 commands, complaining once.
    for (;; i++) {
        if (*g_iopCommandBuffers[g_iopBufferIndex] != 0x100 && g_iopCommandSpace[g_iopBufferIndex] >= size)
            break;
        if (g_iopFlushDeferred != 0) {
            g_iopFlushDeferred = 0;
            restoreDeferred = 1;
        }
        PollIopCommands();
        if (i == 1 && D_0025C3B8 == 0)
            PrintFormatted("snd_SendIOPCommandNoWait: BUFFER %d FULL(%d)! Sound stalled waiting for IOP comands to finish!\n", g_iopBufferIndex, *g_iopCommandBuffers[g_iopBufferIndex]);
    }
    if (i != 0 && D_0025C3B8 == 0)
        PrintFormatted("snd_SendIOPCommandNoWait: continuing (%d).\n", i);
    if (restoreDeferred != 0)
        g_iopFlushDeferred = 1;

    // Write the command at the buffer's end, and its callback in the callback table at its index.
    {
        s16* cursor = (s16*)(((u8*)g_iopCommandBuffers[g_iopBufferIndex]) - (g_iopCommandSpace[g_iopBufferIndex] - 0x1000));
        s32 j;
        *cursor = cmd;
        cursor++;
        *cursor = len;
        cursor++;
        for (j = 0; j < len; j++)
            ((u8*)cursor)[j] = ((u8*)data)[j];
    }
    {
        s32 bufferIndex = g_iopBufferIndex;
        g_iopCommandSpace[bufferIndex] -= size;
        *(IopCallbackFn*)(((u8**)g_iopCallbackTables)[bufferIndex] + *g_iopCommandBuffers[bufferIndex] * 16) = callback;
        *(u64*)(((u8**)g_iopCallbackTables)[bufferIndex] + *g_iopCommandBuffers[bufferIndex] * 16 + 8) = callbackArg;
    }
    CommitQueuedIopCommand();
}
