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

// Sets the bit reader up to read from data on, in a ring buffer of ringSize bytes from
// ringStart, and fills its window (DemultiplexPacks calls it).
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

// Returns the next bitCount bits (1 to 32) of the window without consuming them.
s32 PeekBits(BitReader* self, s32 bitCount)
{
    return self->window >> (64 - bitCount);
}

// Consumes bitCount bits and refills the window; returns the new count of consumed bits
// (retail leaves it in $v0; no caller reads it). The loop tests a local copy of the loaded count, and the byte is read into its own local: with
// the return, these are insns gcse still sees and later passes delete, and they give its
// expression table the 21 buckets whose order gives bitCount's widening its register before the
// consumed count's (docs/TOOLCHAIN.md, "Sony's compiler: the same bucket order").
u64 AdvanceBits(BitReader* self, s32 bitCount)
{
    // Drop the consumed bits, then load whole bytes below the loaded ones while a byte still fits
    // in the 64-bit window, wrapping at the ring buffer's end
    self->window <<= bitCount;
    u32 loaded = self->loaded -= bitCount;
    while (loaded <= 64 - 8) {
        u8* cursor = (u8*)self->next;
        u8 byte = *cursor++;
        self->window |= (u64)byte << (64 - 8 - self->loaded);
        self->next = (u32)cursor;
        if ((u32)cursor >= self->bufEnd) {
            self->next = self->bufStart;
        }
        loaded = self->loaded += 8;
    }
    return self->consumed += bitCount;
}

// Returns the next bitCount bits (1 to 32) and consumes them.
u32 ReadBits(BitReader* self, s32 bitCount)
{
    u32 value = PeekBits(self, bitCount);
    AdvanceBits(self, bitCount);
    return value;
}

// Returns the next bit and consumes it.
s32 ReadBit(BitReader* self)
{
    s32 bit = PeekBits(self, 1);
    AdvanceBits(self, 1);
    return bit;
}

// Consumes a number of whole bytes: drops the window, moves to the byte that many bytes past the
// consumed count (the reader must be on a byte boundary), wrapping at the ring buffer's end, and
// refills the window.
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

// Returns the buffer address of the byte at a bit count from where the reader started (its
// origin), wrapping at the ring buffer's end (DemultiplexPacks: a packet's and its payload's
// address).
u32 GetPositionAhead(BitReader* self, s32 bitPosition)
{
    u32 position = self->origin + (bitPosition >> 3);
    if (position >= self->bufEnd) {
        position -= self->bufSize;
    }
    return position;
}
