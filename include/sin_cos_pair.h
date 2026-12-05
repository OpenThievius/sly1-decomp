// SPDX-License-Identifier: CC0-1.0
// A unit direction in the XY plane: the cosine and sine of an angle and a zero Z, read as the
// first three floats of a Vec4 (SetSinCosPair, chicken_hunt.cpp's probes).
#ifndef SIN_COS_PAIR_H
#define SIN_COS_PAIR_H

#include "common.h"

struct SinCosPair {
    f32 x;      // cosine of the angle
    f32 y;      // sine of the angle
    s32 z;      // cleared
};

#endif
