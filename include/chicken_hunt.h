// SPDX-License-Identifier: CC0-1.0
// ChickenHuntManager (descriptor 0x6A0 bytes, parent PlacedObject), the chicken hunt's manager
// (Down Home Cooking: whack 50 chickens in 1:30, with bomb roosters released in pairs): the count
// and its goal, a table of spawns (spawns), the pools of chickens and roosters, its stage walker
// (CHICKEN_HUNT_STAGE_*, level_ids.h), and two sets of parameters, blended by the level's assist
// level into the set whose curves of the count set the hunt's rates.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef CHICKEN_HUNT_H
#define CHICKEN_HUNT_H

#include "placed_object.h"
struct ObjectPool;      // object_pool.h
struct StateGraph;      // state_walker.h
struct StateWalker;     // state_walker.h
struct Animation;
struct AnimationPlayer;

// A low and a high value: a range a random time is drawn from (RandomFloatInRange).
struct ChickenHuntPair {
    f32 min;
    f32 max;
    void Set(f32 lo, f32 hi)
    {
        min = lo;
        max = hi;
    }
};

// The coefficients of a quadratic in t, a + t * (b + t * c) (ChickenHuntCurve::Eval in
// chicken_hunt.cpp).
struct ChickenHuntQuadratic {
    f32 a;
    f32 b;
    f32 c;
};

// One set of the hunt's parameters (0xB0 bytes): for each rate the value at no progress
// ("From"), the value at full progress ("To"), and the quadratic of the progress (chickens
// whacked over the goal) that weighs the second against the first, clamped to 0..1
// (ComputeChickenHuntRates). Each group starts on 16 bytes; the pads are zero in the defaults.
// The level's script reads and writes the fields through GetChickenHuntParams.
// g_defaultChickenHuntParams (chicken_hunt.cpp) gives the defaults.
struct __attribute__((aligned(16))) ChickenHuntParams {
    f32 maxChickensFrom;    // the most chickens out at once (8 by default)
    f32 maxChickensTo;      // (6)
    u8 maxChickensRest[8];
    ChickenHuntQuadratic maxChickensCurve;
    u8 maxChickensCurveRest[4];
    ChickenHuntPair delayFrom; // the wait between two chickens (0.3 to 0.6 s)
    ChickenHuntPair delayTo; // (0.8 to 1.3 s)
    ChickenHuntQuadratic delayCurve;
    u8 delayCurveRest[4];
    f32 roosterTrigger;     // the progress past which the bomb roosters start coming (0.3)
    ChickenHuntPair waitFrom; // the wait before the next pair of roosters (3.5 to 5 s; 12 s
                            //       in the assisted set, InitChickenHuntManager)
    ChickenHuntPair waitTo; // (2 to 2.5 s; 12 s assisted)
    u8 waitRest[12];
    ChickenHuntQuadratic waitCurve;
    u8 waitCurveRest[4];
    f32 roosterSpeedFrom;   // the speed a running bomb rooster's clip plays at (0.85)
    f32 roosterSpeedTo;     // (1.0)
    u8 roosterSpeedRest[8];
    ChickenHuntQuadratic roosterSpeedCurve;
    u8 roosterSpeedCurveRest[4];
    f32 chickenSpeedFrom;   // the speed a running chicken's clip plays at (0.8)
    f32 chickenSpeedTo;     // (1.0)
    u8 chickenSpeedRest[8];
    ChickenHuntQuadratic chickenSpeedCurve;
    u8 chickenSpeedCurveRest[4];
};
typedef char check_ChickenHuntParams[sizeof(ChickenHuntParams) == 0xB0 ? 1 : -1];

// The quadratic of the level's assist level that weighs the assisted parameter set against the
// base one (StartChickenHuntManager); a script property (0x470). InitChickenHuntManager makes
// it the identity, so the weight is the assist level itself.
struct ChickenHuntAssistCurve {
    f32 c[3];
    void SetIdentity()
    {
        c[0] = 0.0f;
        c[1] = 1.0f;
        c[2] = 0.0f;
    }
};

// The table at spawns: an object, two things found from it, a key (HandleChickenHuntManagerNotification clears the
// key of a slot whose object goes away; ReleaseChickenAtRandomSpawn starts an animation player into it).
// ReleaseChickenAtRandomSpawn hands a free slot to the pool's chosen agent (Chicken::slot), which
// clears `taken` when it is done with it (EnterChickenState, EnterBombRoosterState through BombRooster::slot).
struct ChickenHuntSpawn {
    union {
        s32 id;             // the object's id, until StartChickenHuntManager finds it
        BaseObject* obj;
    };
    BaseObject* anchor;     // the object whose position and rotation the agent takes
    Animation* animation;   // the animation played as an agent comes out
    AnimationPlayer* key;   // that animation's player while it runs
    s32 taken;              // an agent holds the slot
};

#define CHICKEN_HUNT_SPAWN_CAPACITY 16      // ChickenHuntManager::spawns

struct ChickenHuntManager : PlacedObject {
    s32 chickenCount;       // the chickens whacked (CountWhackedChicken)
    s32 chickenGoal;        // 50 at setup
    f32 timeLimit;          // 90.0 at setup
    s32 spawnCount;         // spawns in use
    ChickenHuntSpawn spawns[CHICKEN_HUNT_SPAWN_CAPACITY];
    ObjectPool* bombRoosterPool; // the pool of bomb roosters (ReleaseBombRoosterPair takes the next ones)
    ObjectPool* chickenPool; // the pool of chickens (ReleaseChickenAtRandomSpawn)
    StateGraph* stageGraph; // the graph of its stages (a link resolved at start)
    StateWalker* stageWalker; // its stage walker (CHICKEN_HUNT_STAGE_*)
    s32 lastStage;          // the stage read from the walker
    f32 chickenDelayMin;    // the shortest wait between two chickens (ComputeChickenHuntRates)
    f32 chickenDelayMax;    // the longest
    f32 roosterWaitMin;     // the shortest wait before the next pair of roosters
    f32 roosterWaitMax;     // the longest
    f32 roosterRunSpeed;    // the speed a released rooster's running clip plays at (BombRooster::runSpeed)
    f32 chickenRunSpeed;    // the animation speed of a chicken running (EnterChickenState)
    s32 maxChickens;        // the most chickens out at once
    s32 maxBombRoosters;    // 2 at setup
    s32 chickensOut;
    s32 bombRoostersOut;    // lowered as each rooster goes (RemoveBombRooster)
    f32 nextRoosterTime;    // TIME_NEVER (the largest float) at setup
    f32 nextChickenTime;
    s32 roostersStarted;    // 0 at setup
    u8 reserved0[8];
    ChickenHuntAssistCurve assistCurve; // the assisted set's weight by the assist level
    u8 assistCurveRest[4];
    ChickenHuntParams baseParams; // the set at no assist
    ChickenHuntParams assistedParams; // the set at full assist (rooster waits of 12 s)
    ChickenHuntParams blend; // the two sets blended by assistCurve (StartChickenHuntManager)
    s32 editedSet;          // the set the script's parameter properties reach, 0 base or 1
                            // assisted (GetChickenHuntParams); a script property
};

typedef char check_ChickenHuntManager[sizeof(ChickenHuntManager) == 0x6A0 ? 1 : -1];

#endif
