// SPDX-License-Identifier: CC0-1.0
// Collectible (descriptor g_collectibleClass, 0x5A0 bytes), a collectible: a collider that the
// active collider picks up by reaching it. When it comes within the active collider's pickup reach
// (the reach radius plus its reachBonus, 100 by default), or the reach object touched it last
// frame, it is knocked loose and flies off (g_collectiblePushSpeed) and its collect slot runs: it
// leaves its parent, starts its member animations, notifies its member group and raises
// SCRIPT_EVENT_ACTIVATED (UpdateCollectible, CollectCollectible). Its subclasses are 0x2D (0x5B0),
// the persistent collectible, collected only once (a bit of the flag table g_flagTable), and 0x2E
// (0x5C0), the clue bottle.
//
// Each class derives from its parent's, with every field at its offset and the pads
// that keep it there, up to the size the descriptor gives.
#ifndef COLLECTIBLE_H
#define COLLECTIBLE_H

#include "collider.h"

struct TriggeredEffect;    // transform_object.h
struct Collectible;

// What the activation-state method (CollectibleDescriptor::getActivationState) gives.
enum CollectibleActivationState {
    COLLECTIBLE_DETACHED = 0,
    COLLECTIBLE_ACTIVE = 1,
    COLLECTIBLE_INACTIVE = 2,
};

typedef s32 (*CollectibleStateFn)(Collectible* self);
typedef void (*CollectibleFn)(Collectible* self);

// The descriptor of Collectible and its subclasses: the collider's slots, then four of its own.
struct CollectibleDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CollectibleStateFn getActivationState; // a CollectibleActivationState (GetCollectibleActivationState, GetPersistentCollectibleActivationState)
    CollectibleFn collect;          // play the member animations and notify the member group (CollectCollectible, CollectPersistentCollectible, CollectClueBottle)
    CollectibleFn notifyTarget;     // send the member group its message (NotifyCollectibleTarget)
    void* reservedSlot;             // 0 in all three classes; nothing calls it
};

#define COLLECTIBLE_KEY_CAPACITY 4          // Collectible::keys
#define COLLECTIBLE_MEMBER_CAPACITY 4       // Collectible::found and memberAnimationEnded

struct Collectible : Collider {
    f32 reachBonus;         // added to the active collider's pickup reach radius (UpdateCollectible); 100 by default
    s32 activated;          // the init method (InitCollectible) sets 1: the collectible starts active; GetCollectibleActivationState (getActivationState) tests it
    s32 hasScreenFadeMember; // StartCollectible (the start method) sets 1 when a member's animation has a screen fade
    s32 keyCount;           // how many ids follow; AddCollectibleKey appends at keys[keyCount++]
    s32 keys[COLLECTIBLE_KEY_CAPACITY]; // the ids of further member animations, which PostLoadCollectible (the post-load method) looks up in the world
    s32 foundCount;         // how many member animations were found
    BaseObject* found[COLLECTIBLE_MEMBER_CAPACITY]; // its member animations: its children of an animation class (LoadCollectible) and the objects
                            //        keys names; started and detached at load and start, played when it is collected
                            //        (CollectCollectible); HandleCollectibleNotification compares each with the anim of an
                            //        animation player that ended
    TriggeredEffect* memberGroup; // the member (TriggeredEffect) or member group (0x78) among its
                            //        children that LoadCollectible finds (FindOrGroupTriggeredEffects);
                            //        NotifyCollectibleTarget sends it a message
    s32 memberAnimationEnded[COLLECTIBLE_MEMBER_CAPACITY]; // HandleCollectibleNotification (the notification handler) marks the members whose animation ended; never read
    s32 playerAnimationEnded; // set when the player's state animation player ended (HandleCollectibleNotification); never read
    s32 contactLatched;     // LatchCollectibleContact (the contact-value method)

    const CollectibleDescriptor* descriptor() const { return (const CollectibleDescriptor*)desc; }
};

typedef char check_Collectible[sizeof(Collectible) == 0x5A0 ? 1 : -1];
typedef char check_CollectibleDescriptor[sizeof(CollectibleDescriptor) == 0x140 ? 1 : -1];

struct PersistentCollectible : Collectible {
    s32 flagIndex;          // its bit in the flag table g_flagTable (InitPersistentCollectible, TakeFlagTableIndex): set when it is collected, after which it reads as detached
};

typedef char check_PersistentCollectible[sizeof(PersistentCollectible) == 0x5B0 ? 1 : -1];

struct ClueBottle : Collectible {
    s32 bottleNumber;       // its bit in the level's clueBottleBits (InitClueBottle numbers the bottles)
    f32 cycleTime;          // StartClueBottle (the start method)
    f32 halfCycle;          // half the length of the cycle
    s32 keyframeCount;      // LoadClueBottle counts the keyframe objects it finds ...
    BaseObject** keyframes; // ... in this 0x80-byte array (FindFirstObjectById); the bob reads
                            //        each as a TransformObject (pos, rot)
    f32 spinSpeed;          // StartClueBottle
    f32 spinAngle;          // the angle round the z axis
    PlacedObject* anchorObject; // the object CollectClueBottle (the collect method) was made for
};

typedef char check_ClueBottle[sizeof(ClueBottle) == 0x5C0 ? 1 : -1];

#endif
