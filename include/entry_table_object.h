// SPDX-License-Identifier: CC0-1.0
// Class 0x64 (descriptor g_entryTableObjectClass, 0x340 bytes), a placed object with a table of up to
// sixteen entries and seven tuning values. Written for this project from what retail's code
// does (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef ENTRY_TABLE_OBJECT_H
#define ENTRY_TABLE_OBJECT_H

#include "placed_object.h"
struct BufferedStream;

// EntryTableObject::pickMode (ChooseEntryTableObject).
enum EntryPickMode {
    ENTRY_PICK_NEAREST = 0,             // the entry nearest the player
    ENTRY_PICK_RANDOM = 1
};

// 0x64: InitEntryTableObject sets the tuning values; LoadEntryTable loads the table (the entries
// GatherObjectsOfClass finds for the object, at most 0x10 of them) after the common load.
struct EntryTableObject : PlacedObject {
    u8 entries[0x310 - 0x2D0]; // 0x2D0: sixteen 32-bit entries
    s32 entryCount;         // 0x310: how many were found (at most 0x10)
    s32 pickMode;           // 0x314: an EntryPickMode: the entry nearest to the active collider, or a random one (ChooseEntryTableObject)
    s32 followerMode;       // 0x318: 0, 1 or other: which state the follower goes to (SetTargetFollowerMode); also the
                            // launch pool's entry a target follower picks (SetFollowedObject)
    // The launch tuning a target follower that follows it reads (LaunchPoolItemAtTarget):
    f32 launchInterval;     // 0x31C: 2.25, the delay before the next launch
    f32 flightTime;         // 0x320: 2, how long a launched item takes to reach the target
    f32 speedChangeFraction; // 0x324: 0.8, the fraction of the flight over which a glider's speed changes
    f32 endSpeedRatio;      // 0x328: 4, a glider's end speed over its initial speed
    f32 launchAngle;        // 0x32C: 0.5, the angle of a ballistic launch
    f32 launchSpeed;        // 0x330: 1000, the speed along Z a timed shot (class 0x3E) is launched at
    f32 dropSpeed;          // 0x334: 2000, the speed down Z a timed shot keeps (its v700) [inference: the name]
    u8 pad338[0x340 - 0x338];
};

typedef char check_EntryTableObject[sizeof(EntryTableObject) == 0x340 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitEntryTableObject(EntryTableObject* self);                       // class 0x64's init method
void LoadEntryTable(EntryTableObject* self, BufferedStream* stream);     // class 0x64's load method
void StartEntryTableObject(EntryTableObject* self);                      // class 0x64's start method

#endif
