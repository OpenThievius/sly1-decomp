// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the name is a 16-bit string (measured by func_eu_001E3018), and the caption box's typing
// speed and highlight sit at 0x57C/0x580.

u32 GetWideStringLength(u16* a);
void SetTextPanelValuePercent(PalCaptionBox* a, f32 b);
void SetTextPanelSubject(PalCaptionBox* a, BaseObject* b);

void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg)
{
    IdLinkedObject* s2;
    IdLinkedObject* s4;
    s32 a2;
    BaseObject* a0;
    f32 f20;
    u16* nm;
    switch (msg->type) {
    case 0:
        OpenKeyRecord(msg->f4.key);
        self->waitFlags |= 1;
        break;
    case 1:
    case 2:
        if (msg->f4.i != -1) {
            s2 = (IdLinkedObject*)FindFirstObjectById(self->world, 0x104, msg->f4.i, self->root ? self->root : self);
        } else {
            s2 = 0;
        }
        if (msg->f8.i != -1) {
            s4 = (IdLinkedObject*)FindFirstObjectById(self->world, 0x104, msg->f8.i, self->root ? self->root : self);
        } else {
            s4 = 0;
        }
        if (s2 && s2->link) {
            SetStateWalkerTarget(s2->link, 0x34C);
        }
        switch (msg->type) {
        case 1:
            SetArcTarget(&g_leftArcElement, s2);
            SetArcSpecialObject(&g_leftArcElement, s4);
            self->leftSpeaker = s2;
            if (s2) {
                self->waitFlags |= 2;
            }
            break;
        case 2:
            SetArcTarget(&g_rightArcElement, s2);
            SetArcSpecialObject(&g_rightArcElement, s4);
            self->rightSpeaker = s2;
            if (s2) {
                self->waitFlags |= 4;
            }
            break;
        default:
            return;
        }
        break;
    case 3:
        if (self->leftSpeaker && MatchesObjectId(self->leftSpeaker, msg->speakerId)) {
            s2 = self->leftSpeaker;
            SetArcFade(&g_leftArcElement, 1);
            SetArcFade(&g_rightArcElement, 0);
        } else if (self->rightSpeaker && MatchesObjectId(self->rightSpeaker, msg->speakerId)) {
            s2 = self->rightSpeaker;
            SetArcFade(&g_rightArcElement, 1);
            SetArcFade(&g_leftArcElement, 0);
        } else {
            s2 = 0;
        }
        a2 = msg->animationId;
        a0 = 0;
        if (a2 != -1) {
            a0 = FindFirstObjectById(self->world, 2, a2, self);
            self->waitFlags |= 0x10;
        } else {
            if (s2) {
                a0 = FindFirstObjectById(self->world, 1, 0x54A, s2);
            }
        }
        if (a0) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)a0, (BaseObject*)s2, 0.0f, 1.0f, 1, &self->player2F8);
            AddAnimationPlayerRecordCallback(self->player2F8, (PlacedObject**)self);
        }
        nm = (u16*)msg->text;
        if (nm && *nm) {
            (*(PalCaptionBox*)&g_typedTextCaptionBox).vt->setText((ScreenElement*)&(*(PalCaptionBox*)&g_typedTextCaptionBox), (const char*)nm);
            if (s2) {
                *(Rgba4*)&(*(PalCaptionBox*)&g_typedTextCaptionBox).highlight = s2->colorBytes;
            } else {
                (*(PalCaptionBox*)&g_typedTextCaptionBox).highlight = 0x80808080;
            }
            if (self->player2F8) {
                if (msg->animationId == -1) {
                    f20 = msg->f8.f;
                } else {
                    f20 = self->player2F8->anim->length;
                }
            } else {
                f20 = msg->f8.f;
            }
            if (0.0f < f20) {
                (*(PalCaptionBox*)&g_typedTextCaptionBox).charsPerSecond = (f32)(GetWideStringLength((u16*)msg->text) + 10) / f20;
            } else {
                PalCaptionBox* h3 = &(*(PalCaptionBox*)&g_typedTextCaptionBox);
                h3->charsPerSecond = 15.0f;
            }
            self->waitFlags |= 0x20;
        }
        if (msg->f4.f >= 0.0f) {
            SetTextPanelValuePercent(&(*(PalCaptionBox*)&g_typedTextCaptionBox), msg->f4.f + 1.0f);
            self->waitFlags |= 0x40;
        }
        if (msg->f8.f >= 0.0f) {
            self->waitFlags |= 0x80;
            self->waitDeadline = g_gameClock.time + msg->f8.f;
        }
        if (msg->subjectId != -1) {
            BaseObject* r = FindFirstObjectById(self->world, 0x104, msg->subjectId, self->root ? self->root : self);
            SetTextPanelSubject(&(*(PalCaptionBox*)&g_typedTextCaptionBox), r);
        }
        if (msg->anchorId != -1) {
            g_camera->ctl460.anchorObject = FindFirstObjectByIdMode4(self->world, msg->anchorId, 0);
        } else if (self->second300 != -1) {
            g_camera->ctl460.anchorObject = FindFirstObjectByIdMode4(self->world, self->second300, 0);
        } else {
            g_camera->ctl460.anchorObject = 0;
        }
        if (msg->waitsForKey) {
            self->waitFlags |= 0x100;
            self->waitKey = msg->waitKey;
        }
        self->waitFlags |= 8;
        break;
    case 4: {
        void* tmp = &msg->f4;
        TriggerScriptEvent(self, 0x10, 1, &tmp);
        break;
    }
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
