// SPDX-License-Identifier: CC0-1.0
// PAL only: recomputes the sink's free and used bytes and read position from the IOP's position:
// by block index for kind 0x10, as UpdateIopRingSink does otherwise.
s32 GetIopRingBlockIndex(void);
s32 GetIopRingPosition(void);

void UpdateIopRingSinkByKind(IopRingSink* self)
{
    if (self->kind == 0x10) {
        s32 t = GetIopRingBlockIndex() * self->columns;
        if (t >= 0 && self->capacity >= t) {
            s32 r = t % self->capacity;
            self->readPosition = r;
            if (r == self->writePosition) {
                self->freeBytes = self->capacity;
            } else {
                self->freeBytes = r - self->writePosition + self->capacity;
                self->freeBytes = self->freeBytes % self->capacity;
            }
        }
        self->usedBytes = self->capacity - self->freeBytes;
    } else {
        s32 t = GetIopRingPosition() & 0xFFFFFF;
        s32 base = self->iopBase;
        s32 pos = self->writePosition;
        s32 size = self->capacity;
        s32 v = t - base - pos - 0x400;
        self->freeBytes = v + size;
        self->freeBytes = self->freeBytes % size;
        self->usedBytes = size - self->freeBytes;
        self->readPosition = pos - self->usedBytes + size;
        self->readPosition = self->readPosition % size;
    }
}
