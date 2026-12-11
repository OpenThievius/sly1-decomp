// SPDX-License-Identifier: CC0-1.0
// Class 0x4B (descriptor g_clockwerkHeadClass, 0x570 bytes), Clockwerk's head at the end of the fight: 16
// hits on its power meter (4 segments of 4), then the boss is beaten (MarkBossBeaten(5)) and the
// ending movie plays (ClockwerkHeadState, boss_stage.h). Written for this project from what retail's code does (matching/config/us/classes.tsv;
// src/game/clockwerk_boss.cpp).
//
// Its fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef CLOCKWERK_HEAD_H
#define CLOCKWERK_HEAD_H

#include "collider.h"

struct AnimationPlayer;

struct ClockwerkHead : Collider {
    s32 state;              // 0x550: its ClockwerkHeadState (SetClockwerkHeadState)
    f32 startTime;          // 0x554: the clock when the state was set; the ending movie starts 3 s into DEFEATED
    s32 hitsLeft;           // 0x558: 16 at set-up (InitClockwerkHead), a script property (0x2CE) the level may load or set; each damaging hit counts it down, and at 0 he is defeated
    Animation* hitAnimation; // 0x55C: the animations a hit plays, set by the level's script (as the Panda King's)
    Animation* altHitAnimation; // 0x560
    Animation* thirdHitAnimation; // 0x564
    AnimationPlayer* hitPlayer; // 0x568: the player of the hit animation, stopped once its speed has run to 0 (UpdateClockwerkHead)
    u8 pad56C[0x570 - 0x56C];
};

typedef char check_ClockwerkHead[sizeof(ClockwerkHead) == 0x570 ? 1 : -1];

#endif
