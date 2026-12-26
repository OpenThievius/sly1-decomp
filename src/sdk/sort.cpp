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

// Swaps two runs of count bytes a T at a time. There must be at least one T.
template <class T>
static inline void SwapUnits(char* first, char* second, u32 count)
{
    s64 i = count / sizeof(T);
    T* left = (T*)first;
    T* right = (T*)second;
    do {
        T held = *left;
        *left++ = *right;
        *right++ = held;
    } while (--i > 0);
}

// Swaps two runs of count bytes, at least one.
static inline void ExchangeBytes(char* first, char* second, u32 count, SortSwapKind kind)
{
    if (kind <= SORT_SWAP_WORDS) {
        SwapUnits<s64>(first, second, count);
    } else {
        SwapUnits<char>(first, second, count);
    }
}

// The middle one of three elements.
static inline char* MedianOfThree(char* first, char* second, char* third, ElementCompareFn compare)
{
    return compare(first, second) < 0
        ? (compare(second, third) < 0 ? second : (compare(first, third) < 0 ? third : first))
        : (compare(second, third) > 0 ? second : (compare(first, third) < 0 ? first : third));
}

// Swaps two elements.
static inline void SwapElements(char* first, char* second, u32 size, SortSwapKind kind)
{
    if (kind == SORT_SWAP_ONE_WORD) {
        s64 held = *(s64*)first;
        *(s64*)first = *(s64*)second;
        *(s64*)second = held;
    } else {
        ExchangeBytes(first, second, size, kind);
    }
}

// Swaps the count bytes that start at first with the count bytes that end at secondEnd; count may be 0.
static inline void SwapStartWithEnd(char* first, char* secondEnd, s32 count, SortSwapKind kind)
{
    if (count > 0) {
        ExchangeBytes(first, secondEnd - count, count, kind);
    }
}

// Sorts n elements in place (qsort): a quicksort that gathers the elements equal to the pivot at both
// ends, and moves them to the middle afterwards.
void SortElements(void* base, u32 n, u32 size, ElementCompareFn compare)
{
    char* elements = (char*)base;
    char *leftEqualEnd, *left, *right, *rightEqualStart, *lower, *middle, *upper;
    s32 step, delta;
    SortSwapKind kind = (u32)elements % sizeof(s64) != 0 || size % sizeof(s64) != 0 ? SORT_SWAP_BYTES
        : size == sizeof(s64) ? SORT_SWAP_ONE_WORD : SORT_SWAP_WORDS;
    bool swapped = false;
    if (n < SORT_INSERTION_LIMIT) {
        // Insert each element among those before it.
        for (middle = elements + size; middle < elements + n * size; middle += size) {
            for (lower = middle; lower > elements && compare(lower - size, lower) > 0; lower -= size) {
                SwapElements(lower, lower - size, size, kind);
            }
        }
    } else {
        // The pivot, moved to the front: the median of the first, middle and last elements, or of three such
        // medians.
        middle = elements + (n / 2) * size;
        if (n > SORT_INSERTION_LIMIT) {
            lower = elements;
            upper = elements + (n - 1) * size;
            if (n > SORT_NINTHER_LIMIT) {
                step = (n / 8) * size;
                lower = MedianOfThree(lower, lower + step, lower + 2 * step, compare);
                middle = MedianOfThree(middle - step, middle, middle + step, compare);
                upper = MedianOfThree(upper - 2 * step, upper - step, upper, compare);
            }
            middle = MedianOfThree(lower, middle, upper, compare);
        }
        SwapElements(elements, middle, size, kind);
        leftEqualEnd = left = elements + size;
        right = rightEqualStart = elements + (n - 1) * size;
        for (;;) {
            while (left <= right && (delta = compare(left, elements)) <= 0) {
                if (delta == 0) {
                    swapped = true;
                    SwapElements(leftEqualEnd, left, size, kind);
                    leftEqualEnd += size;
                }
                left += size;
            }
            while (left <= right && (delta = compare(right, elements)) >= 0) {
                if (delta == 0) {
                    swapped = true;
                    SwapElements(right, rightEqualStart, size, kind);
                    rightEqualStart -= size;
                }
                right -= size;
            }
            if (left > right) {
                break;
            }
            SwapElements(left, right, size, kind);
            swapped = true;
            left += size;
            right -= size;
        }
        if (!swapped) {
            // No element had to change sides, so take them to be nearly in order, and sort them by insertion.
            for (middle = elements + size; middle < elements + n * size; middle += size) {
                for (lower = middle; lower > elements && compare(lower - size, lower) > 0; lower -= size) {
                    SwapElements(lower, lower - size, size, kind);
                }
            }
        } else {
            // Move the equal elements to the middle, then sort the smaller ones and the larger ones.
            upper = elements + n * size;
            delta = leftEqualEnd - elements < left - leftEqualEnd ? leftEqualEnd - elements : left - leftEqualEnd;
            SwapStartWithEnd(elements, left, delta, kind);
            if (rightEqualStart - right < upper - rightEqualStart - (s32)size) {
                delta = rightEqualStart - right;
            } else {
                delta = upper - rightEqualStart - (s32)size;
            }
            SwapStartWithEnd(left, upper, delta, kind);
            delta = left - leftEqualEnd;
            if ((u32)delta > size) {
                SortElements(elements, delta / size, size, compare);
            }
            delta = rightEqualStart - right;
            if ((u32)delta > size) {
                SortElements(upper - delta, delta / size, size, compare);
            }
        }
    }
}
