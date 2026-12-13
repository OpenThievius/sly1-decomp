// SPDX-License-Identifier: CC0-1.0
// Class 0x1E (descriptor g_effectOwnerClass, 0x570 bytes), a part with collision that keeps a list
// of records of its own (+0x558: CreateEffect allocates one for an owner and links it in,
// RemoveEffect takes it out; its update method, UpdateEffectOwner, updates each and finds what
// touches the bodies it is in contact with, CollideEffects). The objects are pooled: the world
// keeps the unused ones in a list at +0x1B38 (linked at +0x564) and the last one it handed out at
// +0x1B3C (AcquireEffectOwner). Written for this project from what retail's code does
// (matching/config/us/classes.tsv; src/game/class_descriptors.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset. The class adds no slot to 0x03's descriptor.
#ifndef EFFECT_OWNER_H
#define EFFECT_OWNER_H

#include "collider.h"

struct Effect;   // the records of effects (include/effect.h)

struct EffectOwner : Collider {
    s32 exclusive;          // 0x550: 0 or 1, as the world hands the object out (AcquireEffectOwner sets it);
                            // CollideEffects only runs for 1
    f32 boundsMargin;       // 0x554: the margin added to its bounds
    ObjectList effects;     // 0x558: the Effect records of its owners (link offset 0x10, SetListLinkOffset)
    EffectOwner* nextFree;  // 0x564: the next object in the world's unused list (+0x1B38)
    u8 pad568[0x570 - 0x568];
};

typedef char check_EffectOwner[sizeof(EffectOwner) == 0x570 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitEffectOwner(EffectOwner* self);                      // class 0x1E's init method
void ReleaseEffectOwner(EffectOwner* self);                   // class 0x1E's unregister method
void UpdateEffectOwner(EffectOwner* self, f32 t);             // class 0x1E's update method
void DrawEffects(EffectOwner* self, void* camera, void* matrix); // class 0x1E's draw method

#endif
