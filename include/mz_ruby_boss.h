// SPDX-License-Identifier: CC0-1.0
// Mz. Ruby, the boss of Vicious Voodoo, and the dodge collider that judges Sly's answers to her notes
// (mz_ruby_boss.cpp). Her timelines are in mz_ruby_timeline.h.
#ifndef MZ_RUBY_BOSS_H
#define MZ_RUBY_BOSS_H

#include "agent.h"

struct Animation;          // animation.h
struct MzRubyDodgeCollider;
struct MzRubyTimeline;     // mz_ruby_timeline.h
struct ObjectPool;         // object_pool.h
struct PlayerCommandQueue; // player_command_queue.h
struct RingAnchor;         // ring_params.h
struct StateGraph;         // state_graph.h
struct StateWalker;        // state_walker.h
struct TransformObject;    // transform_object.h

// The notes Mz. Ruby casts, each named for the button that answers it.
enum MzRubyNote {
    MZ_RUBY_NOTE_SQUARE = 0,            // Sly dodges right
    MZ_RUBY_NOTE_TRIANGLE = 1,          // ducks
    MZ_RUBY_NOTE_CIRCLE = 2,            // dodges left
    MZ_RUBY_NOTE_CROSS = 3,             // jumps, off his mount or to the next spire
    MZ_RUBY_NOTE_COUNT
};

// MzRubyBoss::slamGate: her tail slams fall on the beat.
enum MzRubySlamGate {
    MZ_RUBY_SLAM_GATE_CLOSED = 0,
    MZ_RUBY_SLAM_GATE_WAITING = 1,      // for the next beat
    MZ_RUBY_SLAM_GATE_OPEN = 2,
};

// A clip that Mz. Ruby's clock keeps on the beat.
struct BeatSyncedPlayer {
    AnimationPlayer* player;
    s32 beats;              // how many beats one loop of its clip lasts
};

// Mz. Ruby, the boss of Vicious Voodoo. Her fight is set to music: a beat clock runs with it, and her
// timelines (mz_ruby_timeline.h) lay out on its beats the notes she casts at Sly, who dodges each with
// its button. Each round of notes ends in a stage where she slams her tail down and can be hit
// (MZ_RUBY_STAGE_KEY_*, level_data_ids.h).
struct MzRubyBoss : Agent {
    Animation* noteClips[MZ_RUBY_NOTE_COUNT]; // she casts each note with, by MzRubyNote
    Animation* castClip;    // that of the note due, until she casts it
    ObjectPool* notePools[MZ_RUBY_NOTE_COUNT]; // the projectiles of each note, by MzRubyNote
    MzRubyTimeline* pendingTimeline; // starts with the next section of the music
    MzRubyTimeline* timeline; // the timeline that runs
    MzRubyDodgeCollider* dodgeCollider;
    s32 castNote;           // the MzRubyNote she casts
    f32 castTime;           // when it was due
    BaseObject* standPoint; // the place the level's script gives her to stand at
    s32 callShown;          // unused
    StateGraph* walkerGraph;
    StateWalker* walker;    // the stage of the fight
    u8 reserved1[4];
    s32 tempo;              // in beats a minute
    s32 responseDelayBeats; // from a note cast to its answer
    f32 responseDelaySeconds;
    s32 syncedPlayerCount;
    BeatSyncedPlayer* syncedPlayers; // the clips kept on the beat
    s32 bar;                // the bars since the music's section began
    s32 beat;               // the beats since then
    s32 beatInBar;          // 0 to 3
    f32 barPosition;        // the time in the bar, in beats
    f32 lastBeatTime;
    f32 nextBeatTime;
    f32 beatLength;         // in seconds
    f32 pendingBeatLength;  // that of the tempo set, taken at the next bar
    u8 reserved2[4];
    s32 slamGate;           // MzRubySlamGate
    s32 ringAnchorCount;
    RingAnchor* ringAnchors; // the parts of her the burn ring goes around
};

// A note that Sly must answer (MzRubyDodgeCollider::entries).
struct MzRubyExpectedPress {
    s32 note;               // MzRubyNote
    f32 beat;               // when, in beats since her music's section began
};

// The dodge collider that Mz. Ruby's fight puts in Sly's place while he rides and answers her notes:
// it judges each press against the beat and plays the dodge (JudgeMzRubyDodgeInput).
#define MZ_RUBY_EXPECTED_PRESS_CAPACITY 8
struct MzRubyDodgeCollider : Controllable {
    StateGraph* walkerGraph;
    StateWalker* walker;    // plays the dodges (MZ_RUBY_DODGE_KEY_*)
    TransformObject* noteTargets[MZ_RUBY_NOTE_COUNT]; // where each note flies to, by MzRubyNote
    PlayerCommandQueue* commandQueue; // what Sly does after the jump of a Cross note
    s32 nextEntry;          // the press expected next
    s32 entryCount;
    MzRubyExpectedPress entries[MZ_RUBY_EXPECTED_PRESS_CAPACITY];
    f32 pressBeat;          // when Sly last pressed in time, in beats
    s32 pressedNote;        // the MzRubyNote he pressed
    TransformObject* frameAnchor; // where Sly is held: on Chumley's back, or on a spire
    s32 judging;            // set while Sly may answer
    f32 timingWindowBeats;  // the width of the window around a note's beat
    s32 charmSpent;         // set once a lucky charm has taken a note, until the answer ends
    MzRubyBoss* boss;
};

typedef char check_MzRubyBoss[sizeof(MzRubyBoss) == 0xCA0 ? 1 : -1];
typedef char check_MzRubyDodgeCollider[sizeof(MzRubyDodgeCollider) == 0x690 ? 1 : -1];

#endif
