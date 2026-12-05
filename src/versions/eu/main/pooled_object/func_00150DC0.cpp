// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the caption is a 16-bit string (measured by GetWideStringLength, func_eu_001E3018), and the
// Binocucom screen's typing speed and text colour sit at 0x57C/0x580 (its PAL layout).

u32 GetWideStringLength(u16* a);
void SetBinocucomTargetZoomPercent(PalBinocucomScreen* a, f32 b);
void SetBinocucomSubject(PalBinocucomScreen* a, BaseObject* b);

// The Binocucom screen in its PAL layout.
#define g_palBinocucomScreen (*(PalBinocucomScreen*)&g_binocucomScreen)

// Starts one step of a step sequence; see the US definition for what each step type does.
void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg)
{
    IdLinkedObject* speaker;
    IdLinkedObject* partner;
    s32 animationId;
    BaseObject* animation;
    f32 duration;
    u16* caption;
    switch (msg->type) {
    case STEP_OPEN_KEY_RECORD:
        OpenKeyRecord(msg->f4.key);
        self->waitFlags |= STEP_WAIT_VOICE_PENDING;
        break;
    case STEP_LEFT_SPEAKER:
    case STEP_RIGHT_SPEAKER:
        if (msg->f4.i != -1) {
            speaker = (IdLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, msg->f4.i, StepSearchScope(self));
        } else {
            speaker = 0;
        }
        if (msg->f8.i != -1) {
            partner = (IdLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, msg->f8.i, StepSearchScope(self));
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
        // The caption, typed in the speaker's colour so that it ends with the clip or the duration.
        caption = (u16*)msg->text;
        if (caption && *caption) {
            g_palBinocucomScreen.vt->setText((ScreenElement*)&g_palBinocucomScreen, (const char*)caption);
            if (speaker) {
                *(Rgba4*)&g_palBinocucomScreen.textColor = speaker->colorBytes;
            } else {
                g_palBinocucomScreen.textColor = CAPTION_DEFAULT_COLOR;
            }
            if (self->animationPlayer) {
                if (msg->animationId == -1) {
                    duration = msg->f8.f;
                } else {
                    duration = self->animationPlayer->anim->length;
                }
            } else {
                duration = msg->f8.f;
            }
            // A pointer to the screen in the second branch only: written alike in both, or with
            // none, GCC keeps the screen's address in another register than retail.
            if (0.0f < duration) {
                g_palBinocucomScreen.charsPerSecond = (f32)(GetWideStringLength((u16*)msg->text) + CAPTION_TYPING_SLACK) / duration;
            } else {
                PalBinocucomScreen* captionBox = &g_palBinocucomScreen;
                captionBox->charsPerSecond = CAPTION_DEFAULT_CHARS_PER_SECOND;
            }
            self->waitFlags |= STEP_WAIT_TEXT;
        }
        // The zoom (f4 percent) and the time limit (f8 seconds), when given.
        if (msg->f4.f >= 0.0f) {
            SetBinocucomTargetZoomPercent(&g_palBinocucomScreen, msg->f4.f + 1.0f);
            self->waitFlags |= STEP_WAIT_ZOOM;
        }
        if (msg->f8.f >= 0.0f) {
            self->waitFlags |= STEP_WAIT_DEADLINE;
            self->waitDeadline = g_gameClock.time + msg->f8.f;
        }
        // What the Binocucom looks at, and what the camera is anchored to.
        if (msg->subjectId != -1) {
            BaseObject* subject = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, msg->subjectId, StepSearchScope(self));
            SetBinocucomSubject(&g_palBinocucomScreen, subject);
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
        void* payload = &msg->f4;
        TriggerScriptEvent(self, SCRIPT_EVENT_STEP, 1, &payload);
        break;
    }
    case STEP_SHOW_COUNTER:
        ShowCountedScreenElement(self->world);
        break;
    case STEP_HIDE_COUNTER:
        HideCountedScreenElement(self->world);
        break;
    case STEP_MOVIE:
        QueueMovie(&g_moviePlayer, msg->f4.p);
        break;
    }
}
