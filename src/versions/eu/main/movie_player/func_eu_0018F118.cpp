// SPDX-License-Identifier: CC0-1.0
// PAL only: copies a block into the IOP's ring (waiting for the transfer), then for kind 0x10
// tells the IOP the block's slot.
extern "C" void SyncDataCache(s32 a);
extern "C" s32 GetIopDmaStatus(void* obj);
void SendIopRingBlockSlot(s32 a, s32 b);

s32 WriteIopRingBlockByKind(IopRingSink* self, s32 size, u8* buf)
{
    IopDmaTransfer span;
    void* obj;
    s32 pos = 0;

    if (self->kind != 0x10) {
        pos = self->writePosition;
    }
    span.src = (s32)buf;
    span.dest = self->iopBase + pos;
    span.size = (void*)size;
    span.attr = 0;
    SyncDataCache(0);
    obj = StartIopDma(&span, 1);
    while (GetIopDmaStatus(obj) >= 0) {
    }
    if (self->kind == 0x10) {
        s32 t = self->totalWritten / 1024;
        s32 q = t / self->columns;
        s32 r = t % self->columns;
        s32 slot = q % 4;
        SendIopRingBlockSlot(size, (slot << 10) + (r << 12));
    }
    return size;
}
