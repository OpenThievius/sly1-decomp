// SPDX-License-Identifier: CC0-1.0
// Class 0x64 (descriptor g_carmelitaAttackPatternClass, 0x340 bytes), the Carmelita attack pattern: a
// placed object a Carmelita perch zone (class 0x2A) names, giving the Carmelita chaser (class 0x47) on
// that zone's perch the points she fires at (up to sixteen target points, class 0x73 objects under it)
// and her firing settings: launch interval, flight time, the straight shot's speed change and end-speed
// ratio, the ballistic angle and the homing shot's up and drop speeds. Only the Carmelita chaser reads
// it; its start method takes it out of its parent. Written for this project from what the game's code
// does.
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef CARMELITA_ATTACK_PATTERN_H
#define CARMELITA_ATTACK_PATTERN_H

#include "placed_object.h"
struct BufferedStream;

// CarmelitaAttackPattern::pickMode (ChooseAttackPatternTarget).
enum EntryPickMode {
    ENTRY_PICK_NEAREST = 0,             // the target point nearest the player
    ENTRY_PICK_RANDOM = 1               // a target point at random
};

// InitCarmelitaAttackPattern sets the firing settings; LoadEntryTable gathers the target points (the
// class 0x73 objects under it, at most 0x10 of them) after the common load.
struct CarmelitaAttackPattern : PlacedObject {
    u8 entries[0x310 - 0x2D0]; // 0x2D0: up to sixteen pointers to its target points (class 0x73)
    s32 entryCount;         // 0x310: how many were found (at most 0x10)
    s32 pickMode;           // 0x314: an EntryPickMode: the target point nearest to the active collider, or a random one (ChooseAttackPatternTarget)
    s32 followerMode;       // 0x318: 0, 1 or other: which clips the Carmelita chaser plays to fire (SetCarmelitaChaserMode); also the
                            // launch pool's entry she fires (SetFollowedObject)
    // The firing settings a Carmelita chaser on its zone's perch reads (LaunchPoolItemAtTarget):
    f32 launchInterval;     // 0x31C: 2.25, the delay after a launch before the next
    f32 flightTime;         // 0x320: 2, how long a launched shot takes to reach its target
    f32 speedChangeFraction; // 0x324: 0.8, the fraction of the flight over which a straight shot's (class 0x3D) speed changes
    f32 endSpeedRatio;      // 0x328: 4, a straight shot's end speed over its initial speed
    f32 launchAngle;        // 0x32C: 0.5, the angle of a ballistic launch (a shot of another class)
    f32 launchSpeed;        // 0x330: 1000, the speed straight up (along Z) a homing shot (class 0x3E) is launched at
    f32 dropSpeed;          // 0x334: 2000, the magnitude of the downward goal velocity a homing shot arrives with (SteeredShot::goalVelocity)
    u8 pad338[0x340 - 0x338];
};

typedef char check_CarmelitaAttackPattern[sizeof(CarmelitaAttackPattern) == 0x340 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void InitCarmelitaAttackPattern(CarmelitaAttackPattern* self);                       // class 0x64's init method
void LoadEntryTable(CarmelitaAttackPattern* self, BufferedStream* stream);     // class 0x64's load method
void StartCarmelitaAttackPattern(CarmelitaAttackPattern* self);                      // class 0x64's start method

#endif
