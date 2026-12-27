// SPDX-License-Identifier: CC0-1.0
// The pad's vibration patterns (pad_pattern.cpp): the table g_padPatterns and the player each pad has
// (PadRecord::patternPlayer).
#ifndef PAD_PATTERN_H
#define PAD_PATTERN_H

#include "common.h"

// A step of a pattern: what the pad's two motors do, and for how long in seconds.
struct PadStep {
    u8 motors[2];           // the small motor on (1) or off, the large one's strength
    f32 duration;
};

#define PAD_PATTERN_STEP_CAPACITY 32

// A pattern: count steps, played in a loop.
struct PadPattern {
    s32 count;
    PadStep steps[PAD_PATTERN_STEP_CAPACITY];
};

// The patterns the code plays itself, by their index in g_padPatterns (StartPadRecordPattern). The levels' animations
// and scripts name any of them by number.
enum PadPatternIndex {
    PAD_PATTERN_INDEX_REPEATER_HIT = 2,     // Sly strikes a signal repeater
    PAD_PATTERN_INDEX_DART_STUCK = 4,       // a dart sticks in the barrel Sly is in
    PAD_PATTERN_INDEX_BREAKABLE_HIT = 9,    // Sly strikes a breakable
};

// PadPatternPlayer::state.
enum PadPatternState {
    PAD_PATTERN_NONE = -1,      // for a moment in StartPadPattern, so that a pattern being played starts over
    PAD_PATTERN_UNCLAIMED = 0,  // no pad yet (ClaimPadPatternPlayer gives it one)
    PAD_PATTERN_IDLE = 1,
    PAD_PATTERN_PLAYING = 2,
    PAD_PATTERN_RELEASING = 3,  // holds the motors off for a moment, then idle
    PAD_PATTERN_STOPPING = 4,   // the same, then unclaimed; never set
};

struct PadPatternPlayer {
    u8 reserved[4];
    s32 port;               // the pad's port and slot
    s32 slot;
    s32 state;              // a PadPatternState
    PadPattern* pattern;
    s32 step;
    f32 timeLeft;           // until the pattern stops
    f32 stepTime;           // the time left in the step, or of holding the motors off
};

typedef char check_PadPattern[sizeof(PadPattern) == 0x104 ? 1 : -1];
typedef char check_PadPatternPlayer[sizeof(PadPatternPlayer) == 0x20 ? 1 : -1];

#endif
