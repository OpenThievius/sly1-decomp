// SPDX-License-Identifier: CC0-1.0
// A target key bound to an object: the fourth parameter of CreateAnimationPlayer
// (placed_object.cpp): StartAnimationFromContext builds one at the start of its frame
// (StartBindingFrame), and one sits at Agent::bindingKey.
#ifndef TARGET_BINDING_H
#define TARGET_BINDING_H

#include "common.h"

struct TargetBinding {
    s32 key;
    PlacedObject* object;   // the object a track with that key acts on, an object (CreateAnimationPlayer's, the caller's self in StartAnimationFromContext)
};

#endif
