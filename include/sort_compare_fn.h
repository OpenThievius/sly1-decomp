// SPDX-License-Identifier: CC0-1.0
// The comparison HeapSortRecords (src/game/collider.cpp) orders its records by: negative puts a
// before b. Written for this project from what the game's code does.
#ifndef SORT_COMPARE_FN_H
#define SORT_COMPARE_FN_H

#include "common.h"

typedef s32 (*SortCompareFn)(void* a, void* b);

#endif
