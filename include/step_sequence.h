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

// A character of a line's caption: PAL's captions are 16-bit text.
#ifdef VERSION_EU
typedef u16 CaptionChar;
#else
typedef s8 CaptionChar;
#endif

// What a step does (SequenceStep::type).
enum SequenceStepType {
    STEP_START_VOICE = 0,       // start a streamed voice line (its key record) and wait for it to start
    STEP_LEFT_SPEAKER = 1,      // set the left portrait arc's speaker
    STEP_RIGHT_SPEAKER = 2,     // set the right portrait arc's speaker
    STEP_LINE = 3,              // a spoken line: clip, typed caption, zoom, camera, waits
    STEP_SCRIPT_EVENT = 4,      // trigger the step script event with the step's payload
    STEP_SHOW_LETTERBOX = 5,    // one more hold on the letterbox bars (ShowLetterbox)
    STEP_HIDE_LETTERBOX = 6,    // one less (HideLetterbox)
    STEP_MOVIE = 7              // queue a pre-rendered movie, which the main loop plays
};


// A word of a step's arguments, read by its type as an id, a time or a record.
struct KeyRecord;
union SequenceStepArg { s32 i; f32 f; KeyRecord* key; void* p; };

// A step (0x28 bytes): ReadSequenceSteps reads `type` and then, by type, the words after it
// (0 and 7: an optional block at +4; 1, 2: two shorts; 3: two floats, two bytes, a string at
// +0x14 and four shorts; 4: a short). StartSequenceStep and SkipRemainingSteps play them;
// TestStepWaitConditions looks ahead.
struct SequenceStep {
    s32 type;               // 0x00: a SequenceStepType
    SequenceStepArg arg1;   // 0x04: by type: a key record or movie, a speaker id, a zoom percent, an event payload
    SequenceStepArg arg2;   // 0x08: by type: a partner id, a duration
    s32 waitsForKey;        // 0x0C: a line: nonzero waits for waitKey
    s32 waitKey;            // 0x10: a StepWaitKey
    CaptionChar* text;      // 0x14: a line's caption
    s32 speakerId;          // 0x18: a line: the id of the stored speaker that talks
    s32 animationId;        // 0x1C: a line: an animation to play on the speaker, -1 for its own
    s32 subjectId;          // 0x20: a line: the Binocucom screen's subject, -1 for none
    s32 anchorId;           // 0x24: a line: the camera's anchor object, -1 for the sequence's default
};

// What the current step still waits for (StepSequence::waitFlags).
enum StepWaitFlag {
    STEP_WAIT_VOICE_PENDING = 0x001,    // the opened voice line has not started yet
    STEP_WAIT_LEFT_PORTRAIT = 0x002,    // the left arc has not shown its speaker yet
    STEP_WAIT_RIGHT_PORTRAIT = 0x004,   // the right arc has not shown its speaker yet
    STEP_WAIT_VOICE = 0x008,            // the voice stream still plays
    STEP_WAIT_CLIP = 0x010,             // the line's animation still plays
    STEP_WAIT_TEXT = 0x020,             // the caption is still being typed
    STEP_WAIT_ZOOM = 0x040,             // the camera has not reached the Binocucom zoom yet
    STEP_WAIT_DEADLINE = 0x080,         // waitDeadline has not come yet
    STEP_WAIT_KEY = 0x100               // the player has not done waitKey yet
};


// StepSequence::waitKey: 0 to 8 index the button tables (g_stepWaitButtonMasks and the glyphs
// g_stepWaitButtonGlyphs); the others are conditions.
enum StepWaitKey {
    STEP_KEY_LEFT_STICK = 9,    // the left stick pushed past STEP_KEY_STICK_THRESHOLD
    STEP_KEY_RIGHT_STICK = 10,  // the right stick
    STEP_KEY_STICK_X = 11,      // the left stick sideways
    STEP_KEY_STICK_Y = 12,      // the left stick forward or back
    STEP_KEY_DOUBLE_JUMP = 13,  // Sly double-jumping
    STEP_KEY_VAULT_OPENED = 14  // the level's vault opened
};

typedef char check_SequenceStep[sizeof(SequenceStep) == 0x28 ? 1 : -1];

struct StepSequence : PlacedObject {
    s32 mode;               // 0x2D0: a SEQUENCE_MODE_ value
    s32 state;              // 0x2D4: the state machine's state (0 to 6)
    f32 stateTime;          // 0x2D8: when the state was entered
    s32 stepCount;          // 0x2DC: number of steps (written by ReadSequenceSteps)
    SequenceStep* steps;    // 0x2E0: the steps (written by ReadSequenceSteps)
    s32 stepIndex;          // 0x2E4: the step being played
    s32 waitFlags;          // 0x2E8: the conditions a step still waits for (StepWaitFlag)
    s32 waitKey;            // 0x2EC: which button or condition the key wait is for (StepWaitKey)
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
    s32 dimsVolume;         // 0x330: a property: a cutscene lowers volume row VOLUME_ROW_SEQUENCE_DIM while it runs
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

void InitStepSequence(StepSequence* self);                          // 0x65's init
void LoadStepSequence(StepSequence* self, void* stream);            // 0x65's load
void HandleStepSequenceNotification(StepSequence* self, s32 mode, void* value); // 0x65's notification handler
void StartStepSequence(StepSequence* self);                         // 0x65's start
void UpdateStepSequence(StepSequence* self, f32 dt);                // 0x65's update

#endif
