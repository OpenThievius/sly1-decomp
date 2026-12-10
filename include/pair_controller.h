// SPDX-License-Identifier: CC0-1.0
// Class 0x5F (descriptor g_pairControllerClass, 0x660 bytes), a placed object with a blended pose and a
// small state machine (ChoosePairControllerState picks the state, UpdatePairController acts on it, BlendPairControllerPose
// blends two poses). Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset. Fields are named for what the code does with them; the naming
// step may rename them.
#ifndef PAIR_CONTROLLER_H
#define PAIR_CONTROLLER_H

#include "placed_object.h"

struct PairedObject;
struct SoundStateObject;

struct ObjectCreator;  // the object at 0x358 (object_creator.h; UpdatePairController reads its state at 0x550)
struct StepSequence;   // class 0x65 (step_sequence.h)

struct __attribute__((aligned(16))) AlignedQuad { f32 a, b, c, d; };

// A value that moves with a speed and an acceleration (BlendPairControllerPose steps it by the frame time).
struct BlendMotion {
    f32 pos;  // 0x00
    f32 vel;  // 0x04
    f32 acc;  // 0x08
};

// The coefficients of a quadratic in t (a + bt + ct^2).
struct BlendQuad {
    f32 a, b, c;
};

// One tuning value or pair of values that moves from a start to an end along a quadratic of the
// frame time (UpdatePairControllerTuning): value[0..1] are the starts and value[2..3] the ends of
// up to two values.
struct BlendedPair {
    f32 value[4];  // 0x00
    BlendQuad q;   // 0x10
    f32 pad1C;     // 0x1C
};

// The six blends at 0x560, in the order the controller's tuning values come from them.
struct TuningBlends {
    BlendedPair limit;  // 0x560: the most paired objects out at once
    BlendedPair attachLimit; // 0x580
    BlendedPair startDelay; // 0x5A0: the two ends of the wait before the next start
    BlendedPair attachDelay; // 0x5C0
    BlendedPair speed;  // 0x5E0: f644
    BlendedPair turn;   // 0x600: f648
};

// 0x5F: InitPairController sets it up (the lists, the ids, the tuning values and two copies of the
// pose table); BlendPairControllerPose blends the pose at 0x3E0 with the one at 0x4A0 into 0x560.
struct PairController : PlacedObject {
    s32 firstTemplateId;  // 0x2D0: -1 for none
    s32 secondTemplateId; // 0x2D4
    s32 watchedObjectId;  // 0x2D8
    s32 targetId;         // 0x2DC
    s32 idCount;          // 0x2E0
    s32 ids[1];           // 0x2E4
    u8 pad2E8[0x330 - 0x2E8];
    Vec4 spawnCenter; // 0x330: the center new objects start around
    // 0x340: the radius of the circle around spawnCenter: a new object starts beyond it (plus
    // its own radius at 0x3D0), and SteerPairedObjectWithinArea turns a paired object's path
    // that crosses it to 1.5 radii out
    f32 innerRadius;        // 0x340
    f32 spawnRadius;        // 0x344
    f32 offsetRadius;       // 0x348
    f32 yScale;             // 0x34C
    f32 spawnHeight;        // 0x350
    WalkerCollider* watchedObject; // 0x354
    ObjectCreator* target;  // 0x358
    union {
        PairedObject* pairedFirstsHead;
        u8 pairedFirsts[0x368 - 0x35C];  // lists (SetListLinkOffset sets their element size)
    };
    union {
        PairedObject* waitingFirstsHead;
        u8 waitingFirsts[0x374 - 0x368];
    };
    union {
        PairedObject* spareFirstsHead;
        u8 spareFirsts[0x380 - 0x374];
    };
    s32 outCount;  // 0x380: paired objects out; at outLimit a removal schedules the next start (f62C to f630 later, at f634)
    union {
        PairedObject* activeSecondsHead;
        u8 activeSeconds[0x390 - 0x384];
    };
    union {
        PairedObject* spareSecondsHead;
        u8 spareSeconds[0x39C - 0x390];
    };
    s32 attachCount;  // 0x39C: attachments out; at f628 a removal schedules the next (f638 to f63C later, at f640)
    union {
        SoundStateObject* freeAttachmentsHead;
        u8 freeAttachments[0x3AC - 0x3A0];
    };
    u8 usedAttachments[0x3B8 - 0x3AC];
    s32 spawnLimit;  // 0x3B8: 0x28 after setup
    s32 spawnedCount; // 0x3BC
    s32 transitionCount; // 0x3C0
    s32 finishedCount; // 0x3C4
    u8 pad3C8[0x3D0 - 0x3C8];
    union {
        AlignedQuad kinQuad;  // 0x3D0: set from g_unitXQuad (1, 0, 0: weight 1, at rest)
        BlendMotion kin;      // 0x3D0: the blend's weight, speed and acceleration
    };
    f32 poseA[48];  // 0x3E0
    f32 poseB[48];  // 0x4A0
    union {
        f32 poseOut[48];  // 0x560
        TuningBlends blend; // 0x560: the same bytes, read as the tuning blends
    };
    s32 poseIndex;  // 0x620
    s32 outLimit;   // 0x624: the most paired objects out at once
    s32 attachLimit; // 0x628
    f32 startDelayMin; // 0x62C: the shortest wait before the next start
    f32 startDelayMax; // 0x630: the longest
    f32 nextStartTime; // 0x634
    f32 attachDelayMin; // 0x638
    f32 attachDelayMax; // 0x63C
    f32 nextAttachTime; // 0x640
    f32 blendedSpeed; // 0x644: the speed blended from the two blend values
    f32 blendedTurn; // 0x648: the turn rate blended from the two blend values
    s32 entryVariant; // 0x64C: -1 for none; the state BlendPairControllerPose compares
    s32 state;      // 0x650: -1 for none; the state machine's state
    f32 stateStartTime; // 0x654
    // 0x658: the step sequence state 1, 3 or 5 shows in the Binocucom screen (found by id
    // 0x33B, 0x33E or 0x33D, as the box's child, which other code reads as one); state 5 starts the
    // target only while it is not playing (state 3) [inference: its class is not checked]
    StepSequence* link; // 0x658
    u8 pad65C[0x660 - 0x65C];
};

typedef char check_PairController[sizeof(PairController) == 0x660 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitPairController(PairController* self);                       // 0x5F slot 0
void BlendPairControllerPose(PairController* self);                  // 0x5F slot 16
void UpdatePairController(PairController* self, f32 dt);             // 0x5F slot 17
void ShowPairControllerElement(PairController* self);                // 0x5F slot 46

#endif
