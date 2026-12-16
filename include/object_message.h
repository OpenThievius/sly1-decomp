// SPDX-License-Identifier: CC0-1.0
// What an object is told about another object (ObjectNotice, the third parameter of the
// notification handler, BaseObjectDescriptor::handleNotification, for the kinds listed there), and
// the messages of its receive-message method (SlotMessage). Both are built on the senders' stacks.
// Written for this project from what the game's code does.
#ifndef OBJECT_MESSAGE_H
#define OBJECT_MESSAGE_H

#include "common.h"
#include "placed_object.h"

struct SpawnFrame;      // effect_spawner.h
struct Collider;        // collider.h
struct AnimationPlayer; // attachment.h
struct PatrolStop;      // patrol_stop.h

// The three words of the notifications that name a sender and a second object or a value: the
// third parameter of the notification handler (HandlePlacedObjectNotification,
// HandleSwitchedColliderNotification, HandleAgentNotification and their overrides) for these
// kinds, with what each word holds:
//   OBJECT_NOTIFY_CONTACT_BEGAN, _ENDED: the liquid volume (source) and the collider that got in
//     or out of it (object) (UpdateLiquidVolume, HandleLiquidVolumeNotification);
//   OBJECT_NOTIFY_MASKED_RELEASED: the masked collider (source) and the object it released
//     (object) (HandleMaskedColliderActivation);
//   OBJECT_NOTIFY_ANIMATION_MESSAGE: the animation player (player) and the event's value (value)
//     (RunAnimationEvent, ANIM_EVENT_NOTIFY_OBJECT);
//   OBJECT_NOTIFY_ANIMATION_MARKER: the animation player (player), the marker's time in its clip
//     (time) and its code (code) (RunAnimationEvent, ANIM_EVENT_MARKER);
//   OBJECT_NOTIFY_ANIMATION_OBJECT: the animation player (player), the object the clip reached
//     (reached) and the event's time (eventTime) (RunAnimationEvent, ANIM_EVENT_OBJECT_CALLBACK);
//   OBJECT_NOTIFY_STATE_CHANGED: the patrol stop (stop), its old state (oldState) and its new
//     one (state) (SetPatrolStopState).
// The other kinds hand the object itself (a player, a walker, an effect), a zone record, or a record
// of their own (MoveNotice, HitNotice).
struct ObjectNotice {
    union {
        AnimationPlayer* player; // an animation's notifications
        Collider* source;   // the liquid volume or the masked collider
        PatrolStop* stop;   // OBJECT_NOTIFY_STATE_CHANGED
    };
    union {
        Collider* object;   // the collider in or out of the liquid, the object released
        PlacedObject* reached; // OBJECT_NOTIFY_ANIMATION_OBJECT: the object the clip reached
                            //       (FindFirstObjectById; a patrol stop for an agent's patrol clip)
        f32 time;           // OBJECT_NOTIFY_ANIMATION_MARKER
        s32 value;          // OBJECT_NOTIFY_ANIMATION_MESSAGE: the event's secondArg
        s32 oldState;       // OBJECT_NOTIFY_STATE_CHANGED
    };
    union {
        s32 code;           // the marker's code (OBJECT_NOTIFY_ANIMATION_MARKER)
        f32 eventTime;      // OBJECT_NOTIFY_ANIMATION_OBJECT
        s32 state;          // OBJECT_NOTIFY_STATE_CHANGED
    };
};

// A message an object receives through its receive-message method
// (BaseObjectDescriptor::receiveMessage), built in a 0x50-byte local: its kind, and the sender (kind
// 1) or quadwords (kinds 4 and 6; rat.cpp, effect.cpp, chest_hunt.cpp). A record
// member's spawn message (HandleSpawnMessage) is one, its flags (SpawnMessageFlag, effect_spawner.h)
// saying which fields it carries: the target (owner), the direction (va), a point (vb), a scale or
// percent, the collider (linkedObject), a frame and a count.
struct SlotMessage {
    union {
        s32 kind;
        s32 flags;          // SpawnMessageFlag bits (effect_spawner.h), as RunAnimationEvent fills them
    };
    BaseObject* owner;
    Vec4 va;                // as floats (SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT: HandleCrabHit, ApplyTreasureChestHit)
    Vec4 vb;
    f32 scale;              // a scale (flags 8 and 0x10): RunAnimationEvent's event 48; a spawn message's
                            // scale (SPAWN_MESSAGE_SCALE, SPAWN_MESSAGE_EFFECT_SCALE); a zone's releaseScale (kind 9,
                            // HandleMaskedColliderActivation); an explosive's blastStrength (kind 9, DetonateExplosive)
    union {
        f32 radius;         // the zone's radius (kind 9, HandleMaskedColliderActivation); an explosive's blastRadius
        f32 percent;        // a spawn message's scale in percent, used when scale is 0 (SPAWN_MESSAGE_SCALE)
    };
    Collider* linkedObject; // an object found by id (flag 0x20, RunAnimationEvent's event 48), which a
                            // spawn message makes its record's found[2] (SPAWN_MESSAGE_FOUND)
    SpawnFrame* frame;      // a frame a spawn message's points are placed in (SPAWN_MESSAGE_FRAME)
    s32 count;              // a spawn message's number of effects (SPAWN_MESSAGE_COUNT)
    u8 reserved[0xC];
};

#endif
