// SPDX-License-Identifier: CC0-1.0
// Class 0x68 (descriptor 0x6A0 bytes, parent 0x02), the chicken hunt's manager (Down Home
// Cooking: whack 50 chickens in 1:30, with bomb roosters released in pairs): the count and its
// goal, a table of spawns (+0x2E0), the pools of chickens and roosters, its stage walker
// (ChickenHuntStage, minigame_stage.h), and two sets of parameters, blended by the level's assist
// level into the set whose curves of the count set the hunt's rates. Written for this project
// from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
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
    f32 maxChickensFrom;    // 0x00: the most chickens out at once (8 by default)
    f32 maxChickensTo;      // 0x04: (6)
    u8 pad08[8];
    ChickenHuntQuadratic maxChickensCurve; // 0x10
    u8 pad1C[4];
    ChickenHuntPair delayFrom; // 0x20: the wait between two chickens (0.3 to 0.6 s)
    ChickenHuntPair delayTo; // 0x28: (0.8 to 1.3 s)
    ChickenHuntQuadratic delayCurve; // 0x30
    u8 pad3C[4];
    f32 roosterTrigger;     // 0x40: the progress past which the bomb roosters start coming (0.3)
    ChickenHuntPair waitFrom; // 0x44: the wait before the next pair of roosters (3.5 to 5 s; 12 s
                            //       in the assisted set, InitChickenHuntManager)
    ChickenHuntPair waitTo; // 0x4C: (2 to 2.5 s; 12 s assisted)
    u8 pad54[0xC];
    ChickenHuntQuadratic waitCurve; // 0x60
    u8 pad6C[4];
    f32 roosterSpeedFrom;   // 0x70: the speed a running bomb rooster's clip plays at (0.85)
    f32 roosterSpeedTo;     // 0x74: (1.0)
    u8 pad78[8];
    ChickenHuntQuadratic roosterSpeedCurve; // 0x80
    u8 pad8C[4];
    f32 chickenSpeedFrom;   // 0x90: the speed a running chicken's clip plays at (0.8)
    f32 chickenSpeedTo;     // 0x94: (1.0)
    u8 pad98[8];
    ChickenHuntQuadratic chickenSpeedCurve; // 0xA0
    u8 padAC[4];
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

// The table at +0x2E0: an object, two things found from it, a key (HandleChickenHuntManagerNotification clears the
// key of a slot whose object goes away; ReleaseChickenAtRandomSpawn starts an animation player into it).
// ReleaseChickenAtRandomSpawn hands a free slot to the pool's chosen agent (Chicken::slot), which
// clears `taken` when it is done with it (EnterChickenState, EnterBombRoosterState through BombRooster::slot).
struct ChickenHuntSpawn {
    union {
        s32 id;             // 0x00: the object's id, until StartChickenHuntManager finds it
        BaseObject* obj;    // 0x00
    };
    BaseObject* anchor;     // 0x04: the object whose position and rotation the agent takes
    Animation* animation;   // 0x08: the animation played as an agent comes out
    AnimationPlayer* key;   // 0x0C: that animation's player while it runs
    s32 taken;              // 0x10: an agent holds the slot
};

struct ChickenHuntManager : PlacedObject {
    s32 chickenCount;       // 0x2D0: the chickens whacked (CountWhackedChicken)
    s32 chickenGoal;        // 0x2D4: 50 at setup
    f32 timeLimit;          // 0x2D8: 90.0 at setup
    s32 spawnCount;         // 0x2DC: spawns in use
    ChickenHuntSpawn spawns[16]; // 0x2E0
    ObjectPool* bombRoosterPool; // 0x420: the pool of bomb roosters (ReleaseBombRoosterPair takes the next ones)
    ObjectPool* chickenPool; // 0x424: the pool of chickens (ReleaseChickenAtRandomSpawn)
    StateGraph* stageGraph; // 0x428: the graph of its stages (a link resolved at start)
    StateWalker* stageWalker; // 0x42C: its stage walker (ChickenHuntStage)
    union {
        s32 lastStage;      // 0x430: the stage read from the walker
        u8 buf430[0x1C];
        struct {
            u8 pad430[4];
            f32 chickenDelayMin;   // 0x434: the shortest wait between two chickens (ComputeChickenHuntRates)
            f32 chickenDelayMax;   // 0x438: the longest
            f32 roosterWaitMin;    // 0x43C: the shortest wait before the next pair of roosters
            f32 roosterWaitMax;    // 0x440: the longest
            f32 roosterRunSpeed;   // 0x444: the speed a released rooster's running clip plays at (BombRooster::runSpeed)
            f32 chickenRunSpeed;   // 0x448: the animation speed of a chicken running (EnterChickenState)
        };
    };
    s32 maxChickens;        // 0x44C: the most chickens out at once
    s32 maxBombRoosters;    // 0x450: 2 at setup
    s32 chickensOut;        // 0x454
    s32 bombRoostersOut;    // 0x458: lowered as each rooster goes (RemoveBombRooster)
    f32 nextRoosterTime;    // 0x45C: TIME_NEVER (the largest float) at setup
    f32 nextChickenTime;    // 0x460
    s32 roostersStarted;    // 0x464: 0 at setup
    u8 pad468[0x470 - 0x468];
    ChickenHuntAssistCurve assistCurve; // 0x470: the assisted set's weight by the assist level
    u8 pad47C[0x480 - 0x47C];
    ChickenHuntParams baseParams; // 0x480: the set at no assist
    ChickenHuntParams assistedParams; // 0x530: the set at full assist (rooster waits of 12 s)
    ChickenHuntParams blend; // 0x5E0: the two sets blended by assistCurve (StartChickenHuntManager)
    s32 editedSet;          // 0x690: the set the script's parameter properties reach, 0 base or 1
                            // assisted (GetChickenHuntParams); a script property
    u8 pad694[0x6A0 - 0x694];
};

typedef char check_ChickenHuntManager[sizeof(ChickenHuntManager) == 0x6A0 ? 1 : -1];

void InitChickenHuntManager(ChickenHuntManager* self);                        // init method
void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key); // notification handler
void StartChickenHuntManager(ChickenHuntManager* self);                       // start method
void UpdateChickenHuntManager(ChickenHuntManager* self, f32 dt);              // update method
void ShowChickenHuntDisplays(ChickenHuntManager* self);                       // screen-elements method

#endif
