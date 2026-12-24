// SPDX-License-Identifier: CC0-1.0
// The step sequence, which plays the game's talk scenes step by step (step_sequence.h).
#include "common.h"
#include "sound_volume_channel.h"
#include "caption_speaker.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "player_state.h"
#include "animation.h"
#include "pose_source.h"
#include "camera.h"
#include "step_sequence.h"
#include "player.h"
#include "game_progress.h"
#include "pad_record.h"
#include "object_finder.h"
#include "functions/portrait_window.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/movie_player.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "binocucom.h"
#include "portrait_window.h"
#include "screen_element.h"
#include "sprint_caption.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/binocucom.h"
#include "functions/controllable.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/element_stack.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/object_finder.h"
#include "functions/string_helpers.h"
#include "functions/game_clock.h"
#include "functions/memory_set.h"
#include "functions/pad_input.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/screen_fade.h"
#include "functions/step_sequence.h"
#include "libm.h"
#include "level_data_ids.h"
#include "unaligned_word.h"

// How long a sequence waits while it may not start, or a replay is offered.
#define SEQUENCE_WAIT_TIMEOUT 5.0f
// How loud the effects and the music are under a cutscene that dims them.
#define SEQUENCE_DIMMED_VOLUME 0.6f

void InitStepSequence(StepSequence* self)
{
    InitPlacedObject(self);
    self->flags |= PLACED_FLAG_HIDDEN;
    self->cameraAnchorId = OBJECT_ID_NONE;
    self->playedSlotIndex = -1;
}

void LoadStepSequence(StepSequence* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadSequenceSteps(self, stream, &self->stepCount, &self->steps);
}

void ReadSequenceSteps(StepSequence* self, BufferedStream* stream, s32* outCount, SequenceStep** outSteps)
{
    *outCount = ReadStreamS8(stream);
    *outSteps = (SequenceStep*)AllocateZeroedFrontMemory(*outCount * sizeof(SequenceStep));
    for (s32 i = 0; i < *outCount; i++) {
        SequenceStep* step = &(*outSteps)[i];
        step->type = ReadStreamS8(stream);
        switch (step->type) {
        case STEP_START_VOICE:
        case STEP_MOVIE:
            ReadOptionalDiscFileKey(stream, &step->key);
            break;
        case STEP_LEFT_SPEAKER:
        case STEP_RIGHT_SPEAKER:
            step->portraitId = ReadStreamS16(stream);
            step->bodyId = ReadStreamS16(stream);
            break;
        case STEP_LINE:
            step->zoomPercent = ReadStreamFloat(stream);
            step->duration = ReadStreamFloat(stream);
            step->waitsForKey = ReadStreamU8(stream);
            step->waitKey = ReadStreamU8(stream);
            step->speakerId = ReadStreamS16(stream);
            step->animationId = ReadStreamS16(stream);
            step->subjectId = ReadStreamS16(stream);
            step->anchorId = ReadStreamS16(stream);
#ifdef VERSION_EU
            ReadStreamWideString(stream, &step->text);
#else
            ReadStreamString(stream, &step->text);
#endif
            break;
        case STEP_SCRIPT_EVENT:
            step->eventValue = ReadStreamS16(stream);
            break;
        }
    }
}

// Finds the flag that remembers whether the sequence has been played. The level's saved progress keeps it for the
// ids it has a place for (GetSequencePlayedSlot); the other sequences keep it themselves.
void StartStepSequence(StepSequence* self)
{
    StartPlacedObject(self);
    if (self->playedSlotIndex == -1) {
        self->playedSlotIndex = self->id;
    }
    self->playedSlot = GetSequencePlayedSlot(g_currentLevel, self->playedSlotIndex);
    if (!self->playedSlot) {
        self->playedSlot = &self->ownPlayedSlot;
    }
}

void SetStepSequenceFramedCaptionMode(StepSequence* self)
{
    self->mode = SEQUENCE_MODE_FRAMED_CAPTION;
}

void SetStepSequenceCutsceneMode(StepSequence* self)
{
    self->mode = SEQUENCE_MODE_CUTSCENE;
}

