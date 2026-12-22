// SPDX-License-Identifier: CC0-1.0
// One clip of a blend (BuildCombinedBlendAnimation) and its weight, in an object that keeps an array of
// them for its link table to fill.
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
