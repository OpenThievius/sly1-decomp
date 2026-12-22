// SPDX-License-Identifier: CC0-1.0
// CarmelitaAttackPattern: how Carmelita fires from one of her perches. A perch zone names it; the
// TransformObjects under it are the points she fires at, and it holds her firing settings.
#ifndef CARMELITA_ATTACK_PATTERN_H
#define CARMELITA_ATTACK_PATTERN_H

#include "placed_object.h"

struct TransformObject;     // transform_object.h

// CarmelitaAttackPattern::pickMode (ChooseAttackPatternTarget).
enum AttackPatternPickMode {
    ATTACK_PATTERN_PICK_NEAREST = 0,            // the target point nearest the player
    ATTACK_PATTERN_PICK_RANDOM = 1,             // a target point at random
};

#define ATTACK_PATTERN_TARGET_CAPACITY 16

struct CarmelitaAttackPattern : PlacedObject {
    TransformObject* targetPoints[ATTACK_PATTERN_TARGET_CAPACITY];
    s32 targetPointCount;
    s32 pickMode;           // AttackPatternPickMode
    s32 shotKind;           // the entry of her launch pool she fires, which also picks the clips she fires with
    f32 launchInterval;     // seconds between launches, 2.25 by default
    f32 flightTime;         // seconds a launched shot takes to reach its target, 2 by default
    f32 speedChangeFraction; // the fraction of the flight over which a straight shot's speed changes, 0.8 by default
    f32 endSpeedRatio;      // a straight shot's end speed over its initial speed, 4 by default
    f32 launchAngle;        // the angle of a ballistic launch, 0.5 by default
    f32 launchSpeed;        // the speed a homing shot is launched straight up at, 1000 by default
    f32 dropSpeed;          // the downward speed a homing shot arrives with (SteeredShot::goalVelocity), 2000 by default
    u8 reserved[8];
};

typedef char check_CarmelitaAttackPattern[sizeof(CarmelitaAttackPattern) == 0x340 ? 1 : -1];

#endif