void GetStepSequencePlayed(StepSequence* self, s32* value)
{
    *value = *self->playedSlot;
}

void SetStepSequencePlayed(StepSequence* self, s32 value)
{
    *self->playedSlot = value;
}

void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 previous = self->state;
    if (next == previous) {
        return;
    }
    switch (previous) {
    case SEQUENCE_STATE_REPLAY_OFFERED:
        if (g_replayPromptElement.owner == self) {
            g_replayPromptElement.owner = NULL;
        }
        break;
    case SEQUENCE_STATE_WAITING:
        if (self->mode != SEQUENCE_MODE_FRAMED_CAPTION) {
            g_waitingSequenceCount--;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        // Undo all that running took from the game.
        *self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, SCRIPT_EVENT_SEQUENCE_ENDED, 0, NULL);
        if (self->mode == SEQUENCE_MODE_CUTSCENE) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_PRIORITY_TARGET, &g_camera->targetController, NULL, NULL);
            ReleasePadSelectFlag(g_currentWorld);
        }
        PopTargetCameraMode(&g_camera->targetController);
        if ((self->waitFlags & STEP_WAIT_ANIMATION) != 0 && self->animationPlayer) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == SEQUENCE_MODE_CUTSCENE && self->dimsVolume != 0) {
            SetVolumeChannelFactor(VOLUME_ROW_SEQUENCE_DIM, VOLUME_CHANNEL_EFFECTS, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_SEQUENCE_DIM, VOLUME_CHANNEL_MUSIC, 1.0f);
        }
        break;
    case SEQUENCE_STATE_CLOSING: {
        BinocucomScreen* screen = &g_binocucomScreen;
        STORE_POINTER(&screen->sequence, NULL);
        SetBinocucomState(screen, BINOCUCOM_STATE_OFF);
        break;
    }
    }
    switch (next) {
    case SEQUENCE_STATE_REPLAY_OFFERED:
        if (g_replayPromptElement.owner) {
            SetStepSequenceState(g_replayPromptElement.owner, SEQUENCE_STATE_IDLE);
        }
        g_replayPromptElement.owner = self;
        break;
    case SEQUENCE_STATE_WAITING:
        if (self->mode != SEQUENCE_MODE_FRAMED_CAPTION) {
            g_waitingSequenceCount++;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == SEQUENCE_MODE_CUTSCENE) {
            PushTargetCameraMode(&g_camera->targetController, TARGET_CAMERA_MODE_CLOSE_UP);
            PushCameraController(g_camera, CAMERA_PRIORITY_TARGET, &g_camera->targetController, NULL, NULL);
            AcquirePadSelectFlag(g_currentWorld);
            SetBinocucomSubject(&g_binocucomScreen, NULL);
            if (self->dimsVolume != 0) {
                SetVolumeChannelFactor(VOLUME_ROW_SEQUENCE_DIM, VOLUME_CHANNEL_EFFECTS, SEQUENCE_DIMMED_VOLUME);
                SetVolumeChannelFactor(VOLUME_ROW_SEQUENCE_DIM, VOLUME_CHANNEL_MUSIC, SEQUENCE_DIMMED_VOLUME);
            }
        } else {
            PushTargetCameraMode(&g_camera->targetController, TARGET_CAMERA_MODE_LOOK_AT);
            if (self->mode == SEQUENCE_MODE_CONVERSATION) {
                if (self->cameraAnchorId != OBJECT_ID_NONE) {
                    g_camera->targetController.anchorObject = FindNearestObjectById(self->world, self->cameraAnchorId, NULL);
                } else {
                    g_camera->targetController.anchorObject = NULL;
                }
            }
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        SetPortraitSpeaker(&g_leftPortrait, NULL);
        SetPortraitSpeakerBody(&g_leftPortrait, NULL);
        SetPortraitSpeaker(&g_rightPortrait, NULL);
        SetPortraitSpeakerBody(&g_rightPortrait, NULL);
        break;
    }
    self->state = next;
    self->stateTime = g_gameClock.time;
}

