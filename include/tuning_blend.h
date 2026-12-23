// SPDX-License-Identifier: CC0-1.0
// The tuning of a hunt for the level's assist level.
#ifndef TUNING_BLEND_H
#define TUNING_BLEND_H

#include "common.h"

// Blends an unassisted tuning (tunings[0]) and a fully assisted one (tunings[1]), both of them all floats.
template <class Tuning> inline void BlendTunings(Tuning* out, Tuning* tunings, f32 assistWeight)
{
    f32 baseWeight = 1.0f - assistWeight;
    f32* base = (f32*)&tunings[0];
    f32* assisted = (f32*)&tunings[1];
    f32* blended = (f32*)out;
    for (u32 i = 0; i < sizeof(Tuning) / sizeof(f32); i++) {
        *blended++ = baseWeight * *base++ + assistWeight * *assisted++;
    }
}

#endif
