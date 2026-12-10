// SPDX-License-Identifier: CC0-1.0
// Class 0x42 (descriptor g_pairedObjectClass, 0x5C0 bytes), a direct child of class 0x03 with one state
// (0x550) and the objects of that state. Written for this project from what retail's code does
// (matching/config/us/classes.tsv); one struct. Its descriptor
// has class 0x03's slots, so desc03() is the accessor.
#ifndef PAIRED_OBJECT_H
#define PAIRED_OBJECT_H

#include "collider.h"
#include "sound_state_object.h"

struct PairController;  // pair_controller.h

struct PairedObject : Collider {
    s32 state;      // 0x550: -1 at set-up (InitPairedObject); SetPairedState sets it
    f32 stateTime;  // 0x554: the time of the last state change (SetPairedState)
    PairController* controller; // 0x558: the pair controller it belongs to; SetPairedState hands it to the state's functions
    BaseObject* partner; // 0x55C: an object (HandlePairedHit tells its slot 31 when it is hit)
    SoundStateObject* attachment; // 0x560
    f32 maxSpeed;   // 0x564: the fastest it steers (SteerPairedObjectWithinArea)
    f32 maxTurn;    // 0x568: the fastest it turns, in radians a second (SteerPairedObjectWithinArea)
    u8 pad56C[0x570 - 0x56C];
    Vec4 steerTarget;  // 0x570: the offset state 2 steers to (UpdatePairedObject); its y (0x574) is scaled by the controller's
    f32 nextOffsetTime; // 0x580: the clock time after which state 2 moves the offset on (UpdatePairedObject)
    f32 offsetWaitMin; // 0x584: 1.0 at set-up
    f32 offsetWaitMax; // 0x588: 2.5 at set-up
    Animation* roamAnimation; // 0x58C: the animations SetPairedState starts by state (f58C..f598)
    Animation* pairedAnimation; // 0x590
    Animation* attachAnimation; // 0x594
    Animation* removeAnimation; // 0x598
    AnimationPlayer* activeHandle; // 0x59C: the one started last (stopped on the next change)
    union {
        StateGraph* graphState7; // 0x5A0: the state graph SetPairedState runs in state 7
        PairedObject* nextFree;  // 0x5A0: the link of the controller's free and paired lists
    };
    StateGraph* graphState8; // 0x5A4: the one it runs in state 8
    StateWalker* graphWalker; // 0x5A8: the walker running graphState7 or graphState8 (CreateStateWalker)
    void* notifyRecord; // 0x5AC: a record set up by slot 10 (FindOrBuildMemberGroup); its first word
                            //        is the object HandlePairedHit sends a message to
    union {
        PairedObject* nextActive;  // 0x5B0: the link of the controller's active list
        PackedWord8 keptBytes;     // 0x5B0: kept across slot 9 (CopyPairedObject)
    };
    u8 pad5B8[0x5C0 - 0x5B8];
};

typedef char check_PairedObject[sizeof(PairedObject) == 0x5C0 ? 1 : -1];

#endif
