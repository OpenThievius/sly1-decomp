// SPDX-License-Identifier: CC0-1.0
// A hit one object hands another through its apply-hit method (ApplyHitToPlayer, ApplyHitToAgent,
// ...). Its sender fills it (InitHitRequest); an object above the hitting part may change it first
// through its prepare-hit method (PrepareContactHazardHit).
#ifndef HIT_REQUEST_H
#define HIT_REQUEST_H

#include "common.h"

struct Collider;        // collider.h
struct PlacedObject;    // placed_object.h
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

// The hit a receiver hands on and then its notice, which share one buffer (ApplyHitToHoverBlaster,
// ApplyHitToTurretVan).
union HitRequestOrNotice {
    HitRequest request;
    HitNotice notice;
};

#endif
