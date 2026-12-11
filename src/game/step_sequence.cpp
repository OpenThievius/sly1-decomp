// SPDX-License-Identifier: CC0-1.0
// 0x1504E0 to 0x151A58: the step sequence (class 0x65), which plays the Binocucom conversations,
// the framed captions and the in-engine cutscenes step by step (step_sequence.h). Its .rodata
// (0x24A020 to 0x24A0E0) is its jump tables; its .data (0x261D08 to 0x261D3C) is the button masks
// and glyphs of a step's wait for a key, and g_waitingSequenceCount.
// Choice: cut by role out of pooled_object.cpp on 2026-12-10 (pooled_object.cpp says why no signal
// shows the cuts). Its start could be any function start from 0x150338 to 0x150570; its end any
// from 0x1517C0 (after SkipRemainingSteps, its last jump table) to 0x151A58 (GetAssistController,
// the first reader of assist_controller.cpp's .data). Both cuts are where the class's methods
// begin and end.
// Its name is ours, after the class.
#include "common.h"
#include "id_linked_object.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "player_state.h"
#include "masked_collider.h"
#include "animation.h"
#include "attachment.h"
#include "globals.h"
#include "game_progress.h"
#include "pad_record.h"
#include "object_finder.h"
#include "functions/portrait_arc.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/movie_player.h"
#include "functions/placed_object.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/binocucom.h"
#include "functions/switched_collider.h"
#include "movie_player.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/element_stack.h"
#include "functions/world.h"
#ifdef VERSION_EU
// text_format.cpp's, declared here: its header would also declare GetStringLength with the s32 this
// file's caption timing does not read it as (below).
u32 GetWideStringLength(const u16* s);
#endif

// A character of a line's caption: PAL's captions are 16-bit text.
#ifdef VERSION_EU
typedef u16 CaptionChar;
#else
typedef s8 CaptionChar;
#endif

// The Binocucom screen seen as its sequence word alone (BinocucomScreen::sequence), stored
// unaligned.
struct __attribute__((packed)) BinocucomScreenPacked { u8 pad0[offsetof(BinocucomScreen, sequence)]; void* sequence; };

// A word of a step sequence's message, read as an id or a time.
struct KeyRecord;
union MessageWord { s32 i; f32 f; KeyRecord* key; void* p; };

// The message StartSequenceStep takes.
struct SequenceMessage {
    u32 type;
    MessageWord arg1, arg2; // 0x04, 0x08: the step's arguments, by type (StartSequenceStep)
    s32 waitsForKey;        // 0x0C: type 3: nonzero waits for waitKey
    s32 waitKey;            // 0x10
    CaptionChar* text;      // 0x14: type 3: the caption
    s32 speakerId;          // 0x18: type 3: the id of the stored speaker that talks
    s32 animationId;        // 0x1C: type 3: an animation (type 2) to play on the speaker, -1 for its own
    s32 subjectId;          // 0x20: type 3: the Binocucom screen's subject, -1 for none
    s32 anchorId;           // 0x24: type 3: the camera's anchor object, -1 for the sequence's default
};

// What a step does (SequenceStep::type, SequenceMessage::type).
enum SequenceStepType {
    STEP_OPEN_KEY_RECORD = 0,   // open a key record (a streamed voice line) and wait for it to start
    STEP_LEFT_SPEAKER = 1,      // set the left portrait arc's speaker
    STEP_RIGHT_SPEAKER = 2,     // set the right portrait arc's speaker
    STEP_LINE = 3,              // a spoken line: clip, typed caption, zoom, camera, waits
    STEP_SCRIPT_EVENT = 4,      // trigger the step script event with the step's payload
    STEP_SHOW_LETTERBOX = 5,    // one more hold on the letterbox bars (ShowLetterbox)
    STEP_HIDE_LETTERBOX = 6,    // one less (HideLetterbox)
    STEP_MOVIE = 7              // queue a pre-rendered movie, which the main loop plays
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

#define SEQUENCE_WAIT_TIMEOUT 5.0f      // seconds a waiting sequence or an offered replay lasts before going idle
// The volume row a cutscene with dimsVolume dips (both columns) while it runs, and how far.
#define SEQUENCE_DIMMED_VOLUME_ROW 9
#define SEQUENCE_DIMMED_VOLUME 0.6f
// The key a cutscene pushes the target camera controller with, as the Binocucom and the turrets do.
#define CAMERA_KEY_TARGET 6

// Other files' data, and this file's, defined at its end.
extern s32 g_screenFadeMode;
extern s32 g_leftArcMode;
extern s32 g_rightArcMode;
extern u16 g_stepWaitButtonMasks[16];
extern u8 g_stepWaitButtonGlyphs[16];
extern s32 g_waitingSequenceCount;

// Other files' functions.
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" u32 GetStringLength(const char* s);

// This file's functions, called before their definitions.
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr);
void SetStepSequenceState(StepSequence* self, s32 next);
void StartSequenceStep(StepSequence* self, SequenceMessage* msg);
s32 TestStepWaitConditions(StepSequence* self);
void SkipRemainingSteps(StepSequence* self);
void RunStepSequence(StepSequence* self);
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host);
void TriggerStepSequence(StepSequence* self);

