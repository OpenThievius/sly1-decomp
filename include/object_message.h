// SPDX-License-Identifier: CC0-1.0
// What an object is told about another object (ObjectNotice, the third parameter of the
// notification handler, BaseObjectDescriptor::handleNotification, for the kinds listed there), and
// the messages of its receive-message method (SlotMessage). Both are built on the senders' stacks.
// Written for this project from what retail's code does.
#ifndef OBJECT_MESSAGE_H
#define OBJECT_MESSAGE_H

#include "common.h"
#include "shapes.h"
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
        AnimationPlayer* player; // 0x00: an animation's notifications
        Collider* source;   // 0x00: the liquid volume or the masked collider
        PatrolStop* stop;   // 0x00: OBJECT_NOTIFY_STATE_CHANGED
    };
    union {
        Collider* object;   // 0x04: the collider in or out of the liquid, the object released
        PlacedObject* reached; // 0x04: OBJECT_NOTIFY_ANIMATION_OBJECT: the object the clip reached
                            //       (FindFirstObjectById; a patrol stop for an agent's patrol clip)
        f32 time;           // 0x04: OBJECT_NOTIFY_ANIMATION_MARKER
        s32 value;          // 0x04: OBJECT_NOTIFY_ANIMATION_MESSAGE: the event's secondArg
        s32 oldState;       // 0x04: OBJECT_NOTIFY_STATE_CHANGED
    };
    union {
        s32 code;           // 0x08: the marker's code (OBJECT_NOTIFY_ANIMATION_MARKER)
        f32 eventTime;      // 0x08: OBJECT_NOTIFY_ANIMATION_OBJECT
        s32 state;          // 0x08: OBJECT_NOTIFY_STATE_CHANGED
    };
};

// A message an object receives through its receive-message method
// (BaseObjectDescriptor::receiveMessage), built in a 0x50-byte local: its kind, and the sender (kind
// 1) or quadwords (kinds 4 and 6; object_gatherer.cpp, effect.cpp, pair_controller.cpp). A record
// member's spawn message (HandleSpawnMessage) is one, its flags (SpawnMessageFlag, effect_spawner.h)
// saying which fields it carries: the target (owner), the direction (va), a point (vb), a scale or
// percent, the collider (linkedObject), a frame and a count.
struct SlotMessage {
    union {
        s32 kind;           // 0x00
        s32 flags;          // 0x00: what RunAnimationEvent fills (1 owner, 4 vb, 8|0x10 scale, 0x20 linkedObject)
    };
    BaseObject* owner;      // 0x04
    u8 pad08[0x10 - 0x08];
    Vec4 va;                // 0x10: as floats (kind 6: HandleCrabHit, ApplyTreasureChestHit)
    Vec4 vb;                // 0x20
    f32 scale;              // 0x30: a scale (flags 8 and 0x10): RunAnimationEvent's event 48; a spawn message's
                            // scale (SPAWN_MESSAGE_SCALE, SPAWN_MESSAGE_EFFECT_SCALE); a zone's releaseScale (kind 9,
                            // HandleMaskedColliderActivation); an explosive's blastStrength (kind 9, DetonateExplosive)
    union {
        f32 radius;         // 0x34: the zone's radius (kind 9, HandleMaskedColliderActivation); an explosive's blastRadius
        f32 percent;        // 0x34: a spawn message's scale in percent, used when scale is 0 (SPAWN_MESSAGE_SCALE)
    };
    Collider* linkedObject; // 0x38: an object found by id (flag 0x20, RunAnimationEvent's event 48), which a
                            // spawn message makes its record's found[2] (SPAWN_MESSAGE_FOUND)
    SpawnFrame* frame;      // 0x3C: a frame a spawn message's points are placed in (SPAWN_MESSAGE_FRAME)
    s32 count;              // 0x40: a spawn message's number of effects (SPAWN_MESSAGE_COUNT)
    u8 pad44[0x50 - 0x44];
};

#endif
