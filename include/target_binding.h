// SPDX-License-Identifier: CC0-1.0
// Says which object an animation's tracks for an id move, for an object that is not part of the one being
// animated (CreateAnimationPlayer).
#ifndef TARGET_BINDING_H
#define TARGET_BINDING_H

#include "common.h"

struct PlacedObject; // placed_object.h

struct TargetBinding {
    s32 key;                // the id the tracks name
    PlacedObject* object;
};

#endif
