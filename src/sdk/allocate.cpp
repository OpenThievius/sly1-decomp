// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's allocation: it takes the memory from the game's allocator
// (AllocateObjectMemory) and may throw only bad_alloc, an exception specification that gives the
// object its exception and frame tables. Its one constant is the "bad_alloc" literal
// of include/new.h. C++ (config/cflags.tsv). Written for this project.
#include "common.h"
#include "new.h"
#include "functions/heap.h"

// The C++ runtime's operator new: returns a block of size bytes from the game's allocator
// (AllocateObjectMemory), with an exception specification allowing only bad_alloc; the function
// itself has no failure path.
void* AllocateOrThrow(u32 size) throw(bad_alloc)
{
    return AllocateObjectMemory(size);
}