// Class 0x65 slot 0: sets up the placed object, sets its flag bit 32 (as SetArcSpecialObject does
// for an arc's object [inference: what it means is not known]) and has neither a camera anchor nor
// a played-slot index yet.
void InitStepSequence(StepSequence* self)
{
    InitPlacedObject(self);
    self->flags |= PLACED_FLAG_HIDDEN;
    self->cameraAnchorId = -1;
    self->playedSlotIndex = -1;
}

// Class 0x65 slot 10: loads the placed object, then its steps.
void LoadStepSequence(StepSequence* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadSequenceSteps(self, stream, &self->stepCount, &self->steps);
}

// Reads a step list from the stream: a count byte, then each step's type byte and the fields
// that type has (SequenceMessage names them).
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr)
{
    *outCount = ReadBufferedS8(stream);
    *outArr = (SequenceStep*)AllocateZeroedFrontMemory(*outCount * sizeof(SequenceMessage));
    for (s32 i = 0; i < *outCount; i++) {
        SequenceMessage* step = &((SequenceMessage*)*outArr)[i];
        step->type = ReadBufferedS8(stream);
        switch (step->type) {
        case STEP_OPEN_KEY_RECORD:
        case STEP_MOVIE:
            ReadOptionalBufferedBlock(stream, (u8**)&step->arg1.p);
            break;
        case STEP_LEFT_SPEAKER:
        case STEP_RIGHT_SPEAKER:
            // The speaker's id and its partner's.
            step->arg1.i = ReadBufferedS16(stream);
            step->arg2.i = ReadBufferedS16(stream);
            break;
        case STEP_LINE:
            step->arg1.f = ReadBufferedFloat(stream);
            step->arg2.f = ReadBufferedFloat(stream);
            step->waitsForKey = ReadBufferedU8(stream);
            step->waitKey = ReadBufferedU8(stream);
            step->speakerId = ReadBufferedS16(stream);
            step->animationId = ReadBufferedS16(stream);
            step->subjectId = ReadBufferedS16(stream);
            step->anchorId = ReadBufferedS16(stream);
#ifdef VERSION_EU
            ReadBufferedWideString(stream, (void**)&step->text);
#else
            ReadBufferedString(stream, (u8**)&step->text);
#endif
            break;
        case STEP_SCRIPT_EVENT:
            // The event's payload.
            step->arg1.i = ReadBufferedS16(stream);
            break;
        }
    }
}

// Class 0x65 slot 16: finds the word that records the sequence as played: the level's slot for
// playedSlotIndex (by default the sequence's id), else the sequence's own word.
void StartStepSequence(StepSequence* self)
{
    StartPlacedObject(self);
    if (self->playedSlotIndex == -1) {
        self->playedSlotIndex = self->id;
    }
    s32* slot = (s32*)GetSequencePlayedSlot(g_currentLevel, self->playedSlotIndex);
    self->playedSlot = slot;
    if (!slot) {
        self->playedSlot = &self->ownPlayedSlot;
    }
}

// Makes the sequence a framed caption (a script property at load).
void SetStepSequenceFramedCaptionMode(StepSequence* self)
{
    self->mode = SEQUENCE_MODE_FRAMED_CAPTION;
}

// Makes the sequence an in-engine cutscene (a script property at load).
void SetStepSequenceCutsceneMode(StepSequence* self)
{
    self->mode = SEQUENCE_MODE_CUTSCENE;
}

// Reads whether the sequence has been played (a script property).
void GetStepSequencePlayed(StepSequence* self, s32* value)
{
    *value = *self->playedSlot;
}

// Records whether the sequence has been played (a script property).
void SetStepSequencePlayed(StepSequence* self, s32 value)
{
    *self->playedSlot = value;
}

