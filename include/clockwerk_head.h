// SPDX-License-Identifier: CC0-1.0
// Class 0x4B (descriptor D_00220828, 0x570 bytes), Clockwerk's head at the end of the fight: 16
// hits on its power meter (4 segments of 4), then the boss is beaten (MarkBossBeaten(5)) and the
// ending movie plays (ClockwerkHeadState, boss_stage.h). Written for this project from what retail's code does (config/us/classes.tsv;
// src/main/clockwerk_boss.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef CLOCKWERK_HEAD_H
#define CLOCKWERK_HEAD_H

#include "collider.h"

// The record at ClockwerkHead::record, which func_0017B648 (slot 17) lets go of when its field at 0x18
// has run to zero.
struct ClockwerkHeadRecord {
    u8 pad00[0x18];
    f32 remaining;
};

struct ClockwerkHead : Collider {
    s32 state;              // 0x550: its ClockwerkHeadState (SetClockwerkHeadState)
    f32 startTime;          // 0x554: the clock when the state was set; the ending movie starts 3 s into DEFEATED
    s32 hitsLeft;           // 0x558: 16 at set-up (InitClockwerkHead); each hit counts it down
    void* hitAnimation;     // 0x55C: the animations a hit plays, set by the level's script (as the Panda King's)
    void* altHitAnimation;  // 0x560
    void* thirdHitAnimation; // 0x564
    ClockwerkHeadRecord* record;      // 0x568: func_0017B7A8 passes its address
    u8 pad56C[0x570 - 0x56C];
};

typedef char check_ClockwerkHead[sizeof(ClockwerkHead) == 0x570 ? 1 : -1];

#endif
