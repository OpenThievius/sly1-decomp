// SPDX-License-Identifier: CC0-1.0
// One item of a blend BuildCombinedBlendAnimation combines, in a 12-byte slot (its stride): the
// item's weight (SetBlendItemWeights) and its clip, which the object's link table fills
// (g_clockwerkBossLinks, g_playerObjectLinks). Written for this project from what the game's code
// does.
#ifndef BLEND_ITEM_SLOT_H
#define BLEND_ITEM_SLOT_H

#include "common.h"

struct Animation;

struct BlendItemSlot {
    f32 weight;             // 0x00
    Animation* clip;        // 0x04
    u8 reserved[4];
};

#endif
