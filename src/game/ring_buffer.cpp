// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "memory_reader.h"
#include "stream_sink.h"
#include "ring_buffer.h"
#include "functions/ring_buffer.h"
#include "fn_table.h"

extern "C" void* CopyBytes(void* dst, const void* src, s32 n);

// Sets the ring's size and buffer and resets it.
void InitRingBuffer(RingBuffer* ring, s32 size, u8* buffer)
{
    ring->size = size;
    ring->buf = buffer;
    ResetRingBuffer(ring);
}

// Empties the ring: all its space free and its positions at 0.
void ResetRingBuffer(RingBuffer* ring)
{
    ring->written = 0;
    ring->held = 0;
    ring->filled = 0;
    ring->readPos = 0;
    ring->writePos = 0;
    ring->space = ring->size;
}

// Reads up to maxBytes bytes (all of the free space where maxBytes is not positive or exceeds it)
// from the source into the ring buffer, one contiguous run at a time up to the wrap point. Advances
// writePos and the filled/written/space counters; gives back the bytes read. A non-positive
// maxBytes makes it do a single pass.
s32 FillRingBuffer(RingBuffer* self, s32 maxBytes, ByteSource* source)
{
    s32 total = 0;
    s32 remaining = maxBytes;
    if (maxBytes <= 0 || self->space < maxBytes) {
        remaining = self->space;
    }
    while (remaining != 0) {
        s32 untilWrap = self->size - self->writePos;
        s32 chunk = remaining < untilWrap ? remaining : untilWrap;
        s32 got = source->Read(chunk, self->buf + self->writePos);
        if (got == 0) {
            break;
        }
        total += got;
        remaining -= got;
        self->writePos += got;
        self->writePos %= self->size;
        self->filled += got;
        self->space -= got;
        self->written += got;
        if (maxBytes <= 0) {
            break;
        }
    }
    return total;
}

// Moves up to maxBytes bytes (all of the filled bytes where maxBytes is not positive or exceeds
// them) from the ring buffer into the sink, one contiguous run at a time up to the wrap point.
// Advances readPos; the moved bytes stay held (until ConsumeSpan) when the sink reads them in
// place (ReadsInPlace: a DMA from the ring's memory), else they are free space at once. Gives back
// the bytes moved. A non-positive maxBytes makes it do a single pass.
s32 DrainRingBuffer(RingBuffer* self, s32 maxBytes, TransferSink* sink)
{
    s32 total = 0;
    s32 remaining = maxBytes;
    if (remaining <= 0 || self->filled < remaining)
        remaining = self->filled;
    while (remaining != 0) {
        s32 chunk = self->size - self->readPos;
        if (remaining < chunk)
            chunk = remaining;
        s32 moved = sink->Put(chunk, self->buf + self->readPos);
        if (moved == 0)
            break;
        self->readPos += moved;
        self->readPos %= self->size;
        self->filled -= moved;
        if (sink->ReadsInPlace() != 0)
            self->held += moved;
        else
            self->space += moved;
        remaining -= moved;
        total += moved;
        if (maxBytes <= 0)
            break;
    }
    return total;
}

// Puts count bytes from memory into the ring buffer, through a memory reader; gives back the
// number taken, 0 for count 0.
s32 FillRingBufferFromMemory(RingBuffer* self, s32 count, void* src)
{
    if (count != 0) {
        MemoryReader reader;
        reader.base = (u8*)src;
        reader.remain = count;
        reader.size = count;
        reader.pos = 0;
        return FillRingBuffer(self, count, &reader);
    }
    return 0;
}

// Releases count held bytes (all of them for 0) back as free space, once the sink is done with them.
void ConsumeSpan(RingBuffer* ring, s32 count)
{
    if (count == 0) {
        count = ring->held;
        if (count == 0) {
            return;
        }
    }
    ring->space += count;
    ring->held -= count;
}

// Copies up to want bytes of the block into dst, moves past them and gives back the count copied.
s32 MemoryReader::Read(s32 want, void* dst)
{
    s32 count = remain;
    if (want < count) {
        count = want;
    }
    CopyBytes(dst, base + pos, count);
    pos += count;
    remain -= count;
    return count;
}

// An empty source has no bytes to give: always 0.
s32 EmptySource::Read(s32 count, void* dst)
{
    return 0;
}
