// SPDX-License-Identifier: CC0-1.0
// Only in PAL: writes up to count bytes of buf into the IOP's ring, block by block; for kind 0x10 it first rearranges the columns and marks the slot of each block in the data.
void GroupRingBlockColumns(IopRingSink* self, s32 len, u8* dst);
s32 WriteIopRingBlockByKind(IopRingSink* self, s32 size, u8* buf);

s32 PutIopRingSinkByKind(IopRingSink* self, s32 count, u8* buf)
{
    s32 n = count;
    s32 total = 0;
    s32 left = n;
    s32 r;

    if (left <= 0 || self->freeBytes < left) {
        left = self->freeBytes;
    }
    if (self->kind == 0x10) {
        left &= -(self->columns << 10);
        GroupRingBlockColumns(self, left, buf);
    } else {
        left &= -0x400;
    }
    while (left != 0) {
        s32 chunk;
        s32 avail = self->capacity - self->writePosition;
        if (left < avail) {
            chunk = left;
        } else {
            chunk = avail;
        }
        u8* dst = buf + total;
        if (self->kind == 0x10) {
            s32 slot = self->totalWritten / 1024 / self->columns % 4;
            chunk = 0x400;
            if (slot == 0) {
                dst[1] = 6;
                dst[0x11] = 2;
            } else if (slot == 3) {
                dst[0x3F1] = slot;
            }
        }
        r = WriteIopRingBlockByKind(self, chunk, dst);
        if (r == 0) {
            break;
        }
        total += r;
        left -= r;
        self->writePosition += r;
        self->writePosition = self->writePosition % self->capacity;
        self->usedBytes += r;
        self->freeBytes -= r;
        self->totalWritten += r;
        if (n <= 0) {
            break;
        }
    }
    return total;
}
