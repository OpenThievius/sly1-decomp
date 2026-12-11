// SPDX-License-Identifier: CC0-1.0
// Class 0x65 (descriptor g_stepSequenceClass, 0x340 bytes), a placed object (under 0x02) that plays
// a scripted scene as a list of steps (docs/DISC.md, "Events"): the Binocucom conversations, the
// framed captions and the in-engine cutscenes (its mode). LoadStepSequence loads the common block,
// then the step list (ReadSequenceSteps reads the count and the steps into 0x2DC and 0x2E0); the
// mode and the other settings come from its properties at load. TriggerStepSequence triggers it;
// a state machine (UpdateStepSequence, every frame) takes it from waiting to running, where
// RunStepSequence starts each step (StartSequenceStep) once the previous one's waits are over
// (TestStepWaitConditions), and on to closing and idle. Pre-rendered movies are not played here: a
// STEP_MOVIE step only queues one, which the main loop plays (PlayQueuedMovies).
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Its methods also use the base classes' fields (include/base_object.h, include/placed_object.h): the id at
// 0x08 and the flags word at 0x2C8.
#ifndef STEP_SEQUENCE_H
#define STEP_SEQUENCE_H

#include "placed_object.h"

struct StepSequence;
struct AnimationPlayer;  // an animation's player (attachment.h)
struct IdLinkedObject;   // id_linked_object.h

// A StepSequence's states (StepSequence::state; SetStepSequenceState undoes and sets them up).
enum {
    SEQUENCE_STATE_IDLE = 0,        // waiting to be triggered (startPending starts it)
    SEQUENCE_STATE_WAITING = 1,     // triggered, waiting until no other sequence shows its text; holds Sly's control unless in SEQUENCE_MODE_FRAMED_CAPTION
    SEQUENCE_STATE_STOPPED = 2,     // put back when the Binocucom screen is reset (no set-up of its own)
    SEQUENCE_STATE_RUNNING = 3,     // running its steps (from StartBinocucomScreen)
    SEQUENCE_STATE_CLOSING = 4,     // its screen popped (EndBinocucomScreen): the portrait arcs close; idle once both are hidden
    SEQUENCE_STATE_REPLAY_OFFERED = 5, // triggered again once played: the replay prompt (g_replayPromptElement) offers it, L1 replays it
    SEQUENCE_STATE_REPLAY_HIDDEN = 6,  // the same while Sly cannot start it now, the prompt hidden
};

// A StepSequence's modes (StepSequence::mode, set at load by the script properties
// SetScriptStepSequenceFramedCaptionMode and SetScriptStepSequenceCutsceneMode): how its text is
// shown (StartBinocucomScreen's Binocucom state) and what it takes from the game.
enum {
    SEQUENCE_MODE_CONVERSATION = 0, // a Binocucom conversation: Sly raises the Binocucom (ReceivePlayerNode) and the screen shows
                                    // the view (BINOCUCOM_STATE_CONVERSATION); the target camera looks at each line's subject from cameraAnchorId
    SEQUENCE_MODE_FRAMED_CAPTION = 1, // a framed caption shown at once (BINOCUCOM_STATE_FRAMED_CAPTION); Sly keeps his control while it waits
    SEQUENCE_MODE_CUTSCENE = 2,     // an in-engine cutscene (BINOCUCOM_STATE_CUTSCENE_CAPTION): pushes the target camera in its close-up mode,
                                    // holds the scene pad flag (AcquirePadSelectFlag) and may dip the volume; played once, never offered again
};

// A step (0x28 bytes): ReadSequenceSteps reads `type` and then, by type, the words after it
// (0 and 7: an optional block at +4; 1, 2: two shorts; 3: two floats, two bytes, a string at
// +0x14 and four shorts; 4: a short). SkipRemainingSteps plays them; TestStepWaitConditions looks ahead.
struct SequenceStep {
    s32 type;               // 0x00: SequenceStepType
    s32 arg1;               // 0x04: by type: a key record or movie, a speaker id, a zoom percent, an event payload
    s32 arg2;               // 0x08: by type: a partner id, a duration
    s32 waitsForKey;        // 0x0C: a line: nonzero waits for waitKey
    s32 waitKey;            // 0x10
    s8* text;               // 0x14: a line's caption
    s32 speakerId;          // 0x18
    s32 animationId;        // 0x1C
    s32 subjectId;          // 0x20
    s32 anchorId;           // 0x24
};

