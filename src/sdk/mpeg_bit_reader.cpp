// SPDX-License-Identifier: CC0-1.0
// The MPEG library's bit reader over a ring buffer (mpeg_bit_reader.h).
#include "common.h"
#include "mpeg_bit_reader.h"
#include "functions/mpeg_bit_reader.h"

// Sets the bit reader up to read from data on, in a ring buffer of ringSize bytes from ringStart.
void InitBitReader(BitReader* self, u8* data, u8* ringStart, u32 ringSize)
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

// Consumes bitCount bits and refills the window; returns how many have been consumed in all.
u64 AdvanceBits(BitReader* self, s32 bitCount)
{
    self->window <<= bitCount;
    u32 loaded = self->loaded -= bitCount;
    // Load bytes while one still fits in the window.
    while (loaded <= 64 - 8) {
        u8* cursor = self->next;
        u8 byte = *cursor++;
        self->window |= (u64)byte << (64 - 8 - self->loaded);
        self->next = cursor;
        if (cursor >= self->bufEnd) {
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

// Consumes a number of whole bytes; the reader must be on a byte boundary.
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

// Returns the address of the byte a number of bits after where the reader started.
u8* GetPositionAhead(BitReader* self, s32 bitPosition)
{
    u8* position = self->origin + (bitPosition >> 3);
    if (position >= self->bufEnd) {
        position -= self->bufSize;
    }
    return position;
}
