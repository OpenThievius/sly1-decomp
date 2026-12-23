// SPDX-License-Identifier: CC0-1.0
// A step sequence (StepSequence): the talk scenes of the game, a list of steps played one after
// another. It is a Binocucom conversation, a caption in a frame over the game or an in-engine cutscene
// (its mode). Triggered, it waits until Sly can attend and no other sequence shows its text, runs its
// steps, each as the last one's waits end, and closes with its portraits.
#ifndef STEP_SEQUENCE_H
#define STEP_SEQUENCE_H

#include "placed_object.h"

struct StepSequence;
struct AnimationPlayer; // pose_source.h
struct CaptionSpeaker;  // caption_speaker.h
struct DiscFileKey;     // disc_file_key.h

// StepSequence::state (SetStepSequenceState).
enum StepSequenceState {
    SEQUENCE_STATE_IDLE = 0,
    SEQUENCE_STATE_WAITING = 1,     // triggered, for its turn
    SEQUENCE_STATE_STOPPED = 2,     // cut off as the Binocucom screen was reset
    SEQUENCE_STATE_RUNNING = 3,
    SEQUENCE_STATE_CLOSING = 4,     // done: its portraits close
    SEQUENCE_STATE_REPLAY_OFFERED = 5, // triggered again once played: a prompt offers it on L1
    SEQUENCE_STATE_REPLAY_HIDDEN = 6,  // the same while Sly cannot attend
};

// StepSequence::mode.
enum StepSequenceMode {
    SEQUENCE_MODE_CONVERSATION = 0, // Sly raises the Binocucom, which looks at what each line is about
    SEQUENCE_MODE_FRAMED_CAPTION = 1, // a caption over the game, which goes on
    SEQUENCE_MODE_CUTSCENE = 2,     // takes the camera and holds Sly; never replayed
};

// A character of a caption: PAL's text is 16 bits wide.
#ifdef VERSION_EU
typedef u16 CaptionChar;
#else
typedef char CaptionChar;
#endif

// SequenceStep::type.
enum SequenceStepType {
    STEP_START_VOICE = 0,       // starts a line of the voice stream
    STEP_LEFT_SPEAKER = 1,      // brings a speaker into the left portrait
    STEP_RIGHT_SPEAKER = 2,
    STEP_LINE = 3,              // a spoken line: its caption, animation and camera
    STEP_SCRIPT_EVENT = 4,      // tells the level's script
    STEP_SHOW_LETTERBOX = 5,
    STEP_HIDE_LETTERBOX = 6,
    STEP_MOVIE = 7              // queues a movie
};

struct SequenceStep {
    s32 type;               // SequenceStepType
    union {
        DiscFileKey* key;   // STEP_START_VOICE, STEP_MOVIE: what to play
        s32 portraitId;     // STEP_LEFT_SPEAKER, STEP_RIGHT_SPEAKER: the speaker, -1 for none
        f32 zoomPercent;    // STEP_LINE: the Binocucom's zoom, negative to leave it
        s32 eventValue;     // STEP_SCRIPT_EVENT: what the script gets
    };
    union {
        s32 bodyId;         // STEP_LEFT_SPEAKER, STEP_RIGHT_SPEAKER: the speaker's body in the level, hidden meanwhile
        f32 duration;       // STEP_LINE: how long the line stays at least, negative for no minimum
    };
    // The rest are a STEP_LINE's.
    s32 waitsForKey;        // set, it stays until the player has done waitKey
    s32 waitKey;            // StepWaitKey
    CaptionChar* text;
    s32 speakerId;          // which of the two portraits speaks
    s32 animationId;        // what the speaker plays, -1 for his own talking
    s32 subjectId;          // what the Binocucom looks at, -1 for nothing new
    s32 anchorId;           // where the camera looks from, -1 for cameraAnchorId
};

typedef char check_SequenceStep[sizeof(SequenceStep) == 0x28 ? 1 : -1];

// What a step waits for before the next one (StepSequence::waitFlags).
enum StepWaitFlag {
    STEP_WAIT_VOICE_PENDING = 0x001,    // the voice line to start
    STEP_WAIT_LEFT_PORTRAIT = 0x002,    // the left portrait to open
    STEP_WAIT_RIGHT_PORTRAIT = 0x004,
    STEP_WAIT_VOICE = 0x008,            // the voice line to end
    STEP_WAIT_ANIMATION = 0x010,        // the line's animation to end
    STEP_WAIT_TEXT = 0x020,             // the caption to be typed
    STEP_WAIT_ZOOM = 0x040,             // the camera to zoom in
    STEP_WAIT_DEADLINE = 0x080,         // its duration
    STEP_WAIT_KEY = 0x100               // the player
};

// What the player must do to go on (StepSequence::waitKey). Those below 9 are buttons
// (g_stepWaitButtonMasks).
enum StepWaitKey {
    STEP_KEY_LEFT_STICK = 9,
    STEP_KEY_RIGHT_STICK = 10,
    STEP_KEY_STICK_X = 11,      // push the left stick sideways
    STEP_KEY_STICK_Y = 12,      // or forward or back
    STEP_KEY_DOUBLE_JUMP = 13,
    STEP_KEY_VAULT_OPENED = 14  // open the level's vault
};

#define STEP_SEQUENCE_EXTRA_PLAYED_SLOT_CAPACITY 4

// What a controllable lets a step sequence do now (getSequencePermissions).
struct SequencePermissions {
    s32 canOfferReplay;     // whether its replay may be offered
    s32 canStart;           // whether it may start
};

struct StepSequence : PlacedObject {
    s32 mode;               // StepSequenceMode
    s32 state;              // StepSequenceState
    f32 stateTime;          // when the state began
    s32 stepCount;
    SequenceStep* steps;
    s32 stepIndex;          // the step under way, -1 before the first
    s32 waitFlags;          // what it still waits for (StepWaitFlag)
    s32 waitKey;            // StepWaitKey
    CaptionSpeaker* leftSpeaker; // whom the portraits show
    CaptionSpeaker* rightSpeaker;
    AnimationPlayer* animationPlayer; // plays the line's animation
    f32 waitDeadline;
    s32 cameraAnchorId;     // where the camera looks from by default
    s32* playedSlot;        // the flag that it has been played: one of the level's saved progress, or ownPlayedSlot
    s32 ownPlayedSlot;
    s32 playedSlotIndex;    // the id its flag in the level's progress goes by, by default its own
    s32 extraPlayedSlotCount;
    s32* extraPlayedSlots[STEP_SEQUENCE_EXTRA_PLAYED_SLOT_CAPACITY]; // other flags that count it as played
    s32 startPending;       // set to start it as soon as Sly can attend
    s32 interruptBlocked;   // set, no other sequence cuts it short
    s32 buttonSkipBlocked;  // set, the player cannot skip it
    s32 dimsVolume;         // set, a cutscene plays over quieter music and effects
};

typedef char check_StepSequence[sizeof(StepSequence) == 0x340 ? 1 : -1];

#endif
