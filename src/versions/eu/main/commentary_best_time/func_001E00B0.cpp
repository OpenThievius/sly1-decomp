// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields sit 0x310 bytes later (0x570..0x57C), and the credits are set with
// SetScreenElementByteText (func_eu_001AB238) where US calls the setText slot.
void SetScreenElementByteText(PalScreenElement* q, void* p);
void UpdateScreenElementSlide(PalScreenElement* q);
void SetScreenElementHoldTime(PalScreenElement* q, f32 v);
void SetBestTimeState(PalSprintCaption* self, s32 n);
void SetTimerRate(PalTimerElement* q, f32 v);

// The per-frame update of the sprint caption, as US's UpdateBestTimeState.
void UpdateBestTimeState(PalSprintCaption* self)
{
    UpdateScreenElementSlide(self);
    switch (self->state) {
    // Off and available: L1 starts the bonus commentary and shows the level's credits; the prompt
    // goes away after five seconds of play.
    case 0:
    case 1:
    {
        if (self->pressed != 0) {
        if (g_padRecord.flags & 4) {
            ClearPadPressedBits(&g_padRecord, 4);
            StartLockedStreamVoice((KeyRecord*)g_currentWorld->commentaryRecord);
            if (g_currentWorld->creditsText != 0) {
                SetScreenElementHoldTime(self, 15.0f);
                SetScreenElementByteText(self, g_currentWorld->creditsText);
            } else {
                self->vt->hide((ScreenElement*)self);
            }
            self->pressed = 0;
        } else if (g_gameTime >= 5.0f) {
            self->vt->hide((ScreenElement*)self);
            self->pressed = 0;
        }
        }
    break;
    }
    // Running: the timer counts down; when it stops the run is over. The best time shows while
    // the run is still ahead of it.
    case 2:
    {
        PalTimerElement* o = (PalTimerElement*)&g_timerElement;
        s32 r;
        if (o->state == 0) {
            SetBestTimeState(self, SPRINT_CAPTION_STATE_FINISHED);
            return;
        }
        SetTimerRate(o, -Power(2.0f, (f32)g_timerRateExponent));
        r = AreMenusAndFadeClear();
        if (r) o->vt->show((ScreenElement*)o); else o->vt->hide((ScreenElement*)o);
        if (g_currentLevel->flags & 8) {
            s32 b = 0;
            if (r && D_002701C4 == 0 && g_currentLevel->sprintBestTimeLeft < ((PalTimerElement*)&g_timerElement)->time) b = 1;
            if (b) g_timerCaption.vt->show(&g_timerCaption); else g_timerCaption.vt->hide(&g_timerCaption);
        }
    }
    break;
    }
}
