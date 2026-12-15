// SPDX-License-Identifier: CC0-1.0
// The loading progress record: InitLoadProgress(rec, barColor, color0, color1, color2) fills it, and
// RunPendingWorldLoad keeps one in a 0x28-byte local and gives it to the
// buffered stream it loads the world from as the stream's owner. The record InitLoadProgress fills
// and returns (pause_menu.cpp): five words, then the four colors it copies from its arguments. Written for this project from what the game's code
// does.
#ifndef LOAD_PROGRESS_H
#define LOAD_PROGRESS_H

#include "shapes.h"

// UpdateLoadProgress takes the first value it is given as the whole and counts
// the updates that bring no change; DrawLoadProgressBar draws the part done in
// the bar color and the rest in one of three colors chosen by that count.
struct LoadProgress {
    s32 active;             // nonzero while the bar is shown
    s32 scale;              // twice the first value
    s32 total;              // the first value
    s32 current;            // the last value
    s32 stalls;             // the updates in a row that kept the value
    Rgba barColor;          // the part done
    Rgba color0;            // the rest, no stall
    Rgba color1;            // the rest, one stall
    Rgba color2;            // the rest, more
};

typedef char check_LoadProgress[sizeof(LoadProgress) == 0x24 ? 1 : -1];

#endif
