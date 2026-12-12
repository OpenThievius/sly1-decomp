// SPDX-License-Identifier: CC0-1.0
// The payload of a message sent to an object: the third parameter of class 0x02's slot 13 (HandlePlacedObjectNotification, placed_object.h)
// and its overrides (HandleExplosiveNotification, HandleTimedStateNotification, HandleObjectSetNotification, HandleDecoyNotification, HandleExplosiveHatNotification).
// Its senders build it on their stacks, so it is named by the function that takes it. Its
// shape depends on the message: a kind and an object, or a key at 0x08. Written for this
// project from what retail's code does.
#ifndef OBJECT_MESSAGE_H
#define OBJECT_MESSAGE_H

#include "common.h"
#include "shapes.h"
#include "placed_object.h"

struct ObjectMessage {
    union {
        s32 kind;           // 0x00: source as a word; HandleDecoyNotification casts it back to the collider it touched
        Collider* source;   // 0x00: the object the message comes from: the liquid volume (OBJECT_NOTIFY_CONTACT_BEGAN, _ENDED; liquid_volume.cpp's LiquidFloaterNotice), the masked collider (OBJECT_NOTIFY_MASKED_RELEASED, HandleMaskedColliderActivation)
    };
    Collider* target;       // 0x04: an object (Explosive in HandleExplosiveNotification, TimedStateObject in HandleTimedStateNotification, ExplosiveHat in HandleExplosiveHatNotification)
    s32 key;                // 0x08: HandleObjectSetNotification
};

// A message an object receives through its slot 27 (BaseObjectDescriptor::receiveMessage), built in a 0x50-byte local:
// its kind, and the sender (kind 1) or quadwords (kinds 4 and 6; object_gatherer.cpp, effect.cpp,
// pair_controller.cpp).
struct SlotMessage {
    union {
        s32 kind;           // 0x00
        s32 flags;          // 0x00: what RunAnimationEvent fills (1 owner, 4 vb, 8|0x10 scale, 0x20 linkedObject)
    };
    BaseObject* owner;      // 0x04
    u8 pad08[0x10 - 0x08];
    Vec4 va;                // 0x10: as floats (kind 6: HandleCrabHit, ApplyTreasureChestHit)
    Vec4 vb;                // 0x20
    f32 scale;              // 0x30: a scale (flags 8 and 0x10): RunAnimationEvent's event 48; an effect spawner
                            // takes it as its effects' scale (SpawnMessage::scale); a zone's releaseScale (kind 9,
                            // HandleMaskedColliderActivation); an explosive's blastStrength (kind 9, DetonateExplosive)
    f32 radius;             // 0x34: the zone's radius (kind 9, HandleMaskedColliderActivation); an explosive's blastRadius
    Collider* linkedObject; // 0x38: an object found by id (flag 0x20, RunAnimationEvent's event 48), which an
                            // effect spawner keeps as its record's found2 (SpawnMessage)
    u8 pad3C[0x50 - 0x3C];
};

#endif
