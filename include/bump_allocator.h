// SPDX-License-Identifier: CC0-1.0
// Three words InitBumpAllocator(allocator, start, limit) sets to { start, start, limit }
// (texture_upload.cpp): AllocateBump hands out the next size units and moves the cursor past them
// (returning the old one), ResetBumpAllocator puts the cursor back at the start, PlaceMaskedImages
// reads the cursor. g_bumpAllocator is one (texture_upload.cpp defines it; its label runs 0x10 bytes),
// UploadImagesByMask and LoadScreenResources keep one on their stacks. Written for this project from what
// retail's code does (matching/build/swarm/st3/groups.tsv, g1873).
#ifndef BUMP_ALLOCATOR_H
#define BUMP_ALLOCATOR_H

#include "common.h"

struct BumpAllocator {
    s32 start;              // 0x00: the first argument
    s32 next;               // 0x04: the cursor; AllocateBump advances it, PlaceMaskedImages rounds it
    s32 limit;              // 0x08: the second argument; stored, no code reads it
};

extern BumpAllocator g_bumpAllocator;        // texture_upload.cpp

#endif
