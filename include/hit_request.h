// SPDX-License-Identifier: CC0-1.0
// A hit one object hands another through its apply-hit method (ApplyHitToPlayer, ApplyHitToAgent,
// ...). Its sender fills it (InitHitRequest); an object above the hitting part may change it first
// through its prepare-hit method (PrepareContactHazardHit).
#ifndef HIT_REQUEST_H
#define HIT_REQUEST_H

#include "common.h"
#include "button_code.h"
#include "controllable.h"
#include "hit_kind.h"
#include "functions/explosive_hat.h"
#include "functions/pad_input.h"
#include "functions/world_builtins.h"

struct Player;

// What a hit does to its receiver in place of the receiver's own reaction.
typedef void (*HitReactionFn)(void* context, void* receiver);
typedef void (*PlayerHitReactionFn)(void* context, Player* player);

struct HitRequest {
    s32 kind;               // a HitKind (hit_kind.h)
    PlacedObject* source;   // the sender
    void* context;          // the reaction's first argument: the sender, unless the reaction needs another
    union {
        HitReactionFn onHit;
        PlayerHitReactionFn onPlayerHit; // the same, on the player
    };
};

// What a receiver tells its listeners when a hit counts (OBJECT_NOTIFY_HIT), on which the guards
// taunt.
struct HitNotice {
    Collider* receiver;
    PlacedObject* source;
};

// Whether hits do not count now: under the invincibility code, or while a scene holds the pad.
inline s32 AreHitsOff(Controllable* self)
{
    s32 off = g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE;
    if (!off) {
        off = IsPadSelectFlagHeld(self->world);
    }
    return off;
}

// Hits a controllable. Returns what its applyHit method does: 0 when it refuses the hit or, for Sly, when the hit
// costs nothing.
inline s32 HitControllable(Controllable* receiver, s32 kind, PlacedObject* source)
{
    HitRequest hit;
    InitHitRequest(&hit, kind, source);
    return receiver->descriptor()->applyHit(receiver, &hit);
}

// Sends a controllable a knockback hit if the part that touched it, or the parent it takes its mode from, is one that
// strikes. The part, or the nearest one above it that does, prepares the hit.
inline void TakeHitFromContact(Controllable* self, BodyContact* contact)
{
    Collider* part = contact->end[1 - GetContactEndOf(contact, self)].part;
    while (part && part->partMode == PART_MODE_NONE) {
        part = (Collider*)part->parent;
    }
    if (part && (part->partMode == PART_MODE_COPY || part->partMode == PART_MODE_MOVE)) {
        HitRequest hit;
        InitHitRequest(&hit, HIT_KIND_KNOCKBACK, part);
        for (; part; part = (Collider*)part->parent) {
            if (part->descriptor()->prepareHit(part, contact, &hit)) {
                break;
            }
        }
        self->descriptor()->applyHit(self, &hit);
    }
}

// Tells the receiver's listeners that it took a hit.
inline void SendHitNotice(Collider* receiver, PlacedObject* source)
{
    HitNotice notice;
    notice.receiver = receiver;
    notice.source = source;
    receiver->desc->sendNotification(receiver, OBJECT_NOTIFY_HIT, &notice);
}

#endif
