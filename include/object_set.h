// SPDX-License-Identifier: CC0-1.0
// Class 0x2C (descriptor g_objectSetClass, 0x5A0 bytes), an object with collision that looks up a few
// objects of its world when it is loaded and keeps them (PostLoadObjectSet finds them by id,
// StartObjectSet lets go of them), and its two subclasses 0x2D (0x5B0) and 0x2E (0x5C0), whose
// loaders keep one more value each. Written for this project from what the game's code does
// (src/game/object_set.cpp).
//
// Each class derives from its parent's, with every field at its offset and the pads
// that keep it there, up to the size the descriptor gives.
#ifndef OBJECT_SET_H
#define OBJECT_SET_H

#include "collider.h"

struct MemberObject;    // transform_object.h

struct ObjectSet : Collider {
    f32 reachBonus;         // 0x550: added to the active collider's reach (UpdateObjectSet)
    s32 activated;          // 0x554: the init method (InitObjectSet) sets 1; GetObjectSetActivationState (slot 72) tests it
    s32 hasScreenFadeMember; // 0x558: StartObjectSet (the start method) sets 1 when a member's animation has a screen fade
    s32 keyCount;           // 0x55C: how many ids follow; AddObjectSetKey appends at keys[keyCount++]
    s32 keys[4];            // 0x560: the ids PostLoadObjectSet (the post-load method) looks up in the world
    s32 foundCount;         // 0x570: how many objects were found
    BaseObject* found[4];   // 0x574: the found objects (the post-load and start methods, the collect method, the notification handler: HandleObjectSetNotification compares
                            //        each with the anim of an animation player that ended)
    MemberObject* memberGroup; // 0x584: the member (class 0x77) or member group (0x78) among its
                            //        children that LoadObjectSet finds (FindOrBuildMemberGroup);
                            //        NotifyObjectSetTarget sends it a message
    s32 memberAnimationEnded[4]; // 0x588: HandleObjectSetNotification (the notification handler) marks the members whose animation ended; never read
    s32 playerAnimationEnded; // 0x598: set when the player's state animation player ended (HandleObjectSetNotification); never read
    s32 contactLatched;     // 0x59C: LatchObjectSetContact (the contact-value method)
};

typedef char check_ObjectSet[sizeof(ObjectSet) == 0x5A0 ? 1 : -1];

struct FlaggedObjectSet : ObjectSet {
    s32 flagIndex;          // 0x5A0: the init method (InitFlaggedObjectSet) stores a table entry; the others pass it as an index
    u8 pad5A4[0x5B0 - 0x5A4];
};

typedef char check_FlaggedObjectSet[sizeof(FlaggedObjectSet) == 0x5B0 ? 1 : -1];

struct ClueBottle : ObjectSet {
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

typedef char check_NumberedItem[sizeof(ClueBottle) == 0x5C0 ? 1 : -1];

#endif
