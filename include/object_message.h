// SPDX-License-Identifier: CC0-1.0
// What objects are told: the notices of their notification handlers (BaseObjectDescriptor::handleNotification)
// and the messages of their receive-message methods.
#ifndef OBJECT_MESSAGE_H
#define OBJECT_MESSAGE_H

#include "common.h"
#include "placed_object.h"

struct SpawnFrame;      // effect_spawner.h
struct Collider;        // collider.h
struct AnimationPlayer; // pose_source.h
struct PatrolStop;      // patrol_stop.h

// The notice about two objects, or an object and a value, by its kind:
//   OBJECT_NOTIFY_CONTACT_BEGAN, _ENDED: the liquid volume and the collider that got in or out of it;
//   OBJECT_NOTIFY_RELEASED: the breakable and the object it let go;
//   OBJECT_NOTIFY_ANIMATION_MESSAGE: the animation player and the event's value;
//   OBJECT_NOTIFY_ANIMATION_MARKER: the animation player, the marker's time in its clip and its code;
//   OBJECT_NOTIFY_ANIMATION_OBJECT: the animation player, the object the clip reached and the event's time;
//   OBJECT_NOTIFY_STATE_CHANGED: the patrol stop, its old state and its new one.
// The other kinds come with the object itself, a trigger or a record of their own (MoveNotice, HitNotice).
struct ObjectNotice {
    union {
        AnimationPlayer* player;
        Collider* source;       // the liquid volume or the breakable
        PatrolStop* stop;
    };
    union {
        Collider* object;
        PlacedObject* reached;  // a patrol stop, for an agent's patrol clip
        f32 time;
        s32 value;
        s32 oldState;
    };
    union {
        s32 code;
        f32 eventTime;
        s32 state;
    };
};

// A message for an object: a hit or a blast, or what to spawn (SpawnEffectBurst), whose flags say which of
// the fields it has.
struct SlotMessage {
    union {
        s32 kind;
        s32 flags;          // SpawnMessageFlag bits
    };
    PlacedObject* owner;    // the sender, or a spawn's target
    Vec4 direction;                // the direction
    Vec4 point;                // the point
    f32 scale;              // a spawn's size, or how hard a blast or a zone throws things out
    union {
        f32 radius;         // of the blast or the zone
        f32 percent;        // a spawn's size in percent, when scale is 0
    };
    Collider* linkedObject; // another object the spawn is told about
    SpawnFrame* frame;      // what the vectors are in, instead of the world
    s32 count;              // how many to spawn
};

#endif
