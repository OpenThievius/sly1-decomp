// SPDX-License-Identifier: CC0-1.0
// EffectSystem, a collider that keeps, moves, updates and draws a list of effects (effect.h). The world
// hands out its pooled ones (AcquireEffectSystem): one shared by whoever needs no system of its own, and
// exclusive ones, whose effects collide with the world.
#ifndef EFFECT_SYSTEM_H
#define EFFECT_SYSTEM_H

#include "collider.h"
struct EffectSystem : Collider {
    s32 exclusive;          // clear for the world's shared one
    f32 boundsMargin;       // added to its bounds
    ObjectList effects;
    EffectSystem* nextFree; // in World::freeEffectSystems
    u8 reserved[8];
};

typedef char check_EffectSystem[sizeof(EffectSystem) == 0x570 ? 1 : -1];

#endif
