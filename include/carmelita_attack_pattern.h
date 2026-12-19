// SPDX-License-Identifier: CC0-1.0
// CarmelitaAttackPattern (descriptor g_carmelitaAttackPatternClass, 0x340 bytes), the Carmelita
// attack pattern: a placed object a Carmelita perch zone names, giving Carmelita on that zone's
// perch the points she fires at (up to sixteen target points, TransformObject objects under it) and
// her firing settings: launch interval, flight time, the straight shot's speed change and end-speed
// ratio, the ballistic angle and the homing shot's up and drop speeds. Only Carmelita reads it; its
// start method takes it out of its parent.
//
// Its fields follow PlacedObject's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef CARMELITA_ATTACK_PATTERN_H
#define CARMELITA_ATTACK_PATTERN_H

#include "placed_object.h"
struct BufferedStream;
struct TransformObject;   // transform_object.h

// CarmelitaAttackPattern::pickMode (ChooseAttackPatternTarget).
enum EntryPickMode {
    ENTRY_PICK_NEAREST = 0,             // the target point nearest the player
    ENTRY_PICK_RANDOM = 1               // a target point at random
};

#define ATTACK_PATTERN_ENTRY_CAPACITY 16    // CarmelitaAttackPattern::entries: its target points

// InitCarmelitaAttackPattern sets the firing settings; LoadEntryTable gathers the target points
// (the TransformObject objects under it, at most 0x10 of them) after the common load.
struct CarmelitaAttackPattern : PlacedObject {
    TransformObject* entries[ATTACK_PATTERN_ENTRY_CAPACITY]; // its target points
    s32 entryCount;         // how many were found (at most 0x10)
    s32 pickMode;           // an EntryPickMode: the target point nearest to the active collider, or a random one (ChooseAttackPatternTarget)
    s32 followerMode;       // 0, 1 or other: which clips Carmelita plays to fire (SetCarmelitaMode); also the
                            // launch pool's entry she fires (SetFollowedObject)
    // The firing settings Carmelita on its zone's perch reads (LaunchPoolItemAtTarget):
    f32 launchInterval;     // 2.25, the delay after a launch before the next
    f32 flightTime;         // 2, how long a launched shot takes to reach its target
    f32 speedChangeFraction; // 0.8, the fraction of the flight over which a straight shot's speed changes
    f32 endSpeedRatio;      // 4, a straight shot's end speed over its initial speed
    f32 launchAngle;        // 0.5, the angle of a ballistic launch (a shot of another class)
    f32 launchSpeed;        // 1000, the speed straight up (along Z) a homing shot is launched at
    f32 dropSpeed;          // 2000, the magnitude of the downward goal velocity a homing shot arrives with (SteeredShot::goalVelocity)
    u8 reserved[8];
};

typedef char check_CarmelitaAttackPattern[sizeof(CarmelitaAttackPattern) == 0x340 ? 1 : -1];

#endif