// Takes the sequence through its states by what Sly can attend to. A Master Thief Sprint, the bonus
// commentary or a fade-out calls off one that has not begun.
void UpdateStepSequence(StepSequence* self, f32 dt)
{
    SequencePermissions permissions;

    UpdatePlacedObject(self, dt);
    if (g_sprintCaption.state >= SPRINT_CAPTION_STATE_RUNNING || g_sprintCaption.commentaryPrompt != 0 || IsStreamVoiceLocked()
        || g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT) {
        switch (self->state) {
        case SEQUENCE_STATE_WAITING:
        case SEQUENCE_STATE_REPLAY_OFFERED:
        case SEQUENCE_STATE_REPLAY_HIDDEN:
            SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
            return;
        }
    }
    FillMemory(&permissions, 0, sizeof(permissions));
    Controllable* host = GetActiveControllable();
    if (IsTopCameraController(&g_camera->idleController)) {
        permissions.canStart = 0;
        permissions.canOfferReplay = 0;
    } else if (host) {
        host->descriptor()->getSequencePermissions(host, self, &permissions);
    } else {
        permissions.canStart = 1;
    }
    s32 nextState = self->state;
    switch (nextState) {
    case SEQUENCE_STATE_IDLE:
        if (self->startPending != 0 && g_screenFade.mode == SCREEN_FADE_MODE_IDLE && permissions.canStart != 0) {
            self->startPending = 0;
            TriggerStepSequence(self);
            nextState = self->state;
        }
        break;
    case SEQUENCE_STATE_REPLAY_OFFERED:
        if (permissions.canOfferReplay == 0) {
            nextState = SEQUENCE_STATE_REPLAY_HIDDEN;
        } else if (g_gameClock.time - self->stateTime >= SEQUENCE_WAIT_TIMEOUT) {
            nextState = SEQUENCE_STATE_IDLE;
        }
        break;
    case SEQUENCE_STATE_REPLAY_HIDDEN:
        if (permissions.canOfferReplay != 0) {
            nextState = SEQUENCE_STATE_REPLAY_OFFERED;
        } else if (g_gameClock.time - self->stateTime >= SEQUENCE_WAIT_TIMEOUT) {
            nextState = SEQUENCE_STATE_IDLE;
        }
        break;
    case SEQUENCE_STATE_WAITING:
        // A sequence already running is cut short, unless it blocks that.
        if (permissions.canStart != 0) {
            StepSequence* active = g_binocucomScreen.sequence;
            if (!active) {
                ShowStepSequenceText(self, host);
                nextState = self->state;
            } else if (active != self && active->interruptBlocked == 0 && active->state == SEQUENCE_STATE_RUNNING) {
                SkipRemainingSteps(active);
            }
        } else if (g_gameClock.time - self->stateTime >= SEQUENCE_WAIT_TIMEOUT) {
            nextState = SEQUENCE_STATE_IDLE;
        }
        break;
    case SEQUENCE_STATE_RUNNING:
        if (self->mode != SEQUENCE_MODE_CUTSCENE
            && (self->stepIndex >= self->stepCount || g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT)) {
            PopStackElement(&g_elementStack);
            nextState = self->state;
        }
        break;
    case SEQUENCE_STATE_CLOSING:
        if (g_leftPortrait.mode == SCREEN_ELEMENT_MODE_HIDDEN && g_rightPortrait.mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            nextState = SEQUENCE_STATE_IDLE;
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

// How far a stick must be pushed for a wait on it.
#define STEP_KEY_STICK_THRESHOLD 0.8f

#define CAPTION_DEFAULT_CHARS_PER_SECOND 15.0f
// How many characters before the end of its line a caption is fully typed.
#define CAPTION_TYPING_SLACK 10

// Returns the object under which a step's speakers and subjects are looked for first.
static inline PlacedObject* GetStepSearchScope(StepSequence* self)
{
    return self->root ? self->root : self;
}

// Returns the object with an id that is nearest to the search scope in the object tree, attached or not; null for
// OBJECT_ID_NONE.
static inline BaseObject* FindStepObject(StepSequence* self, s32 id)
{
    return id != OBJECT_ID_NONE ? FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, id,
                                                      GetStepSearchScope(self))
                                : NULL;
}

// Starts a step that brings a speaker, or none, into its portrait.
static inline void StartSpeakerStep(StepSequence* self, SequenceStep* step)
{
    CaptionSpeaker* speaker = (CaptionSpeaker*)FindStepObject(self, step->portraitId);
    PlacedObject* body = (PlacedObject*)FindStepObject(self, step->bodyId);
    if (speaker && speaker->stateWalker) {
        SetStateWalkerTarget(speaker->stateWalker, SPEAKER_KEY_PORTRAIT);
    }
    switch (step->type) {
    case STEP_LEFT_SPEAKER:
        SetPortraitSpeaker(&g_leftPortrait, speaker);
        SetPortraitSpeakerBody(&g_leftPortrait, body);
        self->leftSpeaker = speaker;
        if (speaker) {
            self->waitFlags |= STEP_WAIT_LEFT_PORTRAIT;
        }
        break;
    case STEP_RIGHT_SPEAKER:
        SetPortraitSpeaker(&g_rightPortrait, speaker);
        SetPortraitSpeakerBody(&g_rightPortrait, body);
        self->rightSpeaker = speaker;
        if (speaker) {
            self->waitFlags |= STEP_WAIT_RIGHT_PORTRAIT;
        }
        break;
    }
}

// Starts a spoken line: who speaks, the animation, the caption, and what the Binocucom and the camera look at.
static inline void StartLineStep(StepSequence* self, SequenceStep* step)
{
    CaptionSpeaker* speaker;
    if (self->leftSpeaker && MatchesObjectId(self->leftSpeaker, step->speakerId)) {
        speaker = self->leftSpeaker;
        SetPortraitSpeaking(&g_leftPortrait, PORTRAIT_SPEAKING);
        SetPortraitSpeaking(&g_rightPortrait, PORTRAIT_LISTENING);
    } else if (self->rightSpeaker && MatchesObjectId(self->rightSpeaker, step->speakerId)) {
        speaker = self->rightSpeaker;
        SetPortraitSpeaking(&g_rightPortrait, PORTRAIT_SPEAKING);
        SetPortraitSpeaking(&g_leftPortrait, PORTRAIT_LISTENING);
    } else {
        speaker = NULL;
    }
    // The step's own animation, or the speaker's for talking.
    BaseObject* animation = NULL;
    if (step->animationId != OBJECT_ID_NONE) {
        animation = FindFirstObjectById(self->world, OBJECT_SEARCH_CHILDREN, step->animationId, self);
        self->waitFlags |= STEP_WAIT_ANIMATION;
    } else if (speaker) {
        animation = FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, SPEAKER_TALK_ANIMATION_ID, speaker);
    }
    if (animation) {
        CreateAnimationPlayerForObject((Animation*)animation, speaker, 0.0f, 1.0f, ANIMATION_PLAYER_FOLLOW_CURVES,
                                       &self->animationPlayer);
        AddAnimationPlayerListener(self->animationPlayer, self);
    }
    GameChar* caption = step->text;
    if (caption && *caption) {
        f32 duration;
        g_binocucomScreen.vt->setText(&g_binocucomScreen, caption);
        if (speaker) {
            g_binocucomScreen.textColor = speaker->color;
        } else {
            g_binocucomScreen.textColor.word = COLOR_UNTINTED;
        }
        if (self->animationPlayer && step->animationId != OBJECT_ID_NONE) {
            duration = self->animationPlayer->anim->length;
        } else {
            duration = step->duration;
        }
        // Typed to end a little before the line.
#ifdef VERSION_EU
        if (duration > 0.0f) {
            g_binocucomScreen.charsPerSecond = (f32)(GetWideStringLength(step->text) + CAPTION_TYPING_SLACK) / duration;
        } else {
            g_binocucomScreen.charsPerSecond = CAPTION_DEFAULT_CHARS_PER_SECOND;
        }
#else
        if (duration > 0.0f) {
            BinocucomScreen* screen = &g_binocucomScreen;
            screen->charsPerSecond = (f32)((u32)GetStringLength(step->text) + CAPTION_TYPING_SLACK) / duration;
        } else {
            BinocucomScreen* screen = &g_binocucomScreen;
            screen->charsPerSecond = CAPTION_DEFAULT_CHARS_PER_SECOND;
        }
#endif
        self->waitFlags |= STEP_WAIT_TEXT;
    }
    if (step->zoomPercent >= 0.0f) {
        SetBinocucomTargetZoomPercent(&g_binocucomScreen, step->zoomPercent + 1.0f);
        self->waitFlags |= STEP_WAIT_ZOOM;
    }
    if (step->duration >= 0.0f) {
        self->waitFlags |= STEP_WAIT_DEADLINE;
        self->waitDeadline = g_gameClock.time + step->duration;
    }
    if (step->subjectId != OBJECT_ID_NONE) {
        PlacedObject* subject = (PlacedObject*)FindStepObject(self, step->subjectId);
        SetBinocucomSubject(&g_binocucomScreen, subject);
    }
    if (step->anchorId != OBJECT_ID_NONE) {
        g_camera->targetController.anchorObject = FindNearestObjectById(self->world, step->anchorId, NULL);
    } else if (self->cameraAnchorId != OBJECT_ID_NONE) {
        g_camera->targetController.anchorObject = FindNearestObjectById(self->world, self->cameraAnchorId, NULL);
    } else {
        g_camera->targetController.anchorObject = NULL;
    }
    if (step->waitsForKey) {
        self->waitFlags |= STEP_WAIT_KEY;
        self->waitKey = step->waitKey;
    }
    self->waitFlags |= STEP_WAIT_VOICE;
}

// Tells the script of a STEP_SCRIPT_EVENT step, with the step's value.
static inline void SendStepScriptEvent(StepSequence* self, SequenceStep* step)
{
    s32* value = &step->eventValue;
    TriggerScriptEvent(self, SCRIPT_EVENT_STEP, 1, &value);
}

// Starts a step, and notes in waitFlags what must end before the next.
void StartSequenceStep(StepSequence* self, SequenceStep* step)
{
    switch (step->type) {
    case STEP_START_VOICE:
        StartStreamVoice(step->key);
        self->waitFlags |= STEP_WAIT_VOICE_PENDING;
        break;
    case STEP_LEFT_SPEAKER:
    case STEP_RIGHT_SPEAKER:
        StartSpeakerStep(self, step);
        break;
    case STEP_LINE:
        StartLineStep(self, step);
        break;
    case STEP_SCRIPT_EVENT:
        SendStepScriptEvent(self, step);
        break;
    case STEP_SHOW_LETTERBOX:
        ShowLetterbox(self->world);
        break;
    case STEP_HIDE_LETTERBOX:
        HideLetterbox(self->world);
        break;
    case STEP_MOVIE:
        QueueMovie(&g_moviePlayer, step->key);
        break;
    }
}

void HandleStepSequenceNotification(StepSequence* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    if (kind == OBJECT_NOTIFY_ANIMATION_STOPPED && arg == self->animationPlayer) {
        self->animationPlayer = NULL;
    }
}

// Returns the step after the current one, or null at the last.
static inline SequenceStep* GetNextSequenceStep(StepSequence* self)
{
    return self->stepIndex < self->stepCount - 1 ? &self->steps[self->stepIndex + 1] : NULL;
}

// Returns whether the player has done what a wait key (StepWaitKey) asks for.
static inline s32 IsStepKeyDone(PadRecord* pad, s32 key)
{
    s32 done = 0;
    switch (key) {
    case STEP_KEY_LEFT_STICK:
        if (pad->leftStick.magnitude > STEP_KEY_STICK_THRESHOLD) {
            done = 1;
        }
        break;
    case STEP_KEY_RIGHT_STICK:
        if (pad->rightStick.magnitude > STEP_KEY_STICK_THRESHOLD) {
            done = 1;
        }
        break;
    case STEP_KEY_STICK_X:
        if (fabsf(pad->leftStick.x) > STEP_KEY_STICK_THRESHOLD) {
            done = 1;
        }
        break;
    case STEP_KEY_STICK_Y:
        if (fabsf(pad->leftStick.y) > STEP_KEY_STICK_THRESHOLD) {
            done = 1;
        }
        break;
    case STEP_KEY_DOUBLE_JUMP:
        if (g_player && g_player->state == PLAYER_STATE_AIR) {
            done = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
        }
        break;
    case STEP_KEY_VAULT_OPENED:
        if (g_currentLevel->flags & LEVEL_FLAG_VAULT) {
            done = 1;
        }
        break;
    default:
        done = (pad->pressed & g_stepWaitButtonMasks[key]) != 0;
        break;
    }
    return done;
}

// Drops the waits that are over and returns whether any is left. Two portraits in a row open together.
// The player's turn comes only after the rest, when the screen shows the button.
s32 UpdateStepWaits(StepSequence* self)
{
    u32 flags = self->waitFlags;
    if (flags & STEP_WAIT_LEFT_PORTRAIT) {
        SequenceStep* nextStep = GetNextSequenceStep(self);
        if (nextStep && nextStep->type == STEP_RIGHT_SPEAKER && flags == STEP_WAIT_LEFT_PORTRAIT) {
            return 0;
        }
        if (g_leftPortrait.speaker == self->leftSpeaker && g_leftPortrait.phase == PORTRAIT_PHASE_OPEN) {
            flags &= ~STEP_WAIT_LEFT_PORTRAIT;
        }
    }
    if (flags & STEP_WAIT_RIGHT_PORTRAIT) {
        SequenceStep* nextStep = GetNextSequenceStep(self);
        if (nextStep && nextStep->type == STEP_LEFT_SPEAKER && flags == STEP_WAIT_RIGHT_PORTRAIT) {
            return 0;
        }
        if (g_rightPortrait.speaker == self->rightSpeaker && g_rightPortrait.phase == PORTRAIT_PHASE_OPEN) {
            flags &= ~STEP_WAIT_RIGHT_PORTRAIT;
        }
    }
    if ((flags & STEP_WAIT_VOICE_PENDING) && !CheckStreamVoicePending()) {
        flags &= ~STEP_WAIT_VOICE_PENDING;
    }
    if ((flags & STEP_WAIT_VOICE) && !HasStreamVoice()) {
        flags &= ~STEP_WAIT_VOICE;
    }
    if ((flags & STEP_WAIT_ANIMATION) && !self->animationPlayer) {
        flags &= ~STEP_WAIT_ANIMATION;
    }
    if ((flags & STEP_WAIT_TEXT) && IsBinocucomTextTyped(&g_binocucomScreen)) {
        flags &= ~STEP_WAIT_TEXT;
    }
    if ((flags & STEP_WAIT_ZOOM) && g_camera->targetController.zoomFraction == g_binocucomScreen.targetZoom) {
        flags &= ~STEP_WAIT_ZOOM;
    }
    if ((flags & STEP_WAIT_DEADLINE) && self->waitDeadline <= g_gameClock.time) {
        flags &= ~STEP_WAIT_DEADLINE;
    }
    g_binocucomScreen.buttonGlyph = 0;
    if (flags == STEP_WAIT_KEY) {
        PadRecord* pad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
        s32 key = self->waitKey;
        if (IsStepKeyDone(pad, key)) {
            flags = 0;
        } else {
            g_binocucomScreen.buttonGlyph = g_stepWaitButtonGlyphs[key];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}

// Ends the sequence at once. Of the steps left it plays only what must not be missed: the script's
// events and the letterbox.
void SkipRemainingSteps(StepSequence* self)
{
    if (self->state == SEQUENCE_STATE_CLOSING) {
        return;
    }
    if (self->stepIndex < self->stepCount) {
        for (self->stepIndex++; self->stepIndex < self->stepCount; self->stepIndex++) {
            SequenceStep* step = &self->steps[self->stepIndex];
            switch (step->type) {
            case STEP_START_VOICE:
            case STEP_LEFT_SPEAKER:
            case STEP_RIGHT_SPEAKER:
            case STEP_LINE:
            case STEP_MOVIE:
                break;
            case STEP_SCRIPT_EVENT:
                SendStepScriptEvent(self, step);
                break;
            case STEP_SHOW_LETTERBOX:
                ShowLetterbox(self->world);
                break;
            case STEP_HIDE_LETTERBOX:
                HideLetterbox(self->world);
                break;
            }
        }
    }
    if (self->mode == SEQUENCE_MODE_CUTSCENE) {
        PopStackElement(&g_elementStack);
    }
}

// Starts each step as the last one's waits end.
void RunStepSequence(StepSequence* self)
{
    if (self->stepIndex >= self->stepCount) {
        return;
    }
    for (;;) {
        if (UpdateStepWaits(self)) {
            return;
        }
        StopAndClearAnimationPlayer(&self->animationPlayer);
        self->stepIndex++;
        if (self->stepIndex >= self->stepCount) {
            break;
        }
        StartSequenceStep(self, &self->steps[self->stepIndex]);
    }
    SkipRemainingSteps(self);
}

// Shows the sequence's text, which starts it: through the object the player controls (Sly raises the Binocucom for a
// conversation), or at once when there is none.
void ShowStepSequenceText(StepSequence* sequence, Controllable* host)
{
    if (host) {
        host->descriptor()->showSequence(host, sequence);
    } else {
        g_binocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

// Asks for the sequence. One that has been played before is only offered as a replay, and a cutscene whose own
// slot is marked as played not even that.
void TriggerStepSequence(StepSequence* self)
{
    if (g_sprintCaption.state >= SPRINT_CAPTION_STATE_RUNNING || g_sprintCaption.commentaryPrompt != 0 || IsStreamVoiceLocked()
        || g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT || self == g_binocucomScreen.sequence) {
        return;
    }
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

// Puts the sequence back to idle, unless it is waiting or running.
void ResetStepSequence(StepSequence* self)
{
    if (self->state != SEQUENCE_STATE_WAITING && self->state != SEQUENCE_STATE_RUNNING) {
        SetStepSequenceState(self, SEQUENCE_STATE_IDLE);
    }
}

// Counts the sequence as played once the sequence slotId of another level has been.
void AddStepSequencePlayedSlot(StepSequence* self, s32 levelId, u32 slotId)
{
    if (self->extraPlayedSlotCount >= ARRAY_COUNT(self->extraPlayedSlots)) {
        return;
    }
    LevelProgress* level = GetLevelProgress(levelId);
    if (!level) {
        return;
    }
    s32* slot = GetSequencePlayedSlot(level, slotId);
    if (!slot) {
        return;
    }
    self->extraPlayedSlots[self->extraPlayedSlotCount++] = slot;
}

// The button of each wait key; those from STEP_KEY_LEFT_STICK on have none.
u16 g_stepWaitButtonMasks[] = {
    PAD_BUTTON_CROSS, PAD_BUTTON_CROSS, PAD_BUTTON_SQUARE, PAD_BUTTON_CIRCLE, PAD_BUTTON_TRIANGLE,
    PAD_BUTTON_L1, PAD_BUTTON_L2, PAD_BUTTON_R1, PAD_BUTTON_R2, 0, 0, 0, 0, 0, 0
};
// The letter of the button font that shows each wait key: X S O T the face buttons (Cross, Square, Circle, Triangle),
// L l R r the shoulder buttons, and ( ) the sticks.
u8 g_stepWaitButtonGlyphs[] = { 'X', 'X', 'S', 'O', 'T', 'L', 'l', 'R', 'r', '(', ')', '(', '(', 'X', 0 };
// The sequences waiting for their turn that need Sly's attention; he stands still meanwhile.
s32 g_waitingSequenceCount = 0;
