// SPDX-License-Identifier: CC0-1.0
// The modes and entry kinds of the boss fights with Mz. Ruby and Clockwerk. The stages their state
// walkers go through are in level_data_ids.h.
#ifndef BOSS_STAGE_H
#define BOSS_STAGE_H
#include "level_data_ids.h"

// The notes Mz. Ruby casts, each named for the button that answers it.
enum MzRubyNote {
    MZ_RUBY_NOTE_SQUARE = 0,            // Sly dodges right
    MZ_RUBY_NOTE_TRIANGLE = 1,          // ducks
    MZ_RUBY_NOTE_CIRCLE = 2,            // dodges left
    MZ_RUBY_NOTE_CROSS = 3,             // jumps, off his mount or to the next spire
    MZ_RUBY_NOTE_COUNT
};

// MzRubyTimelineEntry::kind. She casts a phrase of notes (the call), then Sly answers it (the
// response).
enum MzRubyTimelineEntryKind {
    MZ_RUBY_TIMELINE_NOTE = 0,
    MZ_RUBY_TIMELINE_SCRIPT_EVENT = 1,  // tells the level's script (SCRIPT_EVENT_TIMELINE_ENTRY)
    MZ_RUBY_TIMELINE_RESPONSE_START = 2,
    MZ_RUBY_TIMELINE_RESPONSE_END = 3,
    MZ_RUBY_TIMELINE_CALL_START = 4,
    MZ_RUBY_TIMELINE_CALL_END = 5,
};

// MzRubyBoss::slamGate: her tail slams fall on the beat.
enum MzRubySlamGate {
    MZ_RUBY_SLAM_GATE_CLOSED = 0,
    MZ_RUBY_SLAM_GATE_WAITING = 1,      // for the next beat
    MZ_RUBY_SLAM_GATE_OPEN = 2,
};

// Jetpack::mode (SetJetpackMode).
enum JetpackMode {
    JETPACK_MODE_NONE = -1,             // before the first mode
    JETPACK_MODE_IDLE = 0,              // unused: takes no hits
    JETPACK_MODE_UNUSED = 1,
    JETPACK_MODE_FLY = 2,
    JETPACK_MODE_CHARM_HIT = 3,         // knocked down, saved by a lucky charm
    JETPACK_MODE_FALL = 4,              // hit without one: Sly falls off
};

// ClockwerkBoss::mode, set by the level's script (SetClockwerkBossMode).
enum ClockwerkBossMode {
    CLOCKWERK_BOSS_MODE_NONE = -1,      // before the first mode
    CLOCKWERK_BOSS_MODE_FLY = 0,        // the chase: he flies ahead of Sly
    CLOCKWERK_BOSS_MODE_HOVER = 1,      // the second part: he hovers and turns on Sly
    CLOCKWERK_BOSS_MODE_UNUSED = 2,
    CLOCKWERK_BOSS_MODE_DOWN = 3,       // brought down: Sly goes for his head on foot
};

// ClockwerkHead::state (SetClockwerkHeadState).
enum ClockwerkHeadState {
    CLOCKWERK_HEAD_STATE_NONE = -1,     // g_clockwerkHeadStateRequest: no request
    CLOCKWERK_HEAD_STATE_IDLE = 0,
    CLOCKWERK_HEAD_STATE_FIGHT = 1,
    CLOCKWERK_HEAD_STATE_DEFEATED = 2,  // the ending follows
};

#endif
