// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's operator new for arrays.
#include "common.h"
#include "new.h"
#include "functions/heap.h"

// Allocates an object from the game's heap, which does not fail: it never throws.
void* AllocateOrThrow(u32 size) throw(bad_alloc)
{
    return AllocateObjectMemory(size);
}
