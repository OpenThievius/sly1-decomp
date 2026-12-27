// SPDX-License-Identifier: CC0-1.0
// Difficulty tuning that changes as a job goes on (the chest hunt's, the chicken hunt's): a value,
// or a range a random value is drawn from, that moves from what it is at the start of the job to
// what it is at the end. The curve, a quadratic of the progress (0 to 1) clamped to 0..1, says how
// far along the way it is.
#ifndef PROGRESS_BLEND_H
#define PROGRESS_BLEND_H

#include "common.h"
#include "shapes.h"
#include "value_range.h"

struct ProgressBlend {
    f32 from;
    f32 to;
    PaddedQuadratic curve;
};

struct ProgressRangeBlend {
    ValueRange from;
    ValueRange to;
    PaddedQuadratic curve;
};

typedef char check_ProgressBlend[sizeof(ProgressBlend) == 0x20 ? 1 : -1];
typedef char check_ProgressRangeBlend[sizeof(ProgressRangeBlend) == 0x20 ? 1 : -1];

#endif
