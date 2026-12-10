// SPDX-License-Identifier: CC0-1.0
// A target key bound to an object: the fourth parameter of CreateAnimationPlayer (placed_object.cpp): StartAnimationFromContext
// builds one at the start of its frame (StartBindingFrame), and one sits at Agent+0xBEC. Written for
// this project from what retail's code does (matching/build/swarm/st3/groups.tsv, g915).
#ifndef TARGET_BINDING_H
#define TARGET_BINDING_H

#include "common.h"

struct TargetBinding {
    s32 key;                // 0x00
    PlacedObject* object;   // 0x04: the object a track with that key acts on, an object (CreateAnimationPlayer's, the caller's self in StartAnimationFromContext)
};

#endif
