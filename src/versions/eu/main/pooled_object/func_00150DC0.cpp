// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the name is a 16-bit string (measured by func_eu_001E3018), and the Binocucom screen's typing
// speed and highlight sit at 0x57C/0x580.

u32 GetWideStringLength(u16* a);
void SetBinocucomTargetZoomPercent(PalBinocucomScreen* a, f32 b);
void SetBinocucomSubject(PalBinocucomScreen* a, BaseObject* b);

void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg)
{
    IdLinkedObject* speaker;
    IdLinkedObject* partner;
    s32 animId;
    BaseObject* anim;
    f32 duration;
    u16* caption;
    switch (msg->type) {
    // Idle: start a pending run when allowed.
    case 0:
        OpenKeyRecord(msg->f4.key);
        self->waitFlags |= 1;
        break;
    // 1: waiting to run, holding the player's control unless in mode 1.
    case 1:
    case 2:
        if (msg->f4.i != -1) {
            speaker = (IdLinkedObject*)FindFirstObjectById(self->world, 0x104, msg->f4.i, self->root ? self->root : self);
        } else {
            speaker = 0;
        }
        if (msg->f8.i != -1) {
            partner = (IdLinkedObject*)FindFirstObjectById(self->world, 0x104, msg->f8.i, self->root ? self->root : self);
        } else {
            partner = 0;
        }
        if (speaker && speaker->link) {
            SetStateWalkerTarget(speaker->link, 0x34C);
        }
        switch (msg->type) {
        case 1:
            SetArcTarget(&g_leftArcElement, speaker);
            SetArcSpecialObject(&g_leftArcElement, partner);
            self->leftSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= 2;
            }
            break;
        case 2:
            SetArcTarget(&g_rightArcElement, speaker);
            SetArcSpecialObject(&g_rightArcElement, partner);
            self->rightSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= 4;
            }
            break;
        default:
            return;
        }
        break;
    // 3: running its steps (camera, voice, volume dip in mode 2).
    case 3:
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
        animId = msg->animationId;
        anim = 0;
        if (animId != -1) {
            anim = FindFirstObjectById(self->world, 2, animId, self);
            self->waitFlags |= 0x10;
        } else {
            if (speaker) {
                anim = FindFirstObjectById(self->world, 1, 0x54A, speaker);
            }
        }
        if (anim) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)anim, (BaseObject*)speaker, 0.0f, 1.0f, 1, &self->animationPlayer);
            AddAnimationPlayerRecordCallback(self->animationPlayer, (PlacedObject**)self);
        }
        caption = (u16*)msg->text;
        if (caption && *caption) {
            (*(PalBinocucomScreen*)&g_binocucomScreen).vt->setText((ScreenElement*)&(*(PalBinocucomScreen*)&g_binocucomScreen), (const char*)caption);
            if (speaker) {
                *(Rgba4*)&(*(PalBinocucomScreen*)&g_binocucomScreen).textColor = speaker->colorBytes;
            } else {
                (*(PalBinocucomScreen*)&g_binocucomScreen).textColor = 0x80808080;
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
            if (0.0f < duration) {
                (*(PalBinocucomScreen*)&g_binocucomScreen).charsPerSecond = (f32)(GetWideStringLength((u16*)msg->text) + 10) / duration;
            } else {
                PalBinocucomScreen* captionBox = &(*(PalBinocucomScreen*)&g_binocucomScreen);
                captionBox->charsPerSecond = 15.0f;
            }
            self->waitFlags |= 0x20;
        }
        if (msg->f4.f >= 0.0f) {
            SetBinocucomTargetZoomPercent(&(*(PalBinocucomScreen*)&g_binocucomScreen), msg->f4.f + 1.0f);
            self->waitFlags |= 0x40;
        }
        if (msg->f8.f >= 0.0f) {
            self->waitFlags |= 0x80;
            self->waitDeadline = g_gameClock.time + msg->f8.f;
        }
        if (msg->subjectId != -1) {
            BaseObject* subject = FindFirstObjectById(self->world, 0x104, msg->subjectId, self->root ? self->root : self);
            SetBinocucomSubject(&(*(PalBinocucomScreen*)&g_binocucomScreen), subject);
        }
        if (msg->anchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, msg->anchorId, 0);
        } else if (self->cameraAnchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
        } else {
            g_camera->targetController.anchorObject = 0;
        }
        if (msg->waitsForKey) {
            self->waitFlags |= 0x100;
            self->waitKey = msg->waitKey;
        }
        self->waitFlags |= 8;
        break;
    case 4: {
        void* payload = &msg->f4;
        TriggerScriptEvent(self, 0x10, 1, &payload);
        break;
    }
    // 5: showing its hint glyph.
    case 5:
        ShowCountedScreenElement(self->world);
        break;
    case 6:
        HideCountedScreenElement(self->world);
        break;
    case 7:
        QueueMovie(&g_moviePlayer, msg->f4.p);
        break;
    }
}