// Moves the step sequence to a new state: first undoes what the old state set up, then sets up
// the new one, and stamps the time.
void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 previous = self->state;
    if (next == previous) {
        return;
    }
    switch (previous) {
    case SEQUENCE_STATE_REPLAY_OFFERED:
        // Give up the replay prompt.
        if (g_replayPromptElement.owner == self) {
            g_replayPromptElement.owner = 0;
        }
        break;
    case SEQUENCE_STATE_WAITING:
        // Give Sly his control back.
        if (self->mode != SEQUENCE_MODE_FRAMED_CAPTION) {
            g_waitingSequenceCount--;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        // Record it as played, stop the voice, tell the script (event 0x15) and give back the
        // camera, the scene pad flag, the clip and the volume.
        *self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, SCRIPT_EVENT_SEQUENCE_ENDED, 0, 0);
        if (self->mode == SEQUENCE_MODE_CUTSCENE) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_KEY | CAMERA_MATCH_CONTROLLER | CAMERA_MATCH_TARGET | CAMERA_MATCH_ARGUMENT, CAMERA_KEY_TARGET, &g_camera->targetController, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        PopStackValue(&g_camera->targetController);
        if ((self->waitFlags & STEP_WAIT_CLIP) != 0 && self->animationPlayer != 0) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == SEQUENCE_MODE_CUTSCENE && self->dimsVolume != 0) {
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, 1.0f);
            SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, 1.0f);
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // The portraits are gone: the Binocucom screen forgets the sequence and turns off.
        ((BinocucomScreenPacked*)&g_binocucomScreen)->sequence = 0;
        SetBinocucomState(&g_binocucomScreen, BINOCUCOM_STATE_OFF);
        break;
    }
    switch (next) {
    case SEQUENCE_STATE_REPLAY_OFFERED:
        // Take the replay prompt from the sequence it offers.
        if (g_replayPromptElement.owner != 0) {
            SetStepSequenceState(g_replayPromptElement.owner, SEQUENCE_STATE_IDLE);
        }
        g_replayPromptElement.owner = self;
        self->state = next;
        break;
    case SEQUENCE_STATE_WAITING:
        // Hold Sly's control.
        if (self->mode != SEQUENCE_MODE_FRAMED_CAPTION) {
            g_waitingSequenceCount++;
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_RUNNING:
        // From before the first step. A cutscene takes the camera (the target controller in its
        // close-up mode), holds the player (the scene pad flag), has no subject yet and dips the
        // volume; the others leave the target camera in its look-at mode, which a conversation
        // anchors on cameraAnchorId (Sly looks through the Binocucom).
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == SEQUENCE_MODE_CUTSCENE) {
            PushStackValue(&g_camera->targetController, TARGET_CAMERA_MODE_CLOSE_UP);
            PushCameraController(g_camera, CAMERA_KEY_TARGET, &g_camera->targetController, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetBinocucomSubject(&g_binocucomScreen, 0);
            if (self->dimsVolume != 0) {
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 0, SEQUENCE_DIMMED_VOLUME);
                SetVolumeChannelFactor(SEQUENCE_DIMMED_VOLUME_ROW, 1, SEQUENCE_DIMMED_VOLUME);
            }
        } else {
            PushStackValue(&g_camera->targetController, TARGET_CAMERA_MODE_LOOK_AT);
            if (self->mode == SEQUENCE_MODE_CONVERSATION) {
                if (self->cameraAnchorId != -1) {
                    g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
                } else {
                    g_camera->targetController.anchorObject = 0;
                }
            }
        }
        self->state = next;
        break;
    case SEQUENCE_STATE_CLOSING:
        // Clear both portrait arcs.
        SetArcTarget(&g_leftArcElement, 0);
        SetArcSpecialObject(&g_leftArcElement, 0);
        SetArcTarget(&g_rightArcElement, 0);
        SetArcSpecialObject(&g_rightArcElement, 0);
        self->state = next;
        break;
    default:
        self->state = next;
        break;
    }
    self->stateTime = g_gameClock.time;
}

