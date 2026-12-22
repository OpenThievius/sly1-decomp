// SPDX-License-Identifier: CC0-1.0
// The collectibles: things Sly picks up by reaching them. Collectible (0x5A0 bytes) is knocked
// loose, flies off and is collected when the player's reach touches it. PersistentCollectible
// (0x5B0) stays collected in the flag table. The levels place only the third class, the clue bottle
// (0x5C0), which the saved game remembers.
#ifndef COLLECTIBLE_H
#define COLLECTIBLE_H

#include "collider.h"

struct Animation;       // animation.h
struct TriggeredEffect;    // transform_object.h
struct TransformObject; // transform_object.h
struct Collectible;

// What the activation-state method (CollectibleDescriptor::getActivationState) gives.
enum CollectibleActivationState {
    COLLECTIBLE_DETACHED = 0,   // out of the world: collected, or never there
    COLLECTIBLE_ACTIVE = 1,
    COLLECTIBLE_INACTIVE = 2,
};

typedef s32 (*CollectibleStateFn)(Collectible* self);
typedef void (*CollectibleFn)(Collectible* self);

struct CollectibleDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CollectibleStateFn getActivationState; // a CollectibleActivationState
    CollectibleFn collect;
    CollectibleFn playCollectEffect;
    void* reservedSlot;             // unused
};

#define COLLECTIBLE_ANIMATION_ID_CAPACITY 4
#define COLLECTIBLE_ANIMATION_CAPACITY 4

struct Collectible : Collider {
    f32 reachBonus;         // added to the player's pickup reach; 100 by default
    s32 activated;          // clear, it cannot be collected; set at set-up
    s32 hasScreenFade;      // unused: one of its collect animations fades the screen
    s32 animationIdCount;
    s32 animationIds[COLLECTIBLE_ANIMATION_ID_CAPACITY]; // collect animations outside it, by object id
    s32 animationCount;
    Animation* animations[COLLECTIBLE_ANIMATION_CAPACITY]; // its collect animations: its children of an
                                                           // animation class and those of animationIds
    TriggeredEffect* collectEffect; // the effect spawner, or group of them, played when it is collected
    s32 animationEnded[COLLECTIBLE_ANIMATION_CAPACITY]; // unused: which collect animations have ended
    s32 playerAnimationEnded; // unused: the player's state animation has ended
    s32 reachTouched;       // the player's reach object touched it since the last update

    const CollectibleDescriptor* descriptor() const { return (const CollectibleDescriptor*)desc; }
};

typedef char check_Collectible[sizeof(Collectible) == 0x5A0 ? 1 : -1];
typedef char check_CollectibleDescriptor[sizeof(CollectibleDescriptor) == 0x140 ? 1 : -1];

struct PersistentCollectible : Collectible {
    s32 flagIndex;          // its flag-table bit: collected
};

typedef char check_PersistentCollectible[sizeof(PersistentCollectible) == 0x5B0 ? 1 : -1];

struct ClueBottle : Collectible {
    s32 bottleNumber;       // its bit in LevelProgress::clueBottleBits
    f32 cycleTime;          // the time into the bob's cycle
    f32 halfCycle;          // the time the bob takes one way through its keyframes
    s32 keyframeCount;
    TransformObject** keyframes; // the poses it bobs through, from the first to the last and back
    f32 spinSpeed;
    f32 spinAngle;          // about the vertical
    PlacedObject* flyingModel; // what flies to the bottle counter when it is collected
};

typedef char check_ClueBottle[sizeof(ClueBottle) == 0x5C0 ? 1 : -1];

#endif
