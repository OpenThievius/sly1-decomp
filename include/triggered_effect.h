// SPDX-License-Identifier: CC0-1.0
// The triggered effects, which spawn effects, particles and a sound at a place when a message tells them to
// (triggered_effect.cpp).
#ifndef TRIGGERED_EFFECT_H
#define TRIGGERED_EFFECT_H

#include "effect_spawner.h"
#include "object_message.h"
#include "transform_object.h"
#include "value_range.h"

struct EffectSystem;   // effect_system.h
struct ParticleSystem; // particle_system.h
struct SoundParams;    // sound_params.h
struct TriggeredEffectGroup;

// What is spawned when something happens: other objects trigger it with a spawn message (receiveMessage,
// SpawnMessageFlag). This class spawns nothing itself.
struct TriggeredEffect : TransformObject {
    TriggeredEffectGroup* group;    // the group it is in, whose frame its place is in, or null
    u8 reserved[12];
};

#define TRIGGERED_EFFECT_GROUP_CAPACITY 8

// Several triggered effects as one: a message goes to each.
struct TriggeredEffectGroup : TriggeredEffect {
    s32 count;
    TriggeredEffect* members[TRIGGERED_EFFECT_GROUP_CAPACITY];
    u8 reserved[12];
};

// Spawn settings at a place in the world: where the curved particles of another spawner end
// (SpawnParticleParams::endSource), and the base of a burst.
struct EffectSource : TriggeredEffect {
    SpawnSettings* settings;
    s32 targetId;           // the object the points are placed in, -1 for its parent; a burst at its own place ignores it
    s32 pathCurveId;        // a path curve object whose curve the shape takes, its parent becoming the shape's target
    u8 reserved[4];
};

// A triggered effect that spawns a burst of effects or particles and plays a sound (SpawnEffectBurst).
struct EffectBurst : EffectSource {
    SoundParams* soundParams; // made on first use, null for no sound
    ValueRange countRange;  // how many are spawned, unless the message says
    s32 shownObjectId;      // SpawnEffectParams::shownObject
    s32 hitMarkId;          // SpawnEffectParams::hitMarkObject
    s32 colliderId;         // SpawnEffectParams::collider
    f32 delay;              // from the message to the burst, in seconds
    s32 keepsSystems;       // set, its bursts share the two systems below until they end
    EffectSystem* effectSystem;
    ParticleSystem* particleSystem;
    u8 reserved[8];
};

// Triggers an effect at a point.
inline void TriggerEffectAtPoint(TriggeredEffect* effect, const Vec4* point)
{
    ObjectMessage message;
    message.flags = SPAWN_MESSAGE_POINT;
    message.point = *point;
    effect->desc->receiveMessage(effect, &message);
}

// Triggers an effect at a point and in a direction.
inline void TriggerEffectAtPointAlong(TriggeredEffect* effect, const Vec4* point, const Vec4* direction)
{
    ObjectMessage message;
    message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
    message.point = *point;
    message.direction = *direction;
    effect->desc->receiveMessage(effect, &message);
}

typedef char check_TriggeredEffect[sizeof(TriggeredEffect) == 0x90 ? 1 : -1];
typedef char check_TriggeredEffectGroup[sizeof(TriggeredEffectGroup) == 0xC0 ? 1 : -1];
typedef char check_EffectSource[sizeof(EffectSource) == 0xA0 ? 1 : -1];
typedef char check_EffectBurst[sizeof(EffectBurst) == 0xD0 ? 1 : -1];

#endif