// Class 0x65 slot 17, every frame: moves the sequence through its states by what Sly (the active
// switched collider) allows, then runs its steps while it is running. A Master Thief Sprint under
// way (the sprint caption's state 2 or more, or its press), a locked voice or a fade-out sends a
// waiting sequence or an offered replay back to idle.
void UpdateStepSequence(StepSequence* self, f32 dt)
{
    s32 interact[2]; // what Sly allows (getInteractFlags): [0] offering the replay, [1] starting it
    s32 nextState;
    SwitchedCollider* host;

    UpdatePlacedObject(self, dt);
    if (!(g_timerCaption.state < 2 && g_timerCaption.pressed == 0 && IsStreamVoiceLocked() == 0 && g_screenFadeMode != SCREEN_FADE_MODE_FADING_OUT)) {
        s32 state = self->state;
        switch (state) {
        case SEQUENCE_STATE_WAITING:
        case SEQUENCE_STATE_REPLAY_OFFERED:
        case SEQUENCE_STATE_REPLAY_HIDDEN:
            SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
            return;
        }
    }
    // Nothing while the base camera controller is on top; without Sly it may start.
    FillMemory(interact, 0, sizeof(interact));
    host = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (IsTopCameraController(&g_camera->baseController) != 0) {
        interact[1] = 0;
        interact[0] = 0;
    } else if (host != 0) {
        host->desc05()->getInteractFlags(host, self, interact);
    } else {
        interact[1] = 1;
    }
    nextState = self->state;
    switch (nextState) {
    case SEQUENCE_STATE_IDLE:
        // Start a pending run when allowed.
        if (self->startPending != 0) {
            if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE && interact[1] != 0) {
                self->startPending = 0;
                TriggerStepSequence(self);
                nextState = self->state;
            }
        }
        break;
    // The replay prompt shown or hidden as Sly allows; both time out.
    case SEQUENCE_STATE_REPLAY_OFFERED:
        if (interact[0] == 0) {
            nextState = SEQUENCE_STATE_REPLAY_HIDDEN;
            break;
        }
        goto timeout;
    case SEQUENCE_STATE_REPLAY_HIDDEN:
        if (interact[0] != 0) {
            nextState = SEQUENCE_STATE_REPLAY_OFFERED;
            break;
        }
        goto timeout;
    case SEQUENCE_STATE_WAITING:
        // Show the text once no other sequence runs (skipping a running one that allows it);
        // time out while Sly does not allow it.
        if (interact[1] != 0) {
            StepSequence* active = g_activeStepSequence;
            if (active == 0) {
                ShowStepSequenceText(self, host);
                nextState = self->state;
            } else if (active != self) {
                if (active->interruptBlocked == 0 && active->state == SEQUENCE_STATE_RUNNING) {
                    SkipRemainingSteps(active);
                }
            }
            break;
        }
    timeout:
        if (g_gameClock.time - self->stateTime >= SEQUENCE_WAIT_TIMEOUT) nextState = SEQUENCE_STATE_IDLE;
        break;
    case SEQUENCE_STATE_RUNNING:
        // Past the last step, or on a fade-out, the Binocucom screen is popped (which closes it);
        // a cutscene's is popped by SkipRemainingSteps at its end instead, and a fade does not end it.
        if (self->mode != SEQUENCE_MODE_CUTSCENE) {
            if (!(self->stepIndex < self->stepCount) || g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT) {
                PopStackElement(&g_elementStack);
                nextState = self->state;
            }
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        // Idle once the captions are gone.
        if (g_leftArcMode == SCREEN_ELEMENT_MODE_HIDDEN) {
            if (g_rightArcMode == SCREEN_ELEMENT_MODE_HIDDEN) nextState = SEQUENCE_STATE_IDLE;
        }
        break;
    }
    SetStepSequenceState(self, nextState);
    switch (self->state) {
    case SEQUENCE_STATE_IDLE:
    case SEQUENCE_STATE_WAITING:
    case SEQUENCE_STATE_STOPPED:
    case SEQUENCE_STATE_CLOSING:
    case SEQUENCE_STATE_REPLAY_OFFERED:
    case SEQUENCE_STATE_REPLAY_HIDDEN:
        break;
    case SEQUENCE_STATE_RUNNING:
        RunStepSequence(self);
        break;
    }
}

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
#define STEP_KEY_STICK_THRESHOLD 0.8f

// The id of a speaker's own talking animation, among its group's objects.
#define SPEAKER_TALK_ANIMATION_ID 0x54A
// The state a speaker's state walker is sent to when it takes a portrait [inference: its talk pose].
#define SPEAKER_PORTRAIT_STATE 0x34C
// The caption color when no speaker talks (gray, RGBA 0x80 each), and the typing speed without
// a duration, in characters per second.
#define CAPTION_DEFAULT_COLOR 0x80808080
#define CAPTION_DEFAULT_CHARS_PER_SECOND 15.0f
// Characters added to a caption's length so that its typing ends a little before its duration.
#define CAPTION_TYPING_SLACK 10

// Where a step's speakers and subjects are searched: under the sequence's root, else itself.
static inline void* StepSearchScope(StepSequence* self)
{
    return self->root ? self->root : self;
}

