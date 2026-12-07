// SPDX-License-Identifier: CC0-1.0
// PAL: initializes the IOP command buffers and RPC channels; takes a flags word (bit 1 turns the debug prints off) that is passed on to the IOP.
extern s32 g_iopDebugPrintsOff;

void InitIopCommandChannels(s32 flags)
{
    s32 spin;
    s32 args[2];

    // The two command buffers, each with its reply and callback table: one fills while the other is
    // with the IOP.
    g_iopCommandBuffers[0] = g_iopCommandBuffer0;
    g_iopCommandBuffers[1] = g_iopCommandBuffer1;
    g_iopReplyTables[0] = g_iopReplyTable0;
    g_iopReplyTables[1] = g_iopReplyTable1;
    g_iopCallbackTables[0] = g_iopCallbackTable0;
    g_iopCallbackTables[1] = g_iopCallbackTable1;
    if (flags & 2) {
        g_iopDebugPrintsOff = 1;
    } else {
        g_iopDebugPrintsOff = 0;
    }
    // Bind the command service, waiting until the IOP's server answers, then the bank load service.
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, IOP_COMMAND_SERVICE_ID, 0) >= 0, 175);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    g_soundBankLoadBusy.busy = 0;
    g_soundBankLoadCallback.fn = 0;
    g_soundBankLoadCallback.arg = 0;
    g_soundBankLoadResult.result = 0;
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_SERVICE_ID, 0) >= 0, 196);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopBankLoadRpc.server == 0);
    // Empty both buffers and send the shared packet's address with the flags.
    g_iopSharedPacket.busy = 0;
    g_iopCommandBuffer0[0] = 0;
    g_iopCommandBuffer1[0] = 0;
    g_iopCommandSpace[0] = IOP_BUFFER_FREE_BYTES;
    g_iopCommandSpace[1] = IOP_BUFFER_FREE_BYTES;
    g_iopSharedPacket.result = 0;
    args[0] = (s32)&g_iopSharedPacket;
    args[1] = flags;
    SendIopCommandAndWait(IOP_CMD_SET_SHARED_PACKET, sizeof(args), args);
}
