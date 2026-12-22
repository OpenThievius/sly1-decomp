// SPDX-License-Identifier: CC0-1.0
// How Carmelita fires from a perch (CarmelitaAttackPattern): the shot she uses and its flight, and the
// points about Sly's way she fires at.
#ifndef CARMELITA_ATTACK_PATTERN_H
#define CARMELITA_ATTACK_PATTERN_H

#include "placed_object.h"

struct TransformObject;     // transform_object.h

// CarmelitaAttackPattern::pickMode.
enum AttackPatternPickMode {
    ATTACK_PATTERN_PICK_NEAREST = 0,    // the target nearest Sly
    ATTACK_PATTERN_PICK_RANDOM = 1
};

// CarmelitaAttackPattern::shotKind: the entry of her pool.
enum CarmelitaShotKind {
    CARMELITA_SHOT_STRAIGHT = 0,        // speeds up on its way (CLASS_STRAIGHT_SHOT)
    CARMELITA_SHOT_LOBBED = 1,          // falls in an arc and explodes
    CARMELITA_SHOT_HOMING = 2           // rises, then drops on its target (CLASS_HOMING_SHOT)
};

#define ATTACK_PATTERN_TARGET_CAPACITY 16

struct CarmelitaAttackPattern : PlacedObject {
    TransformObject* targets[ATTACK_PATTERN_TARGET_CAPACITY];
    s32 targetCount;
    s32 pickMode;           // AttackPatternPickMode
    s32 shotKind;           // CarmelitaShotKind
    f32 shotInterval;       // the time between shots
    f32 flightTime;         // how long every shot takes to its target
    f32 speedChangeFraction; // a straight shot: the share of its flight in which its speed changes
    f32 endSpeedRatio;      // and its last speed over its first
    f32 launchAngle;        // the angle a lobbed shot rises at
    f32 riseSpeed;          // the speed a homing shot rises at
    f32 dropSpeed;          // and drops on its target at
    u8 reserved[8];
};

typedef char check_CarmelitaAttackPattern[sizeof(CarmelitaAttackPattern) == 0x340 ? 1 : -1];

#endif