typedef char check_SequenceStep[sizeof(SequenceStep) == 0x28 ? 1 : -1];

struct StepSequence : PlacedObject {
    s32 mode;               // 0x2D0: a SEQUENCE_MODE_ value
    s32 state;              // 0x2D4: the state machine's state (0 to 6)
    f32 stateTime;          // 0x2D8: when the state was entered
    s32 stepCount;          // 0x2DC: number of steps (written by ReadSequenceSteps)
    SequenceStep* steps;    // 0x2E0: the steps (written by ReadSequenceSteps)
    s32 stepIndex;          // 0x2E4: the step being played
    s32 waitFlags;          // 0x2E8: the conditions a step still waits for
    s32 waitKey;            // 0x2EC: which button or condition the key wait is for
    IdLinkedObject* leftSpeaker; // 0x2F0: the caption speaker of the left arc (g_leftArcElement's target; a type 1 message)
    IdLinkedObject* rightSpeaker; // 0x2F4: that of the right arc (g_rightArcElement's; a type 2 message)
    AnimationPlayer* animationPlayer; // 0x2F8: the player StopAnimationPlayer ends (StartSequenceStep reads its animation);
                            // cleared when message 6 brings it back (HandleStepSequenceNotification)
    f32 waitDeadline;       // 0x2FC: the time the timer wait ends
    s32 cameraAnchorId;     // 0x300: -1 at load; else the id of the object the target camera controller is anchored to (SetStepSequenceState, StartSequenceStep)
    s32* playedSlot;        // 0x304: the word that records the sequence as played: the level record's played flag for
                            // playedSlotIndex (GetSequencePlayedSlot), else ownPlayedSlot; set to 1 when it stops running
                            // (SetStepSequenceState); read to allow the skip (ControlPlayer, HandleStepSequenceSkipButtons) and to
                            // offer a replay instead of playing (TriggerStepSequence)
    s32 ownPlayedSlot;      // 0x308: the word used when the level has no slot (StartStepSequence)
    s32 playedSlotIndex;    // 0x30C: -1 at load (a property may set it); then the sequence's own id (StartStepSequence)
    s32 extraPlayedSlotCount; // 0x310: the entries of extraPlayedSlots
    s32* extraPlayedSlots[4]; // 0x314: other levels' played flags (AddStepSequencePlayedSlot); any set counts it as played (TriggerStepSequence)
    s32 startPending;       // 0x324: a property: start as soon as Sly allows it and no fade runs (UpdateStepSequence)
    s32 interruptBlocked;   // 0x328: a property: another triggered sequence does not skip this one while it runs (UpdateStepSequence)
    s32 buttonSkipBlocked;  // 0x32C: a property: L1/R1 does not skip it (HandleStepSequenceSkipButtons, ControlPlayer)
    s32 dimsVolume;         // 0x330: a property: a cutscene lowers volume row SEQUENCE_DIMMED_VOLUME_ROW while it runs
    u8 pad334[0x340 - 0x334];
};

typedef char check_StepSequence[sizeof(StepSequence) == 0x340 ? 1 : -1];

// A label at g_binocucomScreen's sequence word (+0x324, BinocucomScreen::sequence): the sequence whose
// text the Binocucom screen shows, or none (ShowStepSequenceText sets it, leaving SEQUENCE_STATE_CLOSING
// clears it). One sequence shows at a time.
extern StepSequence* g_activeStepSequence;
// A label at g_replayPromptElement's owner (+0x260, ReplayPromptElement::owner): the played sequence the
// replay prompt offers (SEQUENCE_STATE_REPLAY_OFFERED), or none; L1 sets it waiting (ControlPlayer; L1 or R1
// for the other controlled objects, HandleStepSequenceSkipButtons). No C defines it.
extern StepSequence* g_replayPromptSequence;

void InitStepSequence(StepSequence* self);                          // 0x65 slot 0
void LoadStepSequence(StepSequence* self, void* arg);               // 0x65 slot 10
void HandleStepSequenceNotification(StepSequence* self, s32 mode, void* value); // 0x65 slot 13
void StartStepSequence(StepSequence* self);                         // 0x65 slot 16
void UpdateStepSequence(StepSequence* self, f32 dt);                // 0x65 slot 17

#endif
