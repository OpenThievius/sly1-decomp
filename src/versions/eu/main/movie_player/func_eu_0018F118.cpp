// SPDX-License-Identifier: CC0-1.0
// PAL only: copies a block into the IOP's ring (waiting for the transfer), then for a column sink
// tells the IOP the block's slot and column.
extern "C" void SyncDataCache(s32 mode);
extern "C" s32 GetIopDmaStatus(void* transfer);
void SendIopRingBlockSlot(s32 size, s32 offset);

s32 WriteIopRingBlockByKind(IopRingSink* self, s32 size, u8* data)
{
    IopDmaTransfer span;
    void* transfer;
    s32 position = 0;

    // A column sink's blocks all land at the ring's base; the IOP is told where they go.
    if (self->kind != IOP_RING_KIND_COLUMNS) {
        position = self->writePosition;
    }
    span.src = (s32)data;
    span.dest = self->iopBase + position;
    span.size = (void*)size;
    span.attr = 0;
    SyncDataCache(0);
    transfer = StartIopDma(&span, 1);
    while (GetIopDmaStatus(transfer) >= 0) {
    }
    if (self->kind == IOP_RING_KIND_COLUMNS) {
        s32 blocks = self->totalWritten / 1024;
        s32 round = blocks / self->columns;
        s32 column = blocks % self->columns;
        s32 slot = round % 4;
        SendIopRingBlockSlot(size, (slot << 10) + (column << 12));
    }
    return size;
}
