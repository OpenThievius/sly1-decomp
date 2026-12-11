// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields sit 0x310 bytes later (0x570..0x57C), and the credits are set with
// SetScreenElementByteText (func_eu_001AB238) where US calls the setText slot.
void SetScreenElementByteText(ScreenElement* self, const char* s);
void UpdateScreenElementSlide(ScreenElement* element);
void SetScreenElementHoldTime(ScreenElement* element, f32 seconds);
void SetBestTimeState(SprintCaption* self, s32 newState);
void SetTimerRate(TimerElement* timer, f32 rate);

// The per-frame update of the sprint caption, as US's UpdateBestTimeState.
void UpdateBestTimeState(SprintCaption* self)
{
    UpdateScreenElementSlide(self);
    switch (self->state) {
    // Off and available: L1 starts the bonus commentary and shows the level's credits; the prompt
    // goes away after five seconds of play.
    case SPRINT_CAPTION_STATE_OFF:
    case SPRINT_CAPTION_STATE_AVAILABLE:
    {
        if (self->pressed == 0) {
            break;
        }
        if (g_padRecord.flags & PAD_BUTTON_L1) {
            ClearPadPressedBits(&g_padRecord, PAD_BUTTON_L1);
            StartLockedStreamVoice((KeyRecord*)g_currentWorld->commentaryRecord);
            if (g_currentWorld->creditsText != 0) {
                SetScreenElementHoldTime(self, 15.0f);
                SetScreenElementByteText(self, (const char*)g_currentWorld->creditsText);
            } else {
                self->vt->hide((ScreenElement*)self);
            }
            self->pressed = 0;
        } else if (g_gameTime >= 5.0f) {
            self->vt->hide((ScreenElement*)self);
            self->pressed = 0;
        }
        break;
    }
    // Running: the timer counts down; when it stops the run is over. The best time shows while
    // the run is still ahead of it.
    case SPRINT_CAPTION_STATE_RUNNING:
    {
        TimerElement* timer = (TimerElement*)&g_timerElement;
        s32 visible;
        if (timer->state == 0) {
            SetBestTimeState(self, SPRINT_CAPTION_STATE_FINISHED);
            return;
        }
        SetTimerRate(timer, -Power(2.0f, (f32)g_timerRateExponent));
        visible = AreMenusAndFadeClear();
        if (visible) {
            timer->vt->show((ScreenElement*)timer);
        } else {
            timer->vt->hide((ScreenElement*)timer);
        }
        if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
            s32 showBest = 0;
            if (visible && g_pauseMenuOpen == 0 && g_currentLevel->sprintBestTimeLeft < ((TimerElement*)&g_timerElement)->time) {
                showBest = 1;
            }
            if (showBest) {
                g_timerCaption.vt->show(&g_timerCaption);
            } else {
                g_timerCaption.vt->hide(&g_timerCaption);
            }
        }
        break;
    }
    }
}
