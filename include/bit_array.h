// SPDX-License-Identifier: CC0-1.0
// Flags packed eight to a byte, the first in the lowest bit of the first byte.
#ifndef BIT_ARRAY_H
#define BIT_ARRAY_H

#include "common.h"

// Returns whether a flag is set, as a nonzero bit.
static inline s32 TestBit(const u8* bits, s32 index)
{
    return bits[index / 8] & (1 << (index & 7));
}

static inline void SetBit(u8* bits, s32 index)
{
    bits[index / 8] |= 1 << (index & 7);
}

static inline void ClearBit(u8* bits, s32 index)
{
    bits[index / 8] &= ~(1 << (index & 7));
}

#endif
