// SPDX-License-Identifier: CC0-1.0
// An item of a blend animation with nothing but its clip and weight: a BlendEntry (anim_curve.h) with
// padding (BuildCombinedBlendAnimation, SetBlendItemWeights).
#ifndef BLEND_ITEM_SLOT_H
#define BLEND_ITEM_SLOT_H

#include "common.h"

struct Animation;

struct BlendItemSlot {
    f32 weight;
    Animation* clip;
    u8 reserved[4];
};

#endif
