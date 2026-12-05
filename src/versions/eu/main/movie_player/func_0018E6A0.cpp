// SPDX-License-Identifier: CC0-1.0
// Marks the sink empty: all of its capacity free, nothing used, positions at 0 (PAL's sink layout).
void ResetIopRingSink(IopRingSink* self)
{
    s32 capacity = self->capacity;
    self->freeBytes = capacity;
    self->usedBytes = 0;
    self->readPosition = 0;
    self->writePosition = 0;
    self->totalWritten = 0;
}
