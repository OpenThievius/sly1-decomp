// SPDX-License-Identifier: CC0-1.0
// The pad's vibration patterns (chest_hunt.cpp): the table g_padPatterns, and the 0x20-byte
// player InitPadRecord (pad_input.cpp) reserves for each pad record (PadRecord::patternPlayer),
// which UpdatePadConnection and StartPadRecordPattern drive and the element stack releases
// (ResetElementStack). Written for this project from what the game's code does.
#ifndef PAD_PATTERN_H
#define PAD_PATTERN_H

#include "common.h"

// A step of a pad pattern: the two bytes the actuators get, and how long they keep them.
struct PadStep {
    u8 bytes[2];            // 0x00
    u8 reserved[2];         // 0x02: zero in every pattern
    f32 delay;              // 0x04
};

// A pad pattern (g_padPatterns, 0x104 bytes): count steps, played in a loop.
struct PadPattern {
    s32 count;              // 0x00
    PadStep steps[32];      // 0x04
};

// The pad pattern player's states (PadPatternPlayer::state, SetPadPatternState).
enum PadPatternState {
    PAD_PATTERN_UNCLAIMED = 0,  // no pad yet (RequestPadPattern claims one)
    PAD_PATTERN_IDLE = 1,
    PAD_PATTERN_PLAYING = 2,
    PAD_PATTERN_RELEASING = 3,  // stops the output, then back to idle
    PAD_PATTERN_STOPPING = 4,   // stops the output, then back to unclaimed
};

// The pad pattern player (0x20 bytes, PadRecord::patternPlayer): the pad it drives, its state, the
// pattern and its step, the time left to play and the time left in the step (or before stopping).
struct PadPatternPlayer {
    u8 reserved[0x04];
    s32 port;               // 0x04: PadRecord::port (RequestPadPattern)
    s32 slot;               // 0x08: PadRecord::slot
    s32 state;              // 0x0C: PadPatternState
    PadPattern* pattern;    // 0x10
    s32 step;               // 0x14
    f32 timeLeft;           // 0x18
    f32 stepTime;           // 0x1C
};

typedef char check_PadPattern[sizeof(PadPattern) == 0x104 ? 1 : -1];
typedef char check_PadPatternPlayer[sizeof(PadPatternPlayer) == 0x20 ? 1 : -1];

#endif
