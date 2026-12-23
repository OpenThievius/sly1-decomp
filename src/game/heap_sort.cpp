// SPDX-License-Identifier: CC0-1.0
// Heap sort of a table of records, by an order the caller gives (HeapSortRecords).
#include "common.h"
#include "sort_compare_fn.h"
#include "functions/heap_sort.h"

// Swaps two records of a table of records of stride bytes (a multiple of 4).
void SwapSortRecords(u8* base, s32 stride, s32 rowB, s32 rowA)
{
    s32* b = (s32*)(base + rowB * stride);
    s32* a = (s32*)(base + rowA * stride);
    for (s32 left = stride; left > 0; left -= sizeof(s32)) {
        s32 wordA = *a;
        s32 wordB = *b;
        *b = wordA;
        *a = wordB;
        a++;
        b++;
    }
}

// Heap sort, in place, of n records of size bytes (a multiple of 4) by compare (compare(a, b) < 0 puts a
// first).
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn compare)
{
    u8* base = (u8*)records;
    if (n < 2) {
        return;
    }
    s32 last = n - 1;
    s32 start = n / 2;
    // First build the heap, sifting down each parent from the middle back to the root; then
    // repeatedly swap the root (the greatest) with the heap's last record, shrink the heap and
    // sift the new root down.
    for (;;) {
        if (start > 0) {
            start--;
        } else {
            SwapSortRecords(base, size, last, 0);
            if (last-- < 2) {
                return;
            }
        }
        // Sift down from start: swap with the greater child while it is greater.
        s32 parent = start;
        s32 child = 2 * parent + 1;
        if (last < child) {
            continue;
        }
        for (;;) {
            if (child < last && compare(base + child * size, base + (child + 1) * size) < 0) {
                child++;
            }
            if (compare(base + parent * size, base + child * size) < 0) {
                SwapSortRecords(base, size, parent, child);
                parent = child;
                child += child + 1;
                if (last < child) {
                    break;
                }
            } else {
                break;
            }
        }
    }
}
