// SPDX-License-Identifier: CC0-1.0
// An allocator that hands out one piece after the other of a range (GS memory blocks, texture_upload.cpp).
#ifndef BUMP_ALLOCATOR_H
#define BUMP_ALLOCATOR_H

#include "common.h"

struct BumpAllocator {
    s32 start;
    s32 next;               // the first free unit
    s32 limit;              // the range's end; unused
};

#endif
