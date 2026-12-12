// SPDX-License-Identifier: CC0-1.0
// The loading progress record: InitLoadProgress(rec, barColor, color0, color1, color2) fills it, and
// RunPendingWorldLoad keeps one in a 0x28-byte local and gives it to the
// buffered stream it loads the world from as the stream's owner. The record InitLoadProgress fills and returns (pause_menu.cpp): five words, then
// four words it stores one by one with swl/swr (its arguments 1 to 4 are such words too).
// RunPendingWorldLoad keeps one in a 0x28-byte local. Written for this project from what retail's code
// does (matching/build/swarm/st3/groups.tsv, g4869 and g4870).
#ifndef LOAD_PROGRESS_H
#define LOAD_PROGRESS_H

#include "shapes.h"

// A color of the bar, read as four bytes at an unaligned place.
struct __attribute__((packed)) BarColor { u8 r, g, b, a; };

// UpdateLoadProgress takes the first value it is given as the whole and counts
// the updates that bring no change; DrawLoadProgressBar draws the part done in
// the bar color and the rest in one of three colors chosen by that count.
struct LoadProgress {
    s32 active;             // 0x00: nonzero while the bar is shown
    s32 scale;              // 0x04: twice the first value
    s32 total;              // 0x08: the first value
    s32 current;            // 0x0C: the last value
    s32 stalls;             // 0x10: the updates in a row that kept the value
    union {
        U32P barColorWord;  // 0x14: that color as one word, as InitLoadProgress copies it
        BarColor barColor;  // 0x14: the part done
    };
    union {
        U32P color0Word;    // 0x18: that color as one word, as InitLoadProgress copies it
        BarColor color0;    // 0x18: the rest, no stall
    };
    union {
        U32P color1Word;    // 0x1C: that color as one word, as InitLoadProgress copies it
        BarColor color1;    // 0x1C: the rest, one stall
    };
    union {
        U32P color2Word;    // 0x20: that color as one word, as InitLoadProgress copies it
        BarColor color2;    // 0x20: the rest, more
    };
};

typedef char check_LoadProgress[sizeof(LoadProgress) == 0x24 ? 1 : -1];

#endif
