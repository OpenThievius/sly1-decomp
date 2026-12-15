// SPDX-License-Identifier: CC0-1.0
// Class 0x43 (descriptor g_treasureChestClass, 0x5B0 bytes), a treasure chest of Treasure in the
// Depths, its only level (formerly named HitTarget): dropped in by the chest hunt manager, it sinks
// (its effect spawner runs by its fall speed), and breaks open after hitLimit hits (8 by default;
// the level may load another), which counts it as opened; a crab may grab it and carry it off. A direct child of class 0x03: a state (0x550) that
// counts up through eight steps (0x568) as it is hit, then is done at 9. Written
// for this project from what the game's code does; one struct.
// Its descriptor has class 0x03's slots (ColliderDescriptor).
#ifndef TREASURE_CHEST_H
#define TREASURE_CHEST_H

#include "collider.h"
#include "effect_spawner.h"
#include "spawn_point.h"
#include "time_polynomial.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct MemberObject;      // class 0x77 (transform_object.h)

struct TreasureChest : Collider {
    s32 state;      // -1 at set-up (InitTreasureChest); SetTreasureChestState sets it
    f32 stateTime;  // the time of the last state change
    ChestHuntManager* controller; // told when the state leaves 9 (SetTreasureChestState)
    Collider* partner;
    StateGraph* stateGraph; // its animation state graph (link 0x2A3; the start method starts a walker on it with CreateStateWalker)
    StateWalker* stateWalker; // that walker; SetTreasureChestState moves it to each state's key (g_treasureChestStateIds)
    s32 hitLimit;   // 8 at set-up, a script property the level may load: the hits the chest takes before it breaks (ApplyTreasureChestHit)
    f32 recoverDelay; // 1.0 at set-up (ChooseTreasureChestState)
    f32 hitInterval; // 0.2 at set-up (the time between two hits)
    MemberObject* notifyRecord; // the member object (class 0x77) or member group (class 0x78) under it, or 0
                            //        (FindOrBuildMemberGroup, the load method); ApplyTreasureChestHit sends it a message
    EffectSpawner* scaledObject; // the object UpdateTreasureChest scales (its 0x2DC and 0x2E0)
    union {
        struct {
            f32 spawnerIntervalMin; // the two floats the start method copies from scaledObject's 0x2DC
            f32 spawnerIntervalMax;
        };
        ParticleRange spawnerInterval;
    };
    u8 spawnerIntervalPadding[12];
    TimePolynomial scalePoly;  // 1, 0, 0 at set-up
    u8 scalePolyPadding[4];
    UnalignedDword keptBytes; // kept across the copy method (CopyTreasureChest)
    u8 reserved[8];
};

typedef char check_TreasureChest[sizeof(TreasureChest) == 0x5B0 ? 1 : -1];

#endif
