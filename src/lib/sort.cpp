// SPDX-License-Identifier: CC0-1.0
// The C library's sort, its own object from 0x1F5CD0 to 0x1F66F4, padded to 0x1F66F8 where the
// next object starts on 8 (config/us/files.tsv): one function, word for word a member of the
// toolchain's libc.a built from a .c source. No data of its own.
#include "common.h"

// How elements are swapped: as one 64-bit word, as several, or byte by byte (unaligned).
enum SortSwapKind { SORT_SWAP_ONE_WORD = 0, SORT_SWAP_WORDS = 1, SORT_SWAP_BYTES = 2 };
// Below this many elements a part is sorted by insertion; above the second the pivot is the
// median of three medians.
#define SORT_INSERTION_LIMIT 7
#define SORT_NINTHER_LIMIT 40

// The caller's comparison: negative, zero or positive as first sorts before, with or after second.
typedef s32 (*CompareFn)(const void* first, const void* second);

struct SortHelpers {
    // Exchanges count bytes at first and second, by 64-bit words when kind allows it.
    static inline void Exchange(char* first, char* second, s32 count, s32 kind)
    {
        if (kind <= SORT_SWAP_WORDS) {
            s64 i = count / sizeof(s64);
            s64* left = (s64*)first;
            s64* right = (s64*)second;
            do {
                s64 held = *left;
                *left++ = *right;
                *right++ = held;
            } while (--i > 0);
        } else {
            s64 i = count / sizeof(char);
            char* left = first;
            char* right = second;
            do {
                char held = *left;
                *left++ = *right;
                *right++ = held;
            } while (--i > 0);
        }
    }

    // The middle one of three elements.
    static inline char* Median(char* first, char* second, char* third, CompareFn compare)
    {
        return compare(first, second) < 0
            ? (compare(second, third) < 0 ? second : (compare(first, third) < 0 ? third : first))
            : (compare(second, third) > 0 ? second : (compare(first, third) < 0 ? first : third));
    }
};

// Swaps two elements (on SortElements' kind and size).
#define SWAP_ELEMENTS(first, second) \
    if (kind == SORT_SWAP_ONE_WORD) { \
        s64 held = *(s64*)(first); \
        *(s64*)(first) = *(s64*)(second); \
        *(s64*)(second) = held; \
    } else \
        SortHelpers::Exchange(first, second, size, kind)

// Sorts the n elements at base by insertion (small or nearly sorted parts). A macro on the
// caller's locals: as an inline function (tried) the code changes.
#define INSERTION_SORT() \
    for (middle = (char*)base + size; middle < (char*)base + n * size; middle += size) \
        for (lower = middle; lower > (char*)base && compare(lower - size, lower) > 0; lower -= size) { \
            SWAP_ELEMENTS(lower, lower - size); \
        }

// Swaps two runs of count bytes, if any.
#define BLOCK_SWAP(first, second, count) \
    if ((count) > 0) SortHelpers::Exchange(first, second, count, kind)

// Sorts n elements of a given size in place with a three-way-partition quicksort and the caller's
// comparison: insertion sort for small parts, a median of three (of nine for large ones) as the
// pivot, elements equal to it gathered at both ends and moved to the middle afterwards.
// GatherAxisCurveTimes and MergeOverlappingSpans sort with it.
void SortElements(void* base, u32 n, u32 size, CompareFn compare)
{
    char *leftEqualEnd, *left, *right, *rightEqualStart, *lower, *middle, *upper;
    s32 step, delta, kind, swapped;

again:
    // How to swap: one 64-bit word, words, or bytes for unaligned elements.
    kind = ((u32)base % sizeof(s64)) || size % sizeof(s64) ? SORT_SWAP_BYTES : size == sizeof(s64) ? SORT_SWAP_ONE_WORD : SORT_SWAP_WORDS;
    swapped = 0;
    if (n < SORT_INSERTION_LIMIT) {
        INSERTION_SORT();
        return;
    }
    // The pivot: the median of the first, middle and last (pseudo-median of nine for large
    // arrays), moved to the front.
    middle = (char*)base + (n / 2) * size;
    if (n > SORT_INSERTION_LIMIT) {
        lower = (char*)base;
        upper = (char*)base + (n - 1) * size;
        if (n > SORT_NINTHER_LIMIT) {
            step = (n / 8) * size;
            lower = SortHelpers::Median(lower, lower + step, lower + 2 * step, compare);
            middle = SortHelpers::Median(middle - step, middle, middle + step, compare);
            upper = SortHelpers::Median(upper - 2 * step, upper - step, upper, compare);
        }
        middle = SortHelpers::Median(lower, middle, upper, compare);
    }
    SWAP_ELEMENTS((char*)base, middle);
    // Partition, gathering elements equal to the pivot at both ends.
    leftEqualEnd = left = (char*)base + size;
    right = rightEqualStart = (char*)base + (n - 1) * size;
    for (;;) {
        while (left <= right && (delta = compare(left, base)) <= 0) {
            if (delta == 0) {
                swapped = 1;
                SWAP_ELEMENTS(leftEqualEnd, left);
                leftEqualEnd += size;
            }
            left += size;
        }
        while (left <= right && (delta = compare(right, base)) >= 0) {
            if (delta == 0) {
                swapped = 1;
                SWAP_ELEMENTS(right, rightEqualStart);
                rightEqualStart -= size;
            }
            right -= size;
        }
        if (left > right) {
            break;
        }
        SWAP_ELEMENTS(left, right);
        swapped = 1;
        left += size;
        right -= size;
    }
    if (swapped == 0) {
        // Nothing moved: the part is nearly sorted, finish it by insertion.
        INSERTION_SORT();
        return;
    }
    // Move the equal runs to the middle, then sort the smaller-than and larger-than parts (the
    // second by looping back).
    upper = (char*)base + n * size;
    delta = leftEqualEnd - (char*)base < left - leftEqualEnd ? leftEqualEnd - (char*)base : left - leftEqualEnd;
    BLOCK_SWAP((char*)base, left - delta, delta);
    if (rightEqualStart - right < upper - rightEqualStart - (s32)size) {
        delta = rightEqualStart - right;
    } else {
        delta = upper - rightEqualStart - (s32)size;
    }
    BLOCK_SWAP(left, upper - delta, delta);
    if ((u32)(delta = left - leftEqualEnd) > size) {
        SortElements(base, delta / size, size, compare);
    }
    if ((u32)(delta = rightEqualStart - right) > size) {
        base = upper - delta;
        n = delta / size;
        // A goto: an outer for (;;) left by return, break or continue changes the code.
        goto again;
    }
}
