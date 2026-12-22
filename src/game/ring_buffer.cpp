// SPDX-License-Identifier: CC0-1.0
// The ring buffers the movie player streams through, and the sources of bytes that fill them.
#include "common.h"
#include "memory_reader.h"
#include "stream_sink.h"
#include "ring_buffer.h"
#include "functions/ring_buffer.h"
#include "functions/memory_copy.h"

// Sets the ring's size and buffer and resets it.
void InitRingBuffer(RingBuffer* self, s32 size, u8* buffer)
{
    self->size = size;
    self->buf = buffer;
    ResetRingBuffer(self);
}

// Empties the ring: all its space free and its positions at 0.
void ResetRingBuffer(RingBuffer* self)
{
    self->written = 0;
    self->held = 0;
    self->filled = 0;
    self->readPos = 0;
    self->writePos = 0;
    self->space = self->size;
}

// Fills the ring from the source with up to maxBytes bytes, one contiguous run at a time; with
// maxBytes 0 or less, with a single run of as many as fit. Gives back the count read.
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

// Moves up to maxBytes bytes from the ring into the sink, one contiguous run at a time; with
// maxBytes 0 or less, a single run of all there are. The bytes are free space again at once, or
// once ReleaseRingBufferBytes is called when the sink reads them in place. Gives back the count
// moved.
s32 DrainRingBuffer(RingBuffer* self, s32 maxBytes, TransferSink* sink)
{
    s32 total = 0;
    s32 remaining = maxBytes;
    if (remaining <= 0 || self->filled < remaining) {
        remaining = self->filled;
    }
    while (remaining != 0) {
        s32 chunk = self->size - self->readPos;
        if (remaining < chunk) {
            chunk = remaining;
        }
        s32 moved = sink->Put(chunk, self->buf + self->readPos);
        if (moved == 0) {
            break;
        }
        self->readPos += moved;
        self->readPos %= self->size;
        self->filled -= moved;
        if (sink->ReadsInPlace() != 0) {
            self->held += moved;
        } else {
            self->space += moved;
        }
        remaining -= moved;
        total += moved;
        if (maxBytes <= 0) {
            break;
        }
    }
    return total;
}

// Fills the ring with count bytes from memory; gives back the number taken.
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

// Frees count of the bytes held for a sink that reads them in place (all of them for 0), once it is
// done with them.
void ReleaseRingBufferBytes(RingBuffer* self, s32 count)
{
    if (count == 0) {
        count = self->held;
        if (count == 0) {
            return;
        }
    }
    self->space += count;
    self->held -= count;
}

// Copies the block's next bytes, up to want of them, and gives back the count copied.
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

s32 EmptySource::Read(s32, void*)
{
    return 0;
}
