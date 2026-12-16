// SPDX-License-Identifier: CC0-1.0
// EffectOwner (descriptor g_effectOwnerClass, 0x570 bytes), a part with collision that keeps a list
// of records of its own (effects: CreateEffect allocates one for an owner and links it in,
// RemoveEffect takes it out; its update method, UpdateEffectOwner, updates each and finds what
// touches the bodies it is in contact with, CollideEffects). The objects are pooled: the world
// keeps the unused ones in a list (World::freeEffectOwners, linked through nextFree) and the
// shared one it hands to every non-exclusive request in World::sharedEffectOwner
// (AcquireEffectOwner).
//
// Its fields follow Collider's and end at the size the descriptor gives; the pads keep every
// field at its offset. The class adds no slot to Collider's descriptor.
#ifndef EFFECT_OWNER_H
#define EFFECT_OWNER_H

#include "collider.h"
struct Camera;          // camera.h

struct Effect;   // the records of effects (include/effect.h)

struct EffectOwner : Collider {
    s32 exclusive;          // 0 or 1, as the world hands the object out (AcquireEffectOwner sets it);
                            // CollideEffects only runs for 1
    f32 boundsMargin;       // the margin added to its bounds
    ObjectList effects;     // the Effect records of its owners (linked through Effect::next, SetListLinkOffset)
    EffectOwner* nextFree;  // the next object in the world's unused list (World::freeEffectOwners)
    u8 reserved[8];
};

typedef char check_EffectOwner[sizeof(EffectOwner) == 0x570 ? 1 : -1];

#endif
