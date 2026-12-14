// SPDX-License-Identifier: CC0-1.0
// Class 0x5F (descriptor g_chestHuntManagerClass, 0x660 bytes), the manager of Treasure in the
// Depths, the one level that holds it (chest_hunt.cpp says why; formerly named PairController): it drops the
// treasure chests (class 0x43), sends the crabs (class 0x42) out of their tubes, counts the chests
// opened against chestTotal and fails the job when a crab delivers one. A placed object with a
// blended pose and a small state machine (ChooseChestHuntState picks the state,
// UpdateChestHuntManager acts on it, BlendChestHuntManagerPose blends two poses). Written for this project from what the game's code does.
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset. Fields are named for what the code does with them; the naming
// step may rename them.
#ifndef CHEST_HUNT_MANAGER_H
#define CHEST_HUNT_MANAGER_H

#include "placed_object.h"

struct Crab;
struct SpawnPoint;

struct ChestHuntKeyHolder;  // the object at 0x358 (chest_hunt_key_holder.h; UpdateChestHuntManager reads its state at 0x550)
struct StepSequence;   // class 0x65 (step_sequence.h)

struct __attribute__((aligned(16))) AlignedQuad { f32 a, b, c, d; };

// The quadratic of the level's assist level, a + x (b + x c) clamped to 0..1, that weighs poseB
// against poseA (BlendChestHuntManagerPose); a script property (0x3D0).
struct ChestHuntAssistCurve {
    f32 a;  // 0x00
    f32 b;  // 0x04
    f32 c;  // 0x08
};

// The coefficients of a quadratic in t (a + bt + ct^2).
struct BlendQuad {
    f32 a, b, c;
};

// One tuning value or pair of values that moves from a start to an end along a quadratic of the
// frame time (UpdateChestHuntTuning): value[0..1] are the starts and value[2..3] the ends of
// up to two values.
struct BlendedPair {
    f32 value[4];  // 0x00
    BlendQuad q;   // 0x10
    f32 pad1C;     // 0x1C
};

// The six blends at 0x560, in the order the controller's tuning values come from them.
struct TuningBlends {
    BlendedPair chestLimit; // 0x560: the most treasure chests out at once
    BlendedPair crabLimit; // 0x580: the most crabs out of their tubes at once
    BlendedPair chestDelay; // 0x5A0: the two ends of the wait before the next chest
    BlendedPair crabDelay; // 0x5C0: the same for the next crab
    BlendedPair crabSpeed; // 0x5E0: the crabs' top speed (crabSpeed)
    BlendedPair crabTurn; // 0x600: the crabs' top turn rate (crabTurn)
};

