// SPDX-License-Identifier: CC0-1.0
// The stages of two boss fights: keys of the state walkers their levels give them (StateWalker),
// which the bosses' code steps and tests. The phases follow the fights as the game plays them.
#ifndef BOSS_STAGE_H
#define BOSS_STAGE_H

// Sir Raleigh (RaleighBoss::phase): he bounces after Sly over a ring of six platforms (bouncesLeft);
// when they run out he gives the chase up and stands facing Sly [inference: deflated, open to the
// cane]; each hit (AGENT_STATE_HURT) moves to the next phase.
enum RaleighPhase {
    RALEIGH_PHASE_INTRO = 0x2D7,        // the walker's first key
    RALEIGH_PHASE_1 = 0x2D8,            // every platform raised
    RALEIGH_PHASE_2 = 0x2D9,            // every platform sunk but the one nearest Sly
    RALEIGH_PHASE_3 = 0x2DA,            // each new platform he lands on starts sinking, but not the one his last bounce lands on; landings count his bounces
    RALEIGH_PHASE_4 = 0x2DB,            // every platform sunk but Sly's; the only phase he attacks in (his tongue spin)
    RALEIGH_PHASE_AFTER_LAST_HIT = 0x2DC, // a hurt state in RALEIGH_PHASE_4 moves here
    RALEIGH_PHASE_DEFEATED = 0x2DD,
};

// The keys Sir Raleigh gives each platform's state walker.
enum RaleighPlatformState {
    RALEIGH_PLATFORM_RAISED = 0x2DE,
    RALEIGH_PLATFORM_SUNK = 0x2DF,
    RALEIGH_PLATFORM_SINKING = 0x2E0,   // landed on in RALEIGH_PHASE_3 [inference: it lights up, then sinks]
};

// Muggshot (MuggshotBoss::walker's key): he fights from three places in turn and retreats after
// each fight, which the level's script ends (AdvanceMuggshotBossPhase,
// g_muggshotBossRetreatStages).
enum MuggshotStage {
    MUGGSHOT_STAGE_START = 0x438,       // stays at home; idle while his squad is calm
    MUGGSHOT_STAGE_WAITING = 0x439,     // stays at home (role not shown)
    MUGGSHOT_STAGE_FIGHT_1 = 0x43A,     // fires when he has a clear line to Sly
    MUGGSHOT_STAGE_RETREAT_1 = 0x43B,
    MUGGSHOT_STAGE_FIGHT_2 = 0x43C,     // the same
    MUGGSHOT_STAGE_RETREAT_2 = 0x43D,
    MUGGSHOT_STAGE_FIGHT_3 = 0x43E,     // fires with no line test, aiming higher
    MUGGSHOT_STAGE_DEFEATED = 0x43F,
};

// Mz. Ruby (MzRubyBoss::walker's key): four rounds, each a spell she casts (notes Sly answers
// with the buttons, MzRubyNote) and then a slam that opens her to a hit, between them the
// stages after each hit. The rounds' order and the hits follow the fight's four; which round
// is which spell is [inference]. The code sets the first round apart: in INTRO, CAST_1 and SLAM_1
// her idle loops every two beats, and SLAM_1's slam spans two beats rather than a bar
// (EnterMzRubyBossState) [inference: the first round is the temple's jaws, the next three the
// button rounds].
enum MzRubyStage {
    MZ_RUBY_STAGE_INTRO = 0x4EC,
    MZ_RUBY_STAGE_CAST_1 = 0x4ED,       // she casts notes; she attacks only with a note's clip pending
    MZ_RUBY_STAGE_SLAM_1 = 0x4EE,       // her power meter shown; she attacks only on a beat (MzRubySlamGate)
    MZ_RUBY_STAGE_AFTER_HIT_1 = 0x4EF,
    MZ_RUBY_STAGE_CAST_2 = 0x4F0,
    MZ_RUBY_STAGE_SLAM_2 = 0x4F1,
    MZ_RUBY_STAGE_AFTER_HIT_2 = 0x4F2,
    MZ_RUBY_STAGE_CAST_3 = 0x4F3,
    MZ_RUBY_STAGE_SLAM_3 = 0x4F4,
    MZ_RUBY_STAGE_AFTER_HIT_3 = 0x4F5,
    MZ_RUBY_STAGE_CAST_4 = 0x4F6,
    MZ_RUBY_STAGE_SLAM_4 = 0x4F7,
    MZ_RUBY_STAGE_DEFEATED = 0x4F8,     // only in the music's sections [inference: defeated]
};

// The button a note of Mz. Ruby's asks for (JudgeMzRubyDodgeInput), also the index of her note
// clips and pools and of the dodge collider's targets, states and sounds.
enum MzRubyNote {
    MZ_RUBY_NOTE_SQUARE = 0,
    MZ_RUBY_NOTE_TRIANGLE = 1,
    MZ_RUBY_NOTE_CIRCLE = 2,
    MZ_RUBY_NOTE_CROSS = 3,             // also hands the entry queue back to the player (the jump)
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