// Starts one step of a step sequence (a scripted run that shows portraits and captions, plays
// voice lines and clips and queues movies), by the step's type; RunStepSequence calls it as the
// previous step's waits end. self->waitFlags collects what the step must wait for
// (TestStepWaitConditions clears each as it ends).
//  STEP_OPEN_KEY_RECORD: opens the key record in arg1 (a streamed voice line) and waits for it to
//     start.
//  STEP_LEFT_SPEAKER, STEP_RIGHT_SPEAKER: look up the speaker (id arg1) and a partner (id arg2;
//     -1 means none), send the speaker's state walker to its portrait state, make them the target
//     and the special object of the left or right portrait arc and wait for the arc to show it.
//  STEP_LINE: fades in the arc of the stored speaker the message names and the other out (the
//     talking arc, which a cutscene's close-up camera frames); plays the message's animation
//     (waited for) or else the speaker's own talking animation; types the text in the Binocucom
//     screen in the speaker's color, at a speed that ends it with the clip (or the duration arg2;
//     15 chars/s without one); zooms to arg1 percent (arg1 >= 0); waits until arg2 seconds from
//     now (arg2 >= 0); sets the Binocucom subject (what the camera looks at) and the camera's
//     anchor (the message's, else the sequence's default, else none); waits for a key if asked,
//     and always for the voice.
//  STEP_SCRIPT_EVENT: triggers the step script event with the payload at arg1;
//  STEP_SHOW_LETTERBOX, STEP_HIDE_LETTERBOX: take and drop a hold on the letterbox bars;
//  STEP_MOVIE: queues the pre-rendered movie arg1 (a movie key) on the movie player, which the
//     main loop plays between frames (PlayQueuedMovies).
void StartSequenceStep(StepSequence* self, SequenceMessage* msg)
{
    IdLinkedObject* speaker;
    IdLinkedObject* partner;
    s32 animationId;
    BaseObject* animation;
    f32 duration;
    CaptionChar* caption;
    switch (msg->type) {
    case STEP_OPEN_KEY_RECORD:
        OpenKeyRecord(msg->arg1.key);
        self->waitFlags |= STEP_WAIT_VOICE_PENDING;
        break;
    case STEP_LEFT_SPEAKER:
    case STEP_RIGHT_SPEAKER:
        if (msg->arg1.i != -1) {
            speaker = (IdLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, msg->arg1.i, StepSearchScope(self));
        } else {
            speaker = 0;
        }
        if (msg->arg2.i != -1) {
            partner = (IdLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, msg->arg2.i, StepSearchScope(self));
        } else {
            partner = 0;
        }
        if (speaker && speaker->link) {
            SetStateWalkerTarget(speaker->link, SPEAKER_PORTRAIT_STATE);
        }
        switch (msg->type) {
        case STEP_LEFT_SPEAKER:
            SetArcTarget(&g_leftArcElement, speaker);
            SetArcSpecialObject(&g_leftArcElement, partner);
            self->leftSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= STEP_WAIT_LEFT_PORTRAIT;
            }
            break;
        case STEP_RIGHT_SPEAKER:
            SetArcTarget(&g_rightArcElement, speaker);
            SetArcSpecialObject(&g_rightArcElement, partner);
            self->rightSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= STEP_WAIT_RIGHT_PORTRAIT;
            }
            break;
        }
        break;
    case STEP_LINE:
        // The speaker's portrait comes to the front.
        if (self->leftSpeaker && MatchesObjectId(self->leftSpeaker, msg->speakerId)) {
            speaker = self->leftSpeaker;
            SetArcFade(&g_leftArcElement, 1);
            SetArcFade(&g_rightArcElement, 0);
        } else if (self->rightSpeaker && MatchesObjectId(self->rightSpeaker, msg->speakerId)) {
            speaker = self->rightSpeaker;
            SetArcFade(&g_rightArcElement, 1);
            SetArcFade(&g_leftArcElement, 0);
        } else {
            speaker = 0;
        }
        // Its clip: the message's own animation (waited for), else the speaker's talking one.
        animationId = msg->animationId;
        animation = 0;
        if (animationId != -1) {
            animation = FindFirstObjectById(self->world, OBJECT_SEARCH_CHILDREN, animationId, self);
            self->waitFlags |= STEP_WAIT_CLIP;
        } else {
            if (speaker) {
                animation = FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP, SPEAKER_TALK_ANIMATION_ID, speaker);
            }
        }
        if (animation) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, (BaseObject*)speaker, 0.0f, 1.0f, 1, &self->animationPlayer);
            AddAnimationPlayerRecordCallback(self->animationPlayer, (PlacedObject**)self);
        }
        // The caption, typed in the speaker's color so that it ends with the clip or the duration.
        caption = msg->text;
        if (caption && *caption) {
            g_binocucomScreen.vt->setText(&g_binocucomScreen, (const char*)caption);
            if (speaker) {
                *(Rgba4*)&g_binocucomScreen.textColor = speaker->colorBytes;
            } else {
                g_binocucomScreen.textColor = CAPTION_DEFAULT_COLOR;
            }
            if (self->animationPlayer) {
                if (msg->animationId == -1) {
                    duration = msg->arg2.f;
                } else {
                    duration = self->animationPlayer->anim->length;
                }
            } else {
                duration = msg->arg2.f;
            }
            // The typing speed.
#ifdef VERSION_EU
            if (0.0f < duration) {
                g_binocucomScreen.charsPerSecond = (f32)(GetWideStringLength(msg->text) + CAPTION_TYPING_SLACK) / duration;
            } else {
                g_binocucomScreen.charsPerSecond = CAPTION_DEFAULT_CHARS_PER_SECOND;
            }
#else
            if (0.0f < duration) {
                BinocucomScreen* captionBox = &g_binocucomScreen;
                captionBox->charsPerSecond = (f32)(GetStringLength((const char*)msg->text) + CAPTION_TYPING_SLACK) / duration;
            } else {
                BinocucomScreen* captionBox = &g_binocucomScreen;
                captionBox->charsPerSecond = CAPTION_DEFAULT_CHARS_PER_SECOND;
            }
#endif
            self->waitFlags |= STEP_WAIT_TEXT;
        }
        // The zoom (arg1 percent) and the time limit (arg2 seconds), when given.
        if (msg->arg1.f >= 0.0f) {
            SetBinocucomTargetZoomPercent(&g_binocucomScreen, msg->arg1.f + 1.0f);
            self->waitFlags |= STEP_WAIT_ZOOM;
        }
        if (msg->arg2.f >= 0.0f) {
            self->waitFlags |= STEP_WAIT_DEADLINE;
            self->waitDeadline = g_gameClock.time + msg->arg2.f;
        }
        // What the Binocucom looks at, and what the camera is anchored to.
        if (msg->subjectId != -1) {
            BaseObject* subject = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, msg->subjectId, StepSearchScope(self));
            SetBinocucomSubject(&g_binocucomScreen, subject);
        }
        if (msg->anchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, msg->anchorId, 0);
        } else if (self->cameraAnchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
        } else {
            g_camera->targetController.anchorObject = 0;
        }
        if (msg->waitsForKey) {
            self->waitFlags |= STEP_WAIT_KEY;
            self->waitKey = msg->waitKey;
        }
        self->waitFlags |= STEP_WAIT_VOICE;
        break;
    case STEP_SCRIPT_EVENT: {
        void* payload = &msg->arg1;
        TriggerScriptEvent(self, SCRIPT_EVENT_STEP, 1, &payload);
        break;
    }
    case STEP_SHOW_LETTERBOX:
        ShowLetterbox(self->world);
        break;
    case STEP_HIDE_LETTERBOX:
        HideLetterbox(self->world);
        break;
    case STEP_MOVIE:
        QueueMovie(&g_moviePlayer, msg->arg1.p);
        break;
    }
}

