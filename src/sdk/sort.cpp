// SPDX-License-Identifier: CC0-1.0
// The C library's sort.
#include "common.h"
#include "sort_compare_fn.h"

// How elements are swapped, by their size and alignment.
enum SortSwapKind {
    SORT_SWAP_ONE_WORD = 0,     // a 64-bit word
    SORT_SWAP_WORDS = 1,
    SORT_SWAP_BYTES = 2
};

#define SORT_INSERTION_LIMIT 7      // fewer elements are sorted by insertion
#define SORT_NINTHER_LIMIT 40       // more elements get a better pivot

// Swaps two runs of count bytes.
static inline void ExchangeBytes(char* first, char* second, s32 count, s32 kind)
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
static inline char* MedianOfThree(char* first, char* second, char* third, ElementCompareFn compare)
{
    return compare(first, second) < 0
        ? (compare(second, third) < 0 ? second : (compare(first, third) < 0 ? third : first))
        : (compare(second, third) > 0 ? second : (compare(first, third) < 0 ? first : third));
}

// The parts of SortElements, on its variables: a swap of two elements,
#define SWAP_ELEMENTS(first, second) \
    if (kind == SORT_SWAP_ONE_WORD) { \
        s64 held = *(s64*)(first); \
        *(s64*)(first) = *(s64*)(second); \
        *(s64*)(second) = held; \
    } else \
        ExchangeBytes(first, second, size, kind)

// a sort by insertion, for a few elements or for ones nearly in order,
#define INSERTION_SORT() \
    for (middle = (char*)base + size; middle < (char*)base + n * size; middle += size) \
        for (lower = middle; lower > (char*)base && compare(lower - size, lower) > 0; lower -= size) { \
            SWAP_ELEMENTS(lower, lower - size); \
        }

// and a swap of two runs of bytes, which may be empty.
#define BLOCK_SWAP(first, second, count) \
    if ((count) > 0) ExchangeBytes(first, second, count, kind)

// Sorts count elements in place (qsort): a quicksort that gathers the elements equal to the pivot at both
// ends, and moves them to the middle afterwards.
void SortElements(void* base, u32 n, u32 size, ElementCompareFn compare)
{
    char *leftEqualEnd, *left, *right, *rightEqualStart, *lower, *middle, *upper;
    s32 step, delta, kind, swapped;

    kind = ((u32)base % sizeof(s64)) || size % sizeof(s64) ? SORT_SWAP_BYTES
        : size == sizeof(s64) ? SORT_SWAP_ONE_WORD : SORT_SWAP_WORDS;
    swapped = 0;
    if (n < SORT_INSERTION_LIMIT) {
        INSERTION_SORT();
    } else {
        // The pivot, moved to the front: the median of the first, middle and last elements, or of three such
        // medians.
        middle = (char*)base + (n / 2) * size;
        if (n > SORT_INSERTION_LIMIT) {
            lower = (char*)base;
            upper = (char*)base + (n - 1) * size;
            if (n > SORT_NINTHER_LIMIT) {
                step = (n / 8) * size;
                lower = MedianOfThree(lower, lower + step, lower + 2 * step, compare);
                middle = MedianOfThree(middle - step, middle, middle + step, compare);
                upper = MedianOfThree(upper - 2 * step, upper - step, upper, compare);
            }
            middle = MedianOfThree(lower, middle, upper, compare);
        }
        SWAP_ELEMENTS((char*)base, middle);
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
            // Nothing moved, so the elements are nearly in order.
            INSERTION_SORT();
        } else {
            // Move the equal elements to the middle, then sort the smaller ones and the larger ones.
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
                SortElements(upper - delta, delta / size, size, compare);
            }
        }
    }
}
