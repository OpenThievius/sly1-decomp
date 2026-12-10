// SPDX-License-Identifier: CC0-1.0
// Class 0x68 (descriptor 0x6A0 bytes, parent 0x02), the chicken hunt's manager (Down Home
// Cooking: whack 50 chickens in 1:30, with bomb roosters released in pairs): the count and its
// goal, a table of spawns (+0x2E0), the pools of chickens and roosters, its stage walker
// (ChickenHuntStage, minigame_stage.h), a timer, and two sets of parameters blended by the count. Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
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

struct ChickenHuntPair {
    f32 a;
    f32 b;
    void Set(f32 x, f32 y)
    {
        a = x;
        b = y;
    }
};

// One set of 44 words (0xB0 bytes); the constructor copies g_defaultChickenHuntParams into both.
struct __attribute__((aligned(16))) ChickenHuntParams {
    s32 w[0x11];
    ChickenHuntPair waitFrom;   // 0x44: the low and high wait at an empty fill, and
    ChickenHuntPair waitTo;     // 0x4C  at a full one (BlendedChickenHuntParams's waitMinFrom to
                                //       waitMaxTo, which ComputeChickenHuntRates blends)
    s32 rest[0x17];
};

struct ChickenHuntTimerState {
    s32 state;
    f32 scale;
    s32 count;
    void Init()
    {
        state = 0;
        scale = 1.0f;
        count = 0;
    }
};

// The table at +0x2E0: an object, two things found from it, a key (HandleChickenHuntManagerNotification clears the
// key of a slot whose object goes away; ReleaseChickenAtRandomSpawn starts an animation player into it).
// ReleaseChickenAtRandomSpawn hands a free slot to the pool's chosen agent (Chicken::slot), which
// clears `taken` when it is done with it (EnterChickenState, EnterBombRoosterState through BombRooster::slot).
struct ChickenHuntSpawn {
    union {
        s32 id;             // 0x00: the object's id, until PostLoad finds it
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
            f32 clipSpeed;         // 0x444: the speed a rooster's clip plays at
            f32 chickenRunSpeed;   // 0x448: the animation speed of a chicken running (EnterChickenState)
        };
    };
    s32 maxChickens;        // 0x44C: the most chickens out at once
    s32 maxBombRoosters;    // 0x450: 2 at setup
    s32 chickensOut;        // 0x454
    s32 bombRoostersOut;    // 0x458: lowered as each rooster goes (RemoveBombRooster)
    f32 nextRoosterTime;    // 0x45C: the largest float at setup (D_00249FB0)
    f32 nextChickenTime;    // 0x460
    s32 roostersStarted;    // 0x464: 0 at setup
    u8 pad468[0x470 - 0x468];
    union {
        ChickenHuntTimerState timer; // 0x470
        f32 poly[3];        // 0x470: coefficients (StartChickenHuntManager)
    };
    u8 pad47C[0x480 - 0x47C];
    ChickenHuntParams params0; // 0x480
    ChickenHuntParams params1; // 0x530
    f32 blend[44];          // 0x5E0: the blend of the two sets (StartChickenHuntManager)
    s32 setIndex;           // 0x690
    u8 pad694[0x6A0 - 0x694];
};

typedef char check_ChickenHuntManager[sizeof(ChickenHuntManager) == 0x6A0 ? 1 : -1];

void InitChickenHuntManager(ChickenHuntManager* self);                        // slot 0
void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key); // slot 13
void StartChickenHuntManager(ChickenHuntManager* self);                       // slot 16
void UpdateChickenHuntManager(ChickenHuntManager* self, f32 dt);              // slot 17
void ShowChickenHuntDisplays(ChickenHuntManager* self);                       // slot 46

#endif
