// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_func.h"
#include "memory_reader.h"
#include "stream_sink.h"
#include "ring_buffer.h"
#include "functions/ring_buffer.h"

// An entry of the file's two GCC vtables, written out as tables of functions.
typedef void (*Fn_Table)();

extern "C" void* CopyBytes(void* dst, const void* src, s32 n);

// The file's .rodata, in retail's order: the vtable of the reader's base (its one virtual,
// ReadNothing, returns 0; nothing builds that class) and the memory reader's (g_memoryReaderMethods).
extern const Fn_Table g_baseReaderMethods[6] = { 0, 0, 0, (Fn_Table)ReadNothing, 0, 0 };
extern const Fn_Table g_memoryReaderMethods[6] = { 0, 0, 0, (Fn_Table)ReadMemoryReader, 0, 0 };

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
// from the reader into the ring buffer, one contiguous run at a time up to the wrap point. Advances
// writePos and the filled/written/space counters; gives back the bytes read. A non-positive
// maxBytes makes it do a single pass.
s32 FillRingBuffer(RingBuffer* self, s32 maxBytes, MemoryReader* reader)
{
    s32 total = 0;
    s32 remaining = maxBytes;
    if (maxBytes <= 0 || self->space < maxBytes) {
        remaining = self->space;
    }
    while (remaining != 0) {
        s32 untilWrap = self->size - self->writePos;
        s32 chunk = remaining < untilWrap ? remaining : untilWrap;
        // The reader's virtual read, called on the reader adjusted by the vtable's this-offset
        s32 got = reader->methods->read((MemoryReader*)((u8*)reader + reader->methods->adj1), chunk, self->buf + self->writePos);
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
// Advances readPos; the moved bytes stay held (until ConsumeSpan) while the sink reports itself
// idle, else they are free space at once. Gives back the bytes moved. A non-positive maxBytes makes
// it do a single pass.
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
        if (sink->Idle() != 0)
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
        reader.methods = (const MemoryReaderMethods*)g_memoryReaderMethods;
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

// Reads up to want bytes from the memory reader into dst, advances it and gives back the count
// read.
s32 ReadMemoryReader(MemoryReader* self, s32 want, void* dst)
{
    s32 count = self->remain;
    u8* base = self->base;
    s32 pos = self->pos;
    if (want < count) {
        count = want;
    }
    CopyBytes(dst, base + pos, count);
    self->pos += count;
    self->remain -= count;
    return count;
}

// A reader that gives back no data: always 0.
int ReadNothing()
{
    return 0;
}

LINKER_REMNANT(func_0013CCF0);
