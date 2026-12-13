// SPDX-License-Identifier: CC0-1.0
// Class 0x42 (descriptor g_crabClass, 0x5C0 bytes), a crab of Treasure in the Depths [inference]
// (formerly named PairedObject): it leaves a tube, chases and grabs a treasure chest and carries it
// back to a tube (CrabState, pair_controller.cpp). A direct child of class 0x03 with one state
// (0x550) and the objects of that state. Written for this project from what retail's code does
// (matching/config/us/classes.tsv); one struct. Its descriptor
// has class 0x03's slots, so desc03() is the accessor.
#ifndef CRAB_H
#define CRAB_H

#include "collider.h"
#include "sound_state_object.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct MemberObject;      // class 0x77 (transform_object.h)

struct Crab : Collider {
    s32 state;      // 0x550: -1 at set-up (InitCrab); SetCrabState sets it
    f32 stateTime;  // 0x554: the time of the last state change (SetCrabState)
    ChestHuntManager* controller; // 0x558: the chest hunt manager it belongs to; SetCrabState hands it to the state's functions
    BaseObject* partner; // 0x55C: the treasure chest it guards (HandleCrabHit breaks it with SetTreasureChestState when it is hit)
    SoundStateObject* tube; // 0x560: the tube it came out of, then the one it carries its chest to
    f32 maxSpeed;   // 0x564: the fastest it steers (SteerCrabWithinArea)
    f32 maxTurn;    // 0x568: the fastest it turns, in radians a second (SteerCrabWithinArea)
    u8 pad56C[0x570 - 0x56C];
    Vec4 steerTarget;  // 0x570: the offset state 2 steers to (UpdateCrab); its y (0x574) is scaled by the controller's
    f32 nextOffsetTime; // 0x580: the clock time after which state 2 moves the offset on (UpdateCrab)
    f32 offsetWaitMin; // 0x584: 1.0 at set-up
    f32 offsetWaitMax; // 0x588: 2.5 at set-up
    Animation* roamAnimation; // 0x58C: the animations SetCrabState starts by state (roamAnimation to removeAnimation)
    Animation* pairedAnimation; // 0x590
    Animation* attachAnimation; // 0x594
    Animation* removeAnimation; // 0x598
    AnimationPlayer* activeHandle; // 0x59C: the one started last (stopped on the next change)
    union {
        StateGraph* graphState7; // 0x5A0: the state graph SetCrabState runs in state 7
        Crab* nextFree;  // 0x5A0: the link of the controller's free and paired lists
    };
    StateGraph* graphState8; // 0x5A4: the one it runs in state 8
    StateWalker* graphWalker; // 0x5A8: the walker running graphState7 or graphState8 (CreateStateWalker)
    MemberObject* notifyRecord; // 0x5AC: the member object (class 0x77) or member group (class 0x78) under it, or 0
                            //        (FindOrBuildMemberGroup, the load method); HandleCrabHit sends it a message
    union {
        Crab* nextActive;  // 0x5B0: the link of the controller's active list
        PackedWord8 keptBytes;     // 0x5B0: kept across the copy method (CopyCrab)
    };
    u8 pad5B8[0x5C0 - 0x5B8];
};

typedef char check_Crab[sizeof(Crab) == 0x5C0 ? 1 : -1];

#endif
