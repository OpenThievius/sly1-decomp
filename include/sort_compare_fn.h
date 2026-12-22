// SPDX-License-Identifier: CC0-1.0
// The orders of the two sorts: negative, 0 or positive as the first element goes before, with or after the
// second.
#ifndef SORT_COMPARE_FN_H
#define SORT_COMPARE_FN_H

#include "common.h"

// HeapSortRecords, whose records are pointers.
typedef s32 (*SortCompareFn)(void* a, void* b);
// SortElements, the C library's qsort.
typedef s32 (*ElementCompareFn)(const void* first, const void* second);

#endif
