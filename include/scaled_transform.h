// SPDX-License-Identifier: CC0-1.0
// The 0x50-byte transform BuildPlacedObjectTransform makes (UnregisterTargetPoint's callers scale it before
// ApplyPlacedObjectTransform and DrawCollider draw with it): a 4x4 matrix, then the two
// fades a part is drawn with at 0x40 and 0x44, alpha factors that the distance fades
// (ComputeCameraDistanceFade), the facing fade and the area state's dimming multiply (the outer
// one is also the fade a beam is drawn with). Written for this project from what the game's code
// does.
#ifndef SCALED_TRANSFORM_H
#define SCALED_TRANSFORM_H

#include "common.h"
#include "shapes.h"

struct __attribute__((aligned(16))) ScaledTransform {
    Mat4A matrix;           // 0x00: the 4x4 transform, rotation rows 0 to 2 and the position in row 3
    f32 outerFade;          // 0x40: the alpha of the part's strips (DrawModelPart's header alphaScale); a part
                            // with less than 1 is drawn in a blended kind
    f32 innerFade;          // 0x44: the alpha of its outlines, times outerFade once queued
    u8 reserved[8];         // 0x48
};

#endif
