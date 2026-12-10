// SPDX-License-Identifier: CC0-1.0
// PAL only: for a column sink with more than one column, rearranges size bytes of data in
// chunks of a block per column, through a scratch buffer, from interleaved runs of stride bytes
// to one block per column (PutIopRingSinkByKind, before writing).
void GroupRingBlockColumns(IopRingSink* self, s32 size, u8* data)
{
    if (self->kind != IOP_RING_KIND_COLUMNS) {
        return;
    }
    if (self->columns == 1) {
        return;
    }
    PushBackMemoryMark();
    s32 chunk = self->columns << 10;
    u8* cursor = data;
    u8* scratch = (u8*)AllocateBackMemory(chunk);
    s32 left = size;
    // Each chunk: deal its stride-sized runs to the columns in turn, then copy it back.
    while (left != 0) {
        s32 column = 0;
        s32 row = 0;
        s32 offset = 0;
        for (; offset < chunk; offset += self->stride) {
            CopyMemory(scratch + ((column << 10) + row * self->stride), cursor + offset, (u32)self->stride);
            column++;
            if (column >= self->columns) {
                row++;
                column = 0;
            }
        }
        CopyMemory(cursor, scratch, (u32)chunk);
        cursor += chunk;
        left -= chunk;
    }
    PopBackMemoryMark();
}
