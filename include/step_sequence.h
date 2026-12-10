// SPDX-License-Identifier: CC0-1.0
// Class 0x65 (descriptor g_stepSequenceClass, 0x340 bytes), a placed object (under 0x02) that runs a
// list of steps (docs/DISC.md, "Events"): LoadStepSequence loads the common block, then the step
// list (ReadSequenceSteps reads the count and the steps into 0x2DC and 0x2E0). A small state
// machine (UpdateStepSequence, every frame) moves it between idle, waiting, playing and finished.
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
    SEQUENCE_STATE_WAITING = 1,     // triggered, waiting to show its text; holds Sly's control unless in SEQUENCE_MODE_FREE
    SEQUENCE_STATE_STOPPED = 2,     // put back when the Binocucom screen is reset (no set-up of its own)
    SEQUENCE_STATE_RUNNING = 3,     // running its steps, its voice playing
    SEQUENCE_STATE_CLOSING = 4,     // closing its caption, which turns the Binocucom screen off
    SEQUENCE_STATE_HINT_SHOWN = 5,  // triggered again once played: its hint glyph shown while Sly may start it
    SEQUENCE_STATE_HINT_HIDDEN = 6, // the same with the glyph hidden (Sly may not start it now)
};

// A StepSequence's modes (StepSequence::mode).
enum {
    SEQUENCE_MODE_NORMAL = 0,       // runs with the target camera, anchored on cameraAnchorId
    SEQUENCE_MODE_FREE = 1,         // does not hold Sly's control while waiting (SetStepSequenceModeOne)
    SEQUENCE_MODE_BINOCUCOM = 2,    // its own camera controller, the pad's select flag and a volume dip [inference: a Binocucom sequence]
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
    s32 mode;               // 0x2D0: 1 and 2 are set by SetStepSequenceModeOne and SetStepSequenceCameraMode
    s32 state;              // 0x2D4: the state machine's state (0 to 6)
    f32 stateTime;          // 0x2D8: when the state was entered
    s32 stepCount;          // 0x2DC: number of steps (written by ReadSequenceSteps)
    SequenceStep* steps;    // 0x2E0: the steps (written by ReadSequenceSteps)
    s32 stepIndex;          // 0x2E4: the step being played
    s32 waitFlags;          // 0x2E8: the conditions a step still waits for
    s32 waitKey;            // 0x2EC: which button or condition the key wait is for
    IdLinkedObject* leftSpeaker; // 0x2F0: the caption speaker of the left arc (g_leftArcElement's target; a type 1 message)
    IdLinkedObject* rightSpeaker; // 0x2F4: that of the right arc (g_rightArcElement's; a type 2 message)
    AnimationPlayer* animationPlayer; // 0x2F8: the player StopAnimationPlayer ends (HandleStepSequenceMessage reads its animation);
                            // cleared when message 6 brings it back (HandleStepSequenceNotification)
    f32 waitDeadline;       // 0x2FC: the time the timer wait ends
    s32 cameraAnchorId;     // 0x300: -1 at load; else the id of the object the target camera controller is anchored to (SetStepSequenceState, HandleStepSequenceMessage)
    s32* playedSlot;        // 0x304: the word that records the sequence as played: the level's indexed target slot
                            // playedSlotIndex (GetIndexedTargetSlot), else ownPlayedSlot; set to 1 when it plays
                            // (SetStepSequenceState), read to allow the skip (ControlPlayer, ChooseStepSequenceState)
    s32 ownPlayedSlot;      // 0x308: the word used when the level has no slot (StartStepSequence)
    s32 playedSlotIndex;    // 0x30C: -1 at load; then the sequence's own id (StartStepSequence)
    s32 extraTargetCount;   // 0x310: the entries of extraTargets
    s32* extraTargets[4];   // 0x314: up to four extra target slots
    s32 startPending;       // 0x324: set when the sequence should start as soon as it can
    s32 otherSkipBlocked;   // 0x328
    s32 buttonSkipBlocked;  // 0x32C
    s32 dimsVolume;         // 0x330
    u8 pad334[0x340 - 0x334];
};

typedef char check_StepSequence[sizeof(StepSequence) == 0x340 ? 1 : -1];

// An object of class 0x65 or none: SkipRemainingSteps and HandleStepSequenceSkipButtons read its fields.
extern StepSequence* g_activeStepSequence;
// The step sequence a button press moves to state 1, or none (ControlPlayer, HandleStepSequenceSkipButtons);
// no C defines it.
extern StepSequence* g_playerStepSequence;

void InitStepSequence(StepSequence* self);                          // 0x65 slot 0
void LoadStepSequence(StepSequence* self, void* arg);               // 0x65 slot 10
void HandleStepSequenceNotification(StepSequence* self, s32 mode, void* value); // 0x65 slot 13
void StartStepSequence(StepSequence* self);                         // 0x65 slot 16
void UpdateStepSequence(StepSequence* self, f32 dt);                // 0x65 slot 17

#endif
