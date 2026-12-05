// SPDX-License-Identifier: CC0-1.0
// PAL: the three debug messages are only printed while a global (US 0x25C3B8) is zero
extern s32 D_0025C3B8;

void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn callback, u64 callbackArg)
{
    s32 restoreDeferred = 0;
    s32 waitCount;

    // Nothing in flight and nothing to carry: send it alone at once.
    if (g_iopFlushDeferred == 0 && g_iopReplyBuffer == 0 && len == 0 && callback == 0) {
        ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
        while (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
            if (D_0025C3B8 == 0)
                PrintFormatted("989snd.c: RPC collision!\n");
            PollIopCommands();
            SyncDataCache(0);
        }
        CallRemoteService(&g_iopCommandRpc, cmd, REMOTE_CALL_NO_WAIT, 0, 0, &g_iopCommandReply, IOP_COMMAND_REPLY_BYTES, 0, 0);
        return;
    }

    // The command's size in the buffer: a halfword id and a halfword length, then the data, padded
    // to a word.
    s32 size = len + 4;
    waitCount = 0;  // set here: after the padding it changes the code
    if (size % 4 != 0)
        size += 4 - size % 4;

    // Wait (polling, deferred flushing allowed again) until the buffer has room and fewer than
    // IOP_BUFFER_MAX_COMMANDS commands, complaining once.
    for (; *g_iopCommandBuffers[g_iopBufferIndex] == IOP_BUFFER_MAX_COMMANDS || g_iopCommandSpace[g_iopBufferIndex] < size; waitCount++) {
        if (g_iopFlushDeferred != 0) {
            g_iopFlushDeferred = 0;
            restoreDeferred = 1;
        }
        PollIopCommands();
        if (waitCount == 1 && D_0025C3B8 == 0)
            PrintFormatted("snd_SendIOPCommandNoWait: BUFFER %d FULL(%d)! Sound stalled waiting for IOP comands to finish!\n", g_iopBufferIndex, *g_iopCommandBuffers[g_iopBufferIndex]);
    }
    if (waitCount != 0 && D_0025C3B8 == 0)
        PrintFormatted("snd_SendIOPCommandNoWait: continuing (%d).\n", waitCount);
    if (restoreDeferred != 0)
        g_iopFlushDeferred = 1;

    // Write the command after the buffer's used bytes (IOP_BUFFER_BYTES less the free space; the
    // sum written that way reorders the code), and its callback in the callback table at its index.
    {
        s16* cursor = (s16*)((u8*)g_iopCommandBuffers[g_iopBufferIndex] - (g_iopCommandSpace[g_iopBufferIndex] - IOP_BUFFER_BYTES));
        s32 byte;
        *cursor = cmd;
        cursor++;
        *cursor = len;
        cursor++;
        for (byte = 0; byte < len; byte++)
            ((u8*)cursor)[byte] = ((u8*)data)[byte];
    }
    {
        s32 bufferIndex = g_iopBufferIndex;
        g_iopCommandSpace[bufferIndex] -= size;
        // The table indexed in each store: a local for the table moves the loads.
        ((IopCallback*)g_iopCallbackTables[bufferIndex])[*g_iopCommandBuffers[bufferIndex]].fn = callback;
        ((IopCallback*)g_iopCallbackTables[bufferIndex])[*g_iopCommandBuffers[bufferIndex]].arg = callbackArg;
    }
    CommitQueuedIopCommand();
}
