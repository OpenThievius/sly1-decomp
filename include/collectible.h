// SPDX-License-Identifier: CC0-1.0
// Class 0x2C (descriptor g_collectibleClass, 0x5A0 bytes), a collectible: a collider that the
// active collider picks up by reaching it. When it comes within the active collider's pickup reach
// (the reach radius plus its reachBonus, 100 by default), or the reach object touched it last frame,
// it is knocked loose and flies off (g_collectiblePushSpeed) and its collect slot runs: it leaves
// its parent, starts its member animations, notifies its member group and raises
// SCRIPT_EVENT_ACTIVATED (UpdateCollectible, CollectCollectible). Its subclasses are 0x2D (0x5B0),
// the persistent collectible, collected only once (a bit of the flag table g_flagTable), and 0x2E
// (0x5C0), the clue bottle. Written for this project from what the game's code does
// (src/game/collectible.cpp).
//
// Each class derives from its parent's, with every field at its offset and the pads
// that keep it there, up to the size the descriptor gives.
#ifndef COLLECTIBLE_H
#define COLLECTIBLE_H

#include "collider.h"

struct MemberObject;    // transform_object.h

struct Collectible : Collider {
    f32 reachBonus;         // 0x550: added to the active collider's pickup reach radius (UpdateCollectible); 100 by default
    s32 activated;          // 0x554: the init method (InitCollectible) sets 1: the collectible starts active; GetCollectibleActivationState (slot 72) tests it
    s32 hasScreenFadeMember; // 0x558: StartCollectible (the start method) sets 1 when a member's animation has a screen fade
    s32 keyCount;           // 0x55C: how many ids follow; AddCollectibleKey appends at keys[keyCount++]
    s32 keys[4];            // 0x560: the ids of further member animations, which PostLoadCollectible (the post-load method) looks up in the world
    s32 foundCount;         // 0x570: how many member animations were found
    BaseObject* found[4];   // 0x574: its member animations: its children of an animation class (LoadCollectible) and the objects
                            //        keys names; started and detached at load and start, played when it is collected
                            //        (CollectCollectible); HandleCollectibleNotification compares each with the anim of an
                            //        animation player that ended
    MemberObject* memberGroup; // 0x584: the member (class 0x77) or member group (0x78) among its
                            //        children that LoadCollectible finds (FindOrBuildMemberGroup);
                            //        NotifyCollectibleTarget sends it a message
    s32 memberAnimationEnded[4]; // 0x588: HandleCollectibleNotification (the notification handler) marks the members whose animation ended; never read
    s32 playerAnimationEnded; // 0x598: set when the player's state animation player ended (HandleCollectibleNotification); never read
    s32 contactLatched;     // 0x59C: LatchCollectibleContact (the contact-value method)
};

typedef char check_Collectible[sizeof(Collectible) == 0x5A0 ? 1 : -1];

struct PersistentCollectible : Collectible {
    s32 flagIndex;          // 0x5A0: its bit in the flag table g_flagTable (InitPersistentCollectible, TakeFlagTableIndex): set when it is collected, after which it reads as detached
    u8 pad5A4[0x5B0 - 0x5A4];
};

typedef char check_PersistentCollectible[sizeof(PersistentCollectible) == 0x5B0 ? 1 : -1];

struct ClueBottle : Collectible {
    s32 bottleNumber;       // 0x5A0: its bit in the level's clueBottleBits (InitClueBottle numbers the bottles)
    f32 cycleTime;          // 0x5A4: StartClueBottle (the start method)
    f32 halfCycle;          // 0x5A8: half the length of the cycle
    s32 keyframeCount;      // 0x5AC: LoadClueBottle counts the keyframe objects it finds ...
    BaseObject** keyframes; // 0x5B0: ... in this 0x80-byte array (FindFirstObjectById); the bob reads
                            //        each as a TransformObject (pos at 0x40, rot at 0x50)
    f32 spinSpeed;          // 0x5B4: StartClueBottle
    f32 spinAngle;          // 0x5B8: the angle round the z axis
    u8* anchorObject;       // 0x5BC: the object CollectClueBottle (the collect method) was made for
};

typedef char check_ClueBottle[sizeof(ClueBottle) == 0x5C0 ? 1 : -1];

#endif
