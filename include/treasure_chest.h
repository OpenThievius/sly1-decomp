// SPDX-License-Identifier: CC0-1.0
// Class 0x43 (descriptor g_treasureChestClass, 0x5B0 bytes), a treasure chest of Treasure in the
// Depths, its only level (formerly named HitTarget): dropped in by the chest hunt manager, it sinks
// (its effect spawner runs by its fall speed), and breaks open after hitLimit hits (8 by default;
// the level may load another), which counts it as opened; a crab may grab it and carry it off. A direct child of class 0x03: a state (0x550) that
// counts up through eight steps (0x568) as it is hit, then is done at 9. Written
// for this project from what the game's code does; one struct.
// Its descriptor has class 0x03's slots (desc03()).
#ifndef TREASURE_CHEST_H
#define TREASURE_CHEST_H

#include "collider.h"
#include "effect_spawner.h"
#include "spawn_point.h"
#include "time_polynomial.h"

struct ChestHuntManager;  // chest_hunt_manager.h
struct MemberObject;      // class 0x77 (transform_object.h)

struct TreasureChest : Collider {
    s32 state;      // 0x550: -1 at set-up (InitTreasureChest); SetTreasureChestState sets it
    f32 stateTime;  // 0x554: the time of the last state change
    ChestHuntManager* controller; // 0x558: told when the state leaves 9 (SetTreasureChestState)
    Collider* partner; // 0x55C
    StateGraph* stateGraph; // 0x560: its animation state graph (link 0x2A3; the start method starts a walker on it with CreateStateWalker)
    StateWalker* stateWalker; // 0x564: that walker; SetTreasureChestState moves it to each state's key (g_treasureChestStateIds)
    s32 hitLimit;   // 0x568: 8 at set-up, a script property the level may load: the hits the chest takes before it breaks (ApplyTreasureChestHit)
    f32 recoverDelay; // 0x56C: 1.0 at set-up (ChooseTreasureChestState)
    f32 hitInterval; // 0x570: 0.2 at set-up (the time between two hits)
    MemberObject* notifyRecord; // 0x574: the member object (class 0x77) or member group (class 0x78) under it, or 0
                            //        (FindOrBuildMemberGroup, the load method); ApplyTreasureChestHit sends it a message
    EffectSpawner* scaledObject; // 0x578: the object UpdateTreasureChest scales (its 0x2DC and 0x2E0)
    union {
        struct {
            f32 spawnerIntervalMin; // 0x57C: the two floats the start method copies from scaledObject's 0x2DC
            f32 spawnerIntervalMax; // 0x580
        };
        ParticleRange spawnerInterval;  // 0x57C
    };
    u8 spawnerIntervalPadding[0x590 - 0x584];
    TimePolynomial scalePoly;  // 0x590: 1, 0, 0 at set-up
    u8 scalePolyPadding[0x5A0 - 0x59C];
    UnalignedDword keptBytes; // 0x5A0: kept across the copy method (CopyTreasureChest)
    u8 reserved[0x5B0 - 0x5A8];
};

typedef char check_TreasureChest[sizeof(TreasureChest) == 0x5B0 ? 1 : -1];

#endif
