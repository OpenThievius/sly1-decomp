// SPDX-License-Identifier: CC0-1.0
// PAL only: recomputes the sink's free and used bytes and read position from where the IOP plays:
// by block index for a column sink, as UpdateIopRingSink does otherwise.
s32 GetIopRingBlockIndex(void);
s32 GetIopRingPosition(void);

void UpdateIopRingSinkByKind(IopRingSink* self)
{
    if (self->kind == IOP_RING_KIND_COLUMNS) {
        s32 readBytes = GetIopRingBlockIndex() * self->columns;
        if (readBytes >= 0 && self->capacity >= readBytes) {
            s32 readPosition = readBytes % self->capacity;
            self->readPosition = readPosition;
            if (readPosition == self->writePosition) {
                self->freeBytes = self->capacity;
            } else {
                self->freeBytes = readPosition - self->writePosition + self->capacity;
                self->freeBytes = self->freeBytes % self->capacity;
            }
        }
        self->usedBytes = self->capacity - self->freeBytes;
    } else {
        s32 iopPosition = GetIopRingPosition() & 0xFFFFFF;  // the IOP address's 24 bits
        s32 base = self->iopBase;
        s32 writePosition = self->writePosition;
        s32 capacity = self->capacity;
        s32 freeBytes = iopPosition - base - writePosition - MOVIE_IOP_RING_SPARE;
        self->freeBytes = freeBytes + capacity;
        self->freeBytes = self->freeBytes % capacity;
        self->usedBytes = capacity - self->freeBytes;
        self->readPosition = writePosition - self->usedBytes + capacity;
        self->readPosition = self->readPosition % capacity;
    }
}
