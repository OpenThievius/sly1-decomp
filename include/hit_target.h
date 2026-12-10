// SPDX-License-Identifier: CC0-1.0
// Class 0x43 (descriptor g_hitTargetClass, 0x5B0 bytes), a direct child of class 0x03: a state
// (0x550) that counts up through eight steps (0x568) as it is hit, then is done at 9. Written
// for this project from what retail's code does (matching/config/us/classes.tsv); one struct.
// Its descriptor has class 0x03's slots (desc03()).
#ifndef HIT_TARGET_H
#define HIT_TARGET_H

#include "collider.h"
#include "effect_spawner.h"
#include "sound_state_object.h"
#include "time_polynomial.h"

struct PairController;  // pair_controller.h

struct HitTarget : Collider {
    s32 state;      // 0x550: -1 at set-up (InitHitTarget); SetHitTargetState sets it
    f32 stateTime;  // 0x554: the time of the last state change
    PairController* controller; // 0x558: told when the state leaves 9 (SetHitTargetState)
    Collider* partner; // 0x55C
    StateGraph* soundGraph; // 0x560: the graph of its sound states (slot 16 starts a walker on it with CreateStateWalker)
    StateWalker* soundWalker; // 0x564: that walker; SetHitTargetState moves it to the sound of each state
    s32 hitLimit;   // 0x568: 8 at set-up: the hits the object takes (ApplyHitTargetHit)
    f32 recoverDelay; // 0x56C: 1.0 at set-up (ChooseHitTargetState)
    f32 hitInterval; // 0x570: 0.2 at set-up (the time between two hits)
    void* notifyRecord; // 0x574: a record set up by slot 10 (FindOrBuildMemberGroup); its first word
                            //        is the object ApplyHitTargetHit sends a message to
    EffectSpawner* scaledObject; // 0x578: the object UpdateHitTarget scales (its 0x2DC and 0x2E0)
    union {
        struct {
            f32 spawnerIntervalMin; // 0x57C: the two floats slot 16 copies from scaledObject's 0x2DC
            f32 spawnerIntervalMax; // 0x580
        };
        ParticleRange spawnerInterval;  // 0x57C
    };
    u8 pad584[0x590 - 0x584];
    TimePolynomial scalePoly;  // 0x590: 1, 0, 0 at set-up
    u8 pad59C[0x5A0 - 0x59C];
    PackedWord8 keptBytes;  // 0x5A0: kept across slot 9 (CopyHitTarget)
    u8 pad5A8[0x5B0 - 0x5A8];
};

typedef char check_HitTarget[sizeof(HitTarget) == 0x5B0 ? 1 : -1];

#endif
