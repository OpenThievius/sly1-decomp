// SPDX-License-Identifier: CC0-1.0
// The loading bar's state (InitLoadProgress, UpdateLoadProgress, DrawLoadProgressBar): the loader
// reports how much is left, and the bar shows how much of the first count is done.
#ifndef LOAD_PROGRESS_H
#define LOAD_PROGRESS_H

#include "shapes.h"

struct LoadProgress {
    s32 active;             // whether the bar is drawn
    s32 scale;              // what the bar's full width stands for: twice the whole
    s32 total;              // the whole: the first count
    s32 remaining;          // the last count
    s32 stalls;             // how many updates in a row brought no change
    Rgba barColor;          // the part done
    Rgba restColor;         // the rest, by how long the count has stalled: not at all,
    Rgba stalledColor;      // one update,
    Rgba longStalledColor;  // or more
};

typedef char check_LoadProgress[sizeof(LoadProgress) == 0x24 ? 1 : -1];

#endif
