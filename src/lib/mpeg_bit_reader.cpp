// SPDX-License-Identifier: CC0-1.0
// The MPEG library's bit reader over a ring buffer, from 0x2115C0 to 0x2117D0, built whole
// (config/us/files.tsv): its set-up (InitBitReader), the peek at the next bits
// (PeekBits), the advance that refills the 64-bit window a byte at a time, wrapping at the
// buffer's end (AdvanceBits), the read of n bits and of one bit (ReadBits,
// ReadBit), the skip of whole bytes (SkipBytes) and the position a number of bits
// ahead (GetPositionAhead). The demultiplexer (src/lib/mpeg_demultiplexer.cpp) is its only user; it reads
// no IPU register and has no data. Both edges are chosen: the MPEG library's DMA code before it
// never calls it and the IPU library's transfers after it start at 0x2117D0, but no data or
// padding decides either edge. Written for this project from
// retail's code.
#include "common.h"
#include "mpeg_bit_reader.h"

// Sets the bit reader up over a ring buffer (DemultiplexPacks calls it).
void InitBitReader(BitReader* self, u32 data, u32 ringStart, u32 ringSize)
{
    self->origin = data;
    self->next = data;
    self->window = 0;
    self->loaded = 0;
    self->consumed = 0;
    self->bufStart = ringStart;
    self->bufEnd = ringStart + ringSize;
    self->bufSize = ringSize;
    AdvanceBits(self, 0);
}

// Returns the next bits of the bit reader's window without consuming them.
s32 PeekBits(BitReader* self, s32 n)
{
    return self->window >> (64 - n);
}

// Returns the new count of consumed bits (retail leaves it in $v0; no caller reads it). The
// loop tests a local copy of the loaded count, and the byte is read into its own local: with
// the return, these are insns gcse still sees and later passes delete, and they give its
// expression table the 21 buckets whose order gives n's widening its register before the
// consumed count's (docs/TOOLCHAIN.md, "Sony's compiler: the same bucket order").
u64 AdvanceBits(BitReader* self, s32 n)
{
    self->window <<= n;
    u32 loaded = self->loaded -= n;
    while (loaded < 57) {
        u8* p = (u8*)self->next;
        u8 c = *p++;
        self->window |= (u64)c << (56 - self->loaded);
        self->next = (u32)p;
        if ((u32)p >= self->bufEnd) {
            self->next = self->bufStart;
        }
        loaded = self->loaded += 8;
    }
    return self->consumed += n;
}

// Returns the next n bits and consumes them.
u32 ReadBits(BitReader* self, s32 n)
{
    u32 r = PeekBits(self, n);
    AdvanceBits(self, n);
    return r;
}

// Returns the next bit and consumes it.
s32 ReadBit(BitReader* self)
{
    s32 r = PeekBits(self, 1);
    AdvanceBits(self, 1);
    return r;
}

// Consumes a number of whole bytes.
void SkipBytes(BitReader* self, s32 bytes)
{
    self->window = 0;
    self->loaded = 0;
    self->consumed += bytes << 3;
    self->next = self->origin + (s32)(self->consumed >> 3);
    if (self->next >= self->bufEnd) {
        self->next -= self->bufSize;
    }
    AdvanceBits(self, 0);
}

// Returns the buffer position a number of bits ahead of the reader.
u32 GetPositionAhead(BitReader* stream, s32 amount)
{
    u32 position = stream->origin + (amount >> 3);
    if (position >= stream->bufEnd) {
        position -= stream->bufSize;
    }
    return position;
}