// 0x5F: InitChestHuntManager sets it up (the lists, the ids, the tuning values and two copies of the
// pose table); BlendChestHuntManagerPose blends the pose at 0x3E0 with the one at 0x4A0 into 0x560.
struct ChestHuntManager : PlacedObject {
    s32 chestTemplateId;  // 0x2D0: -1 for none
    s32 crabTemplateId; // 0x2D4
    s32 submarineId;  // 0x2D8
    s32 targetId;         // 0x2DC
    s32 idCount;          // 0x2E0
    s32 ids[1];           // 0x2E4: the tubes' ids (AppendChestHuntTubeId)
    u8 pad2E8[0x330 - 0x2E8];
    Vec4 spawnCenter; // 0x330: the center new objects start around
    // 0x340: the radius of the circle around spawnCenter: a new object starts beyond it (plus
    // its own radius at 0x3D0), and SteerCrabWithinArea turns a crab's path
    // that crosses it to 1.5 radii out
    f32 innerRadius;        // 0x340
    f32 spawnRadius;        // 0x344
    f32 offsetRadius;       // 0x348
    f32 yScale;             // 0x34C
    f32 spawnHeight;        // 0x350
    Submarine* submarine; // 0x354
    ChestHuntKeyHolder* target;  // 0x358
    union {
        Crab* claimedChestsHead;
        u8 claimedChests[0x368 - 0x35C];  // lists (SetListLinkOffset sets their element size)
    };
    union {
        Crab* waitingChestsHead;
        u8 waitingChests[0x374 - 0x368];
    };
    union {
        Crab* spareChestsHead;
        u8 spareChests[0x380 - 0x374];
    };
    s32 chestsOut;  // 0x380: chests out; at chestLimit a removal schedules the next start (chestDelayMin to chestDelayMax later, at nextChestTime)
    union {
        Crab* activeCrabsHead;
        u8 activeCrabs[0x390 - 0x384];
    };
    union {
        Crab* spareCrabsHead;
        u8 spareCrabs[0x39C - 0x390];
    };
    s32 crabsOut;  // 0x39C: crabs out of their tubes; at crabLimit a removal schedules the next (crabDelayMin to crabDelayMax later, at nextCrabTime)
    union {
        SpawnPoint* freeTubesHead;
        u8 freeTubes[0x3AC - 0x3A0]; // 0x3A0: the free crab tubes (spawn points, class 0x44, linked at SpawnPoint::listNext; ResolveChestHuntManagerLinks)
    };
    u8 usedTubes[0x3B8 - 0x3AC]; // 0x3AC: the tubes a crab is leaving or carrying its chest back to (ReleaseCrabFromTube; ReleaseCrabTube frees them)
    s32 chestTotal;  // 0x3B8: 0x28 after setup
    s32 chestsSpawned; // 0x3BC
    s32 deliveredCount; // 0x3C0
    s32 openedCount; // 0x3C4
    u8 pad3C8[0x3D0 - 0x3C8];
    union {
        AlignedQuad assistCurveQuad;  // 0x3D0: set from g_unitXQuad (1, 0, 0: poseB whatever the assist)
        ChestHuntAssistCurve assistCurve; // 0x3D0: the same, read as the curve
    };
    f32 poseA[48];  // 0x3E0
    f32 poseB[48];  // 0x4A0
    union {
        f32 poseOut[48];  // 0x560
        TuningBlends blend; // 0x560: the same bytes, read as the tuning blends
    };
    s32 poseIndex;  // 0x620
    s32 chestLimit;   // 0x624: the most chests out at once
    s32 crabLimit; // 0x628: the most crabs out at once
    f32 chestDelayMin; // 0x62C: the shortest wait before the next chest
    f32 chestDelayMax; // 0x630: the longest
    f32 nextChestTime; // 0x634
    f32 crabDelayMin; // 0x638
    f32 crabDelayMax; // 0x63C
    f32 nextCrabTime; // 0x640
    f32 crabSpeed; // 0x644: the speed blended from the two blend values
    f32 crabTurn; // 0x648: the turn rate blended from the two blend values
    s32 entryVariant; // 0x64C: -1 for none; the state BlendChestHuntManagerPose compares
    s32 state;      // 0x650: -1 for none; the state machine's state
    f32 stateStartTime; // 0x654
    // 0x658: the step sequence state 1, 3 or 5 shows in the Binocucom screen (found by id
    // 0x33B, 0x33E or 0x33D, as the box's child, which other code reads as one); state 5 starts the
    // target only while it is not playing (state 3) [inference: its class is not checked]
    StepSequence* link; // 0x658
    u8 pad65C[0x660 - 0x65C];
};

typedef char check_ChestHuntManager[sizeof(ChestHuntManager) == 0x660 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void InitChestHuntManager(ChestHuntManager* self);                       // class 0x5F's init method
void BlendChestHuntManagerPose(ChestHuntManager* self);                  // class 0x5F's start method
void UpdateChestHuntManager(ChestHuntManager* self, f32 dt);             // class 0x5F's update method
void ShowChestHuntCount(ChestHuntManager* self);                // class 0x5F's screen-elements method

#endif