// Slot 13 of class 0x65: passes the notification on and forgets the line's animation player when
// that player reports it has stopped.
void HandleStepSequenceNotification(StepSequence* self, s32 kind, void* value)
{
    HandlePlacedObjectNotification(self, kind, value);
    if (kind == OBJECT_NOTIFY_ANIMATION_STOPPED && value == self->animationPlayer)
        self->animationPlayer = 0;
}

// The arc phase in which a portrait is fully shown (PortraitArc::phase).
#define ARC_PHASE_FULL 1
// The step after the current one, or none at the last.
static inline SequenceStep* NextStep(StepSequence* self)
{
    return self->stepIndex < self->stepCount - 1 ? &self->steps[self->stepIndex + 1] : 0;
}

// Tests what the current step still waits for (StepWaitFlag bits of waitFlags), clearing each
// condition that is over, and returns whether any is left; RunStepSequence calls it every frame.
// A portrait wait alone is dropped when the next step brings the other portrait (both arcs then
// open together). The key wait counts only once everything else is over, and shows the key's
// button glyph in the Binocucom screen meanwhile.
s32 TestStepWaitConditions(StepSequence* self)
{
    s32 flags = self->waitFlags;
    if (flags & STEP_WAIT_LEFT_PORTRAIT) {
        SequenceStep* nextStep = NextStep(self);
        if (nextStep != 0 && nextStep->type == STEP_RIGHT_SPEAKER) {
            if (flags == STEP_WAIT_LEFT_PORTRAIT) return 0;
        }
        if (g_leftArcElement.target == self->leftSpeaker && g_leftArcElement.phase == ARC_PHASE_FULL) flags &= ~(u32)STEP_WAIT_LEFT_PORTRAIT;
    }
    if (flags & STEP_WAIT_RIGHT_PORTRAIT) {
        SequenceStep* nextStep = NextStep(self);
        if (nextStep != 0 && nextStep->type == STEP_LEFT_SPEAKER && flags == STEP_WAIT_RIGHT_PORTRAIT) return 0;
        if (g_rightArcElement.target == self->rightSpeaker && g_rightArcElement.phase == ARC_PHASE_FULL) flags &= ~(u32)STEP_WAIT_RIGHT_PORTRAIT;
    }
    if (flags & STEP_WAIT_VOICE_PENDING) {
        if (CheckStreamVoicePending() == 0) flags &= ~(u32)STEP_WAIT_VOICE_PENDING;
    }
    if (flags & STEP_WAIT_VOICE) {
        if (HasStreamVoice() == 0) flags &= ~(u32)STEP_WAIT_VOICE;
    }
    if (flags & STEP_WAIT_CLIP) {
        if (self->animationPlayer == 0) flags &= ~(u32)STEP_WAIT_CLIP;
    }
    if (flags & STEP_WAIT_TEXT) {
        if (IsBinocucomTextTyped(&g_binocucomScreen) != 0) flags &= ~(u32)STEP_WAIT_TEXT;
    }
    if (flags & STEP_WAIT_ZOOM) {
        if (g_camera->targetController.zoomFraction == g_binocucomScreen.targetZoom) flags &= ~(u32)STEP_WAIT_ZOOM;
    }
    if (flags & STEP_WAIT_DEADLINE) {
        if (self->waitDeadline <= g_gameClock.time) flags &= ~(u32)STEP_WAIT_DEADLINE;
    }
    // The key wait, once it is all that is left.
    g_binocucomScreen.buttonGlyph = 0;
    if (flags == STEP_WAIT_KEY) {
        s32 done;
        PadRecord* pad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
        s32 key = self->waitKey;
        done = 0;
        switch (key) {
        case STEP_KEY_LEFT_STICK:
            if (STEP_KEY_STICK_THRESHOLD < pad->stickMagnitude) done = 1;
            break;
        case STEP_KEY_RIGHT_STICK:
            if (STEP_KEY_STICK_THRESHOLD < pad->secondStickMagnitude) done = 1;
            break;
        case STEP_KEY_STICK_X:
            if (STEP_KEY_STICK_THRESHOLD < __builtin_fabsf(pad->stickX)) done = 1;
            break;
        case STEP_KEY_STICK_Y:
            if (STEP_KEY_STICK_THRESHOLD < __builtin_fabsf(pad->stickY)) done = 1;
            break;
        case STEP_KEY_DOUBLE_JUMP:
            if (g_player != 0 && g_player->state == PLAYER_STATE_AIR) done = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
            break;
        case STEP_KEY_VAULT_OPENED:
        {
            // Whether the level's vault has been opened.
            u32 vaultBit = g_currentLevel->bits & LEVEL_FLAG_VAULT;
            done = vaultBit != 0;
        }
            break;
        default:
            done = (pad->flags & g_stepWaitButtonMasks[key]) != 0;
            break;
        }
        if (done != 0) {
            flags = 0;
        } else {
            g_binocucomScreen.buttonGlyph = g_stepWaitButtonGlyphs[key];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}

// Ends the sequence early (L1/R1 on a played one, another sequence interrupting it, or its own
// end through RunStepSequence): plays the lasting effects of every step not yet started (its
// script events and the letterbox holds), leaving out the portraits, lines, voices and movies, and
// for a cutscene pops its Binocucom screen, which closes it (UpdateStepSequence pops the others').
// Does nothing once the sequence is closing.
void SkipRemainingSteps(StepSequence* self)
{
    if (self->state != SEQUENCE_STATE_CLOSING) {
        if (self->stepIndex < self->stepCount) {
            for (self->stepIndex++; self->stepIndex < self->stepCount; self->stepIndex++) {
                SequenceStep* step = &self->steps[self->stepIndex];
                switch (step->type) {
                // The steps without a lasting effect.
                case STEP_OPEN_KEY_RECORD: case STEP_LEFT_SPEAKER: case STEP_RIGHT_SPEAKER: case STEP_LINE: case STEP_MOVIE:
                    break;
                case STEP_SCRIPT_EVENT: {
                    s32* payload = &step->arg1;
                    TriggerScriptEvent(self, SCRIPT_EVENT_STEP, 1, &payload);
                    break;
                }
                case STEP_SHOW_LETTERBOX:
                    ShowLetterbox(self->world);
                    break;
                case STEP_HIDE_LETTERBOX:
                    HideLetterbox(self->world);
                    break;
                }
            }
        }
        if (self->mode == SEQUENCE_MODE_CUTSCENE)
            PopStackElement(&g_elementStack);
    }
}

// Plays the sequence while it is running (UpdateStepSequence, every frame): as long as the
// current step's waits are over, stops its clip and starts the next step; past the last step,
// ends the sequence (SkipRemainingSteps then has nothing left to play).
void RunStepSequence(StepSequence* self)
{
    if (self->stepIndex < self->stepCount) {
        for (;;) {
            if (TestStepWaitConditions(self) != 0) {
                return;
            }
            if (self->animationPlayer != 0) {
                StopAnimationPlayer(self->animationPlayer);
                self->animationPlayer = 0;
            }
            s32 index = ++self->stepIndex;
            if (!(index < self->stepCount)) {
                break;
            }
            StartSequenceStep(self, (SequenceMessage*)&self->steps[index]);
        }
        SkipRemainingSteps(self);
    }
}

// Shows a waiting sequence (UpdateStepSequence, once no other sequence shows its text): the active
// switched collider takes it (its receiveNode method: Sly raises the Binocucom for a conversation,
// ReceivePlayerNode) if there is one, else the Binocucom screen is given the sequence and pushed on
// the element stack. Pushing the screen starts the sequence running (StartBinocucomScreen).
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host)
{
    if (host != 0) {
        host->desc05()->receiveNode(host, sequence);
    } else {
        g_binocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

// Triggers a step sequence (scripts, gatherers, zones and touched objects call it): not during a
// Master Thief Sprint (the sprint caption's state 2 or more, or its press), while a voice is
// locked, while the screen fades out or while it shows its text already. A sequence not played yet
// starts waiting; one played before is offered as a replay (the replay prompt), except that a
// cutscene whose own played flag is set keeps its state and so never plays again; one of the
// extra played flags set offers the replay too.
void TriggerStepSequence(StepSequence* self)
{
    if (g_timerCaption.state >= 2 || g_timerCaption.pressed != 0)
        return;
    if (IsStreamVoiceLocked() != 0)
        return;
    if (g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT)
        return;
    if (self == g_activeStepSequence)
        return;
    s32 state = SEQUENCE_STATE_WAITING;
    if (*self->playedSlot != 0) {
        state = (self->mode == SEQUENCE_MODE_CUTSCENE) ? self->state : SEQUENCE_STATE_REPLAY_OFFERED;
    } else {
        s32 count = self->extraPlayedSlotCount;
        if (count > 0) {
            for (s32 i = 0; i < count; i++) {
                if (*self->extraPlayedSlots[i] != 0) {
                    state = SEQUENCE_STATE_REPLAY_OFFERED;
                    break;
                }
            }
        }
    }
    SetStepSequenceState(self, state);
}

// Puts the sequence back to idle (a script function), unless it is waiting or running.
void ResetStepSequence(StepSequence* self)
{
    if (self->state != SEQUENCE_STATE_WAITING && self->state != SEQUENCE_STATE_RUNNING) {
        SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
    }
}

// A script function: adds the played flag `kind` (an id 0x33B..0x346) of the level `key` to the
// sequence's extra played slots, at most four; any set counts it as played (TriggerStepSequence).
void AddStepSequencePlayedSlot(StepSequence* self, s32 key, u32 kind)
{
    if ((u32)self->extraPlayedSlotCount >= sizeof(self->extraPlayedSlots) / sizeof(self->extraPlayedSlots[0])) return;
    void* level = GetLevelRecord(key);
    if (!level) return;
    s32* slot = (s32*)GetSequencePlayedSlot(level, kind);
    if (!slot) return;
    u32 count = self->extraPlayedSlotCount;
    self->extraPlayedSlots[count] = slot;
    self->extraPlayedSlotCount = count + 1;
}

// The file's .data, 0x261D08 to 0x261D3C: the globals its functions read.
u16 g_stepWaitButtonMasks[16] = {0x40,0x40,0x80,0x20,0x10,4,1,8,2,0,0,0,0,0,0,0};
u8 g_stepWaitButtonGlyphs[16] = {0x58,0x58,0x53,0x4F,0x54,0x4C,0x6C,0x52,0x72,0x28,0x29,0x28,0x28,0x58,0,0};
// The number of step sequences other than framed captions waiting to show (SetStepSequenceState);
// ControlPlayer blanks Sly's pad while it is above 0.
s32 g_waitingSequenceCount = 0;
