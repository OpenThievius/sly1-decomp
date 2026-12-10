// SPDX-License-Identifier: CC0-1.0
// PAL's IopRingSink::Put: writes up to count bytes of data into the IOP's ring, block by block; a
// column sink first groups the columns and marks the slot of each block in the data.
void GroupRingBlockColumns(IopRingSink* self, s32 size, u8* data);
s32 WriteIopRingBlockByKind(IopRingSink* self, s32 size, u8* data);

s32 IopRingSink::Put(s32 count, u8* data)
{
    s32 total = 0;
    s32 left = count;

    // How much: whole blocks (a block per column for a column sink) of the free space.
    if (count <= 0 || freeBytes < count) {
        left = freeBytes;
    }
    if (kind == IOP_RING_KIND_COLUMNS) {
        left &= -(columns << 10);
        GroupRingBlockColumns(this, left, data);
    } else {
        left &= -MOVIE_IOP_RING_BLOCK;
    }
    // Write block by block, wrapping at the ring's end; a column sink writes a block at a time
    // and marks the first and last of each four [inference: SPU2 ADPCM loop flags].
    while (left != 0) {
        s32 chunk;
        s32 toEnd = capacity - writePosition;
        if (left < toEnd) {
            chunk = left;
        } else {
            chunk = toEnd;
        }
        u8* block = data + total;
        if (kind == IOP_RING_KIND_COLUMNS) {
            s32 slot = totalWritten / 1024 / columns % 4;
            chunk = IOP_RING_COLUMN_BLOCK;
            if (slot == 0) {
                block[1] = 6;
                block[0x11] = 2;
            } else if (slot == 3) {
                block[0x3F1] = slot;
            }
        }
        s32 written = WriteIopRingBlockByKind(this, chunk, block);
        if (written == 0) {
            break;
        }
        total += written;
        left -= written;
        writePosition += written;
        writePosition = writePosition % capacity;
        usedBytes += written;
        freeBytes -= written;
        totalWritten += written;
        if (count <= 0) {
            break;
        }
    }
    return total;
}
