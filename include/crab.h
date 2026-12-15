// SPDX-License-Identifier: CC0-1.0
// Class 0x42 (descriptor g_crabClass, 0x5C0 bytes), a crab of Treasure in the Depths, its only level
// (formerly named PairedObject): it leaves a tube, chases and grabs a treasure chest and carries it
// back to a tube (CrabState, chest_hunt.cpp). A direct child of class 0x03 with one state
// (0x550) and the objects of that state. Written for this project from what the game's code does;
// one struct. Its descriptor
// has class 0x03's slots, so desc03() is the accessor.
#ifndef CRAB_H
#define CRAB_H

#include "collider.h"
#include "spawn_point.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct MemberObject;      // class 0x77 (transform_object.h)

struct Crab : Collider {
    s32 state;      // -1 at set-up (InitCrab); SetCrabState sets it
    f32 stateTime;  // the time of the last state change (SetCrabState); never read
    ChestHuntManager* controller; // the chest hunt manager it belongs to; SetCrabState hands it to the state's functions
    BaseObject* partner; // the treasure chest it guards (HandleCrabHit breaks it with SetTreasureChestState when it is hit)
    SpawnPoint* tube; // the tube (spawn point, class 0x44) it came out of, then the one it carries its chest to
    f32 maxSpeed;   // the fastest it steers (SteerCrabWithinArea)
    f32 maxTurn;    // the fastest it turns, in radians a second (SteerCrabWithinArea)
    Vec4 steerTarget;  // the offset state 2 steers to (UpdateCrab); its y (0x574) is scaled by the controller's
    f32 nextOffsetTime; // the clock time after which state 2 moves the offset on (UpdateCrab)
    f32 offsetWaitMin; // 1.0 at set-up
    f32 offsetWaitMax; // 2.5 at set-up
    Animation* roamAnimation; // the animations SetCrabState starts by state (roamAnimation to removeAnimation)
    Animation* pairedAnimation;
    Animation* attachAnimation;
    Animation* removeAnimation;
    AnimationPlayer* activeHandle; // the one started last (stopped on the next change)
    union {
        StateGraph* graphState7; // the state graph SetCrabState runs in state 7
        Crab* nextFree;  // the link of the controller's free and paired lists
    };
    StateGraph* graphState8; // the one it runs in state 8
    StateWalker* graphWalker; // the walker running graphState7 or graphState8 (CreateStateWalker)
    MemberObject* notifyRecord; // the member object (class 0x77) or member group (class 0x78) under it, or 0
                            //        (FindOrBuildMemberGroup, the load method); HandleCrabHit sends it a message
    union {
        Crab* nextActive;  // the link of the controller's active list
        UnalignedDword keptBytes;  // kept across the copy method (CopyCrab)
    };
    u8 reserved[8];
};

typedef char check_Crab[sizeof(Crab) == 0x5C0 ? 1 : -1];

#endif
