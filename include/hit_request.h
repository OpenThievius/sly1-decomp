// SPDX-License-Identifier: CC0-1.0
// A hit one object hands another through its apply-hit method (ApplyHitToPlayer, ApplyHitToAgent,
// ...): its kind, its sender and a callback the receiver may call. InitHitRequest
// (explosive_hat.cpp) fills it; its senders build it on their stacks, the player keeps the last one
// (Player::lastHit), and an object asked through its prepare-hit method to take a hit over fills in
// its own callback (PrepareTrackedNodeHit). Written for this project from what the game's code does.
#ifndef HIT_REQUEST_H
#define HIT_REQUEST_H

#include "common.h"

struct Collider;        // collider.h
struct PlacedObject;    // placed_object.h

struct Player;

struct HitRequest {
    s32 kind;               // the HitKind (hit_kind.h)
    PlacedObject* source;   // the sender
    void* context;          // the callback's first argument, of the kind the callback takes: the sender, which
                            //       InitHitRequest stores (LaunchObjectWithAgentVelocity, ApplyExplosiveKnockback,
                            //       ThrowPlayerFromTurretVan, ThrowPlayerFromHoverBlaster,
                            //       ContinueMzRubyDodgeColliderRequest, LaunchObjectFromDart, and
                            //       PushRequesterAwayFromSender with SendHackingAvatarRequest's requester), or the
                            //       HazardReturnPoints that took the hit over (PrepareTrackedNodeHit, for
                            //       ReturnPlayerToTrackedNode). The receivers call the callback with it untouched
    union {
        void (*callback)(void);                             // stored through a cast
        void (*onHit)(void* context, void* receiver);       // called by a receiver other than the player
        void (*onPlayerHit)(void* context, Player* player); // called by the player (ApplyHitToPlayer, RecoverPlayerFromHit)
        s32 word;                                           // cleared as a word (InitHitRequest)
    };
};

// What a receiver tells its listeners (notification 0x17) when a hit counts: itself and the hit's
// source. Guards answer with their taunt (HandleAgentNotification).
struct HitNotice {
    Collider* receiver;
    PlacedObject* source;
};

// One stack slot a receiver uses for both: the hit it hands on, then its notice
// (ApplyHitToHoverBlaster, ApplyHitToTurretVan).
union HitRequestOrNotice {
    HitRequest request;
    HitNotice notice;
};

#endif
