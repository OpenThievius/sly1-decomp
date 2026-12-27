// SPDX-License-Identifier: CC0-1.0
// The transform and fades a placed object or a part of its model is drawn with (BuildPlacedObjectTransform):
// the distance fades, the part's angle fade and its ModelPartState::fade multiply the two alphas.
#ifndef FADED_TRANSFORM_H
#define FADED_TRANSFORM_H

#include "common.h"
#include "shapes.h"

struct __attribute__((aligned(16))) FadedTransform {
    Mat4A matrix;           // the rotation in rows 0 to 2 and the position in row 3
    f32 outerFade;          // the alpha of the model's strips, and of a beam
    f32 innerFade;          // the alpha of its outlines, on top of outerFade
};

#endif
