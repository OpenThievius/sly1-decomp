// SPDX-License-Identifier: CC0-1.0
// The parts of the boss fights that are not walker keys (those are in level_ids.h): Mz. Ruby's
// notes, timeline and slam gate, and the jetpack's, Clockwerk's and his head's modes.
#ifndef BOSS_STAGE_H
#define BOSS_STAGE_H
#include "level_ids.h"

// The button a note of Mz. Ruby's asks for (JudgeMzRubyDodgeInput), also the index of her note
// clips and pools and of the dodge collider's targets, states and sounds.
enum MzRubyNote {
    MZ_RUBY_NOTE_SQUARE = 0,
    MZ_RUBY_NOTE_TRIANGLE = 1,
    MZ_RUBY_NOTE_CIRCLE = 2,
    MZ_RUBY_NOTE_CROSS = 3,             // also hands the entry queue back to the player (the jump)
    MZ_RUBY_NOTE_COUNT
};

// TimelineEntry::kind (RunMzRubyTimelineEntry). She plays a phrase (call), then Sly answers it
// (response) [inference: from the fight].
enum MzRubyTimelineEntryKind {
    MZ_RUBY_TIMELINE_NOTE = 0,          // schedules a note (ScheduleMzRubyBossNote)
    MZ_RUBY_TIMELINE_SCRIPT_EVENT = 1,  // triggers script event 0x1B with the entry's value
    MZ_RUBY_TIMELINE_RESPONSE_START = 2, // presses are judged from here; the response glyph shown
    MZ_RUBY_TIMELINE_RESPONSE_END = 3,
    MZ_RUBY_TIMELINE_CALL_START = 4,    // the call glyph shown
    MZ_RUBY_TIMELINE_CALL_END = 5,
};

// MzRubyBoss::slamGate: in a slam stage she attacks only on a beat.
enum MzRubySlamGate {
    MZ_RUBY_SLAM_GATE_CLOSED = 0,
    MZ_RUBY_SLAM_GATE_WAITING = 1,      // waiting for the next beat
    MZ_RUBY_SLAM_GATE_OPEN = 2,
};

// Clockwerk's fight. Sly flies a jetpack: the stick steers it and aims its
// reticle, Square works its state walker [inference: fires its rockets, from the fight's tutorial
// line]. Its modes (SetJetpackMode):
enum JetpackMode {
    JETPACK_MODE_NONE = -1,
    JETPACK_MODE_UNUSED = 1,        // entered by no C: plays its own clip (unusedModeAnim) under the ordinary collider step, open to hits
    JETPACK_MODE_FLY = 2,           // flying: the stick moves the aim reticle; mode 0 is set by no C
    JETPACK_MODE_CHARM_HIT = 3,     // hit with a Lucky Charm: Cross in its window, or the clip's end, recovers
    JETPACK_MODE_FALL = 4,          // hit without one: Sly falls (HIT_KIND_PIT) at the clip's event 0x467
};

// ClockwerkBoss::mode (CLASS_CLOCKWERK_BOSS), set by the level's script (property 0x256). Modes 2
// and 3 both hide the power meter, give up the world's active follower and stop the mode's blend;
// nothing in the code tells them apart, so they have no names.
enum ClockwerkBossMode {
    CLOCKWERK_BOSS_MODE_NONE = -1,
    CLOCKWERK_BOSS_MODE_FLY = 0,    // the flight blend by his velocity along x; the power meter refilled and shown [inference: the chase]
    CLOCKWERK_BOSS_MODE_HOVER = 1,  // the hover blend by his velocity along x and y; the meter refilled and shown [inference]
    CLOCKWERK_BOSS_MODE_COUNT = 4,  // the modes run 0 to 3 (2 and 3 unnamed)
};

// ClockwerkHead::state (ClockwerkHead), the end of the fight: 16 hits (4 segments of 4 on the power
// meter).
enum ClockwerkHeadState {
    CLOCKWERK_HEAD_STATE_NONE = -1, // in g_clockwerkHeadStateRequest only: no request
    CLOCKWERK_HEAD_STATE_IDLE = 0,
    CLOCKWERK_HEAD_STATE_FIGHT = 1, // the power meter shown
    CLOCKWERK_HEAD_STATE_DEFEATED = 2, // the boss beaten (MarkBossBeaten(5)), the game saved, then the ending movie
};

#endif
