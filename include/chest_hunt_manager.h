// SPDX-License-Identifier: CC0-1.0
// CLASS_CHEST_HUNT_MANAGER (descriptor g_chestHuntManagerClass, 0x660 bytes), the manager of
// Treasure in the Depths, the one level that holds it (chest_hunt.cpp says why; formerly named
// PairController): it drops the treasure chests (TreasureChest), sends the crabs (Crab) out of
// their tubes, counts the chests opened against chestTotal and fails the job when a crab delivers
// one. A placed object with a blended pose and a small state machine (ChooseChestHuntState picks
// the state, UpdateChestHuntManager acts on it, BlendChestHuntManagerPose blends two poses).
//
// Its fields follow PlacedObject's and end at the size its descriptor gives; the pads keep every
// field at its offset. Fields are named for what the code does with them; the naming
// step may rename them.
#ifndef CHEST_HUNT_MANAGER_H
#define CHEST_HUNT_MANAGER_H

#include "placed_object.h"

struct Crab;
struct SpawnPoint;

struct ChestHuntKeyHolder;  // the object at target (chest_hunt_key_holder.h; UpdateChestHuntManager reads its state)
struct StepSequence;   // CLASS_STEP_SEQUENCE (step_sequence.h)

struct __attribute__((aligned(16))) AlignedQuad { f32 a, b, c, d; };

// The quadratic of the level's assist level, a + x (b + x c) clamped to 0..1, that weighs poseB
// against poseA (BlendChestHuntManagerPose); a script property (0x3D0).
struct ChestHuntAssistCurve {
    f32 a;
    f32 b;
    f32 c;
};

// The coefficients of a quadratic in t (a + bt + ct^2).
struct BlendQuad {
    f32 a, b, c;
};

// One tuning value or pair of values that moves from a start to an end along a quadratic of the
// frame time (UpdateChestHuntTuning): value[0..1] are the starts and value[2..3] the ends of
// up to two values.
struct BlendedPair {
    f32 value[4];
    BlendQuad q;
    f32 reserved;
};

// The six blends at ChestHuntManager::blend, in the order the controller's tuning values come from
// them.
struct TuningBlends {
    BlendedPair chestLimit; // the most treasure chests out at once
    BlendedPair crabLimit; // the most crabs out of their tubes at once
    BlendedPair chestDelay; // the two ends of the wait before the next chest
    BlendedPair crabDelay; // the same for the next crab
    BlendedPair crabSpeed; // the crabs' top speed (crabSpeed)
    BlendedPair crabTurn; // the crabs' top turn rate (crabTurn)
};

#define CHEST_HUNT_TUBE_ID_CAPACITY 19      // ChestHuntManager::ids: the tubes' ids
#define CHEST_HUNT_POSE_FLOAT_COUNT 48      // the floats of one pose (ChestHuntManager::poseA, poseB, poseOut)

// 0x5F: InitChestHuntManager sets it up (the lists, the ids, the tuning values and two copies of the
// pose table); BlendChestHuntManagerPose blends poseA with poseB into poseOut.
struct ChestHuntManager : PlacedObject {
    s32 chestTemplateId;  // -1 for none
    s32 crabTemplateId;
    s32 submarineId;
    s32 targetId;
    s32 idCount;
    s32 ids[CHEST_HUNT_TUBE_ID_CAPACITY]; // the tubes' ids (AppendChestHuntTubeId)
    Vec4 spawnCenter; // the center new objects start around
    // the radius of the circle around spawnCenter: a new object starts beyond it (plus
    // its own radius at 0x3D0), and SteerCrabWithinArea turns a crab's path
    // that crosses it to 1.5 radii out
    f32 innerRadius;
    f32 spawnRadius;
    f32 offsetRadius;
    f32 yScale;
    f32 spawnHeight;
    Submarine* submarine;
    ChestHuntKeyHolder* target;
    ObjectList claimedChests; // the chests a crab is after (Crab, linked at Crab::nextFree)
    ObjectList waitingChests; // the chests out that no crab is after yet
    ObjectList spareChests;   // the chests not out
    s32 chestsOut;  // chests out; at chestLimit a removal schedules the next start (chestDelayMin to chestDelayMax later, at nextChestTime)
    ObjectList activeCrabs;   // the crabs out (linked at Crab::nextActive)
    ObjectList spareCrabs;    // the crabs in reserve
    s32 crabsOut;  // crabs out of their tubes; at crabLimit a removal schedules the next (crabDelayMin to crabDelayMax later, at nextCrabTime)
    ObjectList freeTubes;     // the free crab tubes (spawn points, SpawnPoint, linked at SpawnPoint::listNext; ResolveChestHuntManagerLinks)
    ObjectList usedTubes;     // the tubes a crab is leaving or carrying its chest back to (ReleaseCrabFromTube; ReleaseCrabTube frees them)
    s32 chestTotal;  // 0x28 after setup
    s32 chestsSpawned;
    s32 deliveredCount;
    s32 openedCount;
    u8 reserved0[8];
    union {
        Vec4 assistCurveQuad;         // set from g_unitXQuad (1, 0, 0: poseB whatever the assist)
        ChestHuntAssistCurve assistCurve; // the same, read as the curve
    };
    f32 poseA[CHEST_HUNT_POSE_FLOAT_COUNT];
    f32 poseB[CHEST_HUNT_POSE_FLOAT_COUNT];
    union {
        f32 poseOut[CHEST_HUNT_POSE_FLOAT_COUNT];
        TuningBlends blend; // the same bytes, read as the tuning blends
    };
    s32 poseIndex;
    s32 chestLimit;   // the most chests out at once
    s32 crabLimit; // the most crabs out at once
    f32 chestDelayMin; // the shortest wait before the next chest
    f32 chestDelayMax; // the longest
    f32 nextChestTime;
    f32 crabDelayMin;
    f32 crabDelayMax;
    f32 nextCrabTime;
    f32 crabSpeed; // the speed blended from the two blend values
    f32 crabTurn; // the turn rate blended from the two blend values
    s32 entryVariant; // -1 for none; the state BlendChestHuntManagerPose compares
    s32 state;      // -1 for none; the state machine's state
    f32 stateStartTime;
    // the step sequence state 1, 3 or 5 shows in the Binocucom screen (found by id
    // 0x33B, 0x33E or 0x33D, as the box's child, which other code reads as one); state 5 starts the
    // target only while it is not playing (state 3) [inference: its class is not checked]
    StepSequence* link;
};

typedef char check_ChestHuntManager[sizeof(ChestHuntManager) == 0x660 ? 1 : -1];

#endif
