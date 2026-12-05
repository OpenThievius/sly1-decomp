// SPDX-License-Identifier: CC0-1.0
// PAL only: for a kind 0x10 sink with more than one column, rearranges len bytes of dst in chunks
// of columns << 10 bytes, through a scratch buffer, from interleaved to one kilobyte per column.
void GroupRingBlockColumns(IopRingSink* self, s32 len, u8* dst)
{
    if (self->kind != 0x10) {
        return;
    }
    if (self->columns == 1) {
        return;
    }
    PushBackMemoryMark();
    s32 chunk = self->columns << 10;
    u8* p = dst;
    u8* buf = (u8*)AllocateBackMemory(chunk);
    s32 rem = len;
    // Each chunk: deal its stride-sized pieces to the columns in turn, then copy it back.
    while (rem != 0) {
        s32 col = 0;
        s32 row = 0;
        s32 off = 0;
        for (; off < chunk; off += self->stride) {
            CopyMemory(buf + ((col << 10) + row * self->stride), p + off, (u32)self->stride);
            col++;
            if (col >= self->columns) {
                row++;
                col = 0;
            }
        }
        CopyMemory(p, buf, (u32)chunk);
        p += chunk;
        rem -= chunk;
    }
    PopBackMemoryMark();
}
