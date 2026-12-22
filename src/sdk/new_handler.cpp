// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's support of operator new: the handler of a failed allocation, the placement new, and
// what a failed allocation throws (new.h).
#include "common.h"
#pragma implementation "new.h"
#include "new.h"

// Asks for a new that returns NULL instead of throwing.
struct NoThrow {};

typedef void (*NewHandler)(void);

extern const NoThrow g_noThrow = {};

NewHandler g_newHandler = NULL;

// Sets the function a failed allocation calls (set_new_handler). Returns the last one.
NewHandler ReplaceNewHandler(NewHandler handler)
{
    NewHandler previous = g_newHandler;
    g_newHandler = handler;
    return previous;
}

// The placement new, for objects and for arrays.
void* ReturnPlacement(u32 size, void* place)
{
    return place;
}

void* ReturnArrayPlacement(u32 size, void* place)
{
    return place;
}
