// SPDX-License-Identifier: CC0-1.0
// The comparisons the two sorts order by: HeapSortRecords' (src/game/collider.cpp), negative
// puts a before b, and SortElements' (src/sdk/sort.cpp, the C library's qsort), negative, zero or
// positive as first sorts before, with or after second. Written for this project from what the
// game's code does.
#ifndef SORT_COMPARE_FN_H
#define SORT_COMPARE_FN_H

#include "common.h"

typedef s32 (*SortCompareFn)(void* a, void* b);
typedef s32 (*ElementCompareFn)(const void* first, const void* second);

#endif
