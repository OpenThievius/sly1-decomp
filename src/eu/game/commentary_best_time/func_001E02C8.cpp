// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields sit 0x310 bytes later (0x568..0x57C); the best-time text is a translated label
// (text id 0xAB) followed by the formatted time, built in a 16-bit string on the stack, and the
// opening line is text id 0xA9.
const char* GetTextTableEntry(s32 id);
void* CopyWideString(void* dst, const u16* src);
u16* AppendStringToWide(u16* dst, const u8* src);
s32 FormatToString(char* dst, const char* fmt, ...);
void SetScreenElementHoldTime(ScreenElement* element, f32 seconds);

// Changes the state of the sprint caption, as US's SetBestTimeState.
void SetBestTimeState(SprintCaption* self, s32 newState)
{
    if (self->state == newState) {
        return;
    }
    // Leaving the old state.
    switch (self->state) {
    case SPRINT_CAPTION_STATE_AVAILABLE:
        if (self->pressed != 0) {
            self->vt->hide((ScreenElement*)self);
            self->pressed = 0;
        }
        break;
    case SPRINT_CAPTION_STATE_RUNNING:
        StopTimer(&g_timerElement);
        g_timerElement.vt->hide(&g_timerElement);
        self->vt->hide((ScreenElement*)self);
        break;
    }
    // Entering the new one.
    switch (newState) {
    // Running: no charms, the countdown starts, and the caption shows the best time or the start
    // message.
    case SPRINT_CAPTION_STATE_RUNNING: {
        StartSoundEffect(SOUND_SPRINT_START, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        SetLuckyCharms(0);
        PopActiveSequenceElement(g_currentWorld);
        StartTimer(&g_timerElement, g_currentWorld->timerDuration + 0.99f);
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_timerRateExponent));
        SetTimerLimit(&g_timerElement, 0.0f, 0);
        StartTimerCounting(&g_timerElement);
        LevelRecord* level = g_currentLevel;
        if (level->flags & LEVEL_FLAG_SPRINT) {
            char time[32];
            u16 text[128];
            f32 bestTimeLeft = level->sprintBestTimeLeft;
            if (bestTimeLeft < 1.0f) {
                FormatToString(time, " &10.%d", (s32)(bestTimeLeft * 10.0f));
            } else {
                s32 wholeSeconds = (s32)bestTimeLeft;
                s32 minutes = wholeSeconds / 60;
                s32 seconds = wholeSeconds % 60;
                FormatToString(time, " &1%d:%02d", minutes, seconds);
            }
            CopyWideString(text, (const u16*)GetTextTableEntry(0xAB));
            AppendStringToWide(text, (u8*)time);
            SetScreenElementHoldTime(self, 0.0f);
            self->vt->setText((ScreenElement*)self, (const char*)text);
        } else {
            SetScreenElementHoldTime(self, 5.0f);
            self->vt->setText((ScreenElement*)self, GetTextTableEntry(0xA9));
        }
        self->vt->show((ScreenElement*)self);
        break;
    }
    // Finished: time left beats the sprint (first time: count it, maybe unlock the reward),
    // a better time is kept and saved; no time left is a fail. The pause menu tells the outcome.
    case SPRINT_CAPTION_STATE_FINISHED: {
        TimerElement* timer = (TimerElement*)&g_timerElement;
        s32 page;
        f32 timeLeft = timer->time;
        if (0.0f < timeLeft) {
            LevelRecord* level = g_currentLevel;
            if (level->flags & LEVEL_FLAG_SPRINT) {
                if (level->sprintBestTimeLeft < timeLeft) {
                    level->sprintBestTimeLeft = timeLeft;
                    page = PAUSE_MENU_PAGE_SPRINT_NEW_BEST;
                    StartMemoryCardSave(&g_memoryCard);
                } else {
                    page = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
                }
            } else {
                page = PAUSE_MENU_PAGE_SPRINT_BEATEN;
                level->flags |= LEVEL_FLAG_SPRINT;
                level->sprintBestTimeLeft = timer->time;
                g_currentEpisode->sprintsBeaten++;
                if (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) {
                    UnlockGoalRewards(LEVEL_FLAG_SPRINT);
                    StartMemoryCardSave(&g_memoryCard);
                }
            }
        } else {
            page = PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED;
            if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
                page = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
            }
        }
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, page);
        break;
    }
    }
    self->state = newState;
    self->stateSince = *self->clock;
    if (newState == SPRINT_CAPTION_STATE_RUNNING) {
        RemoveLuckyCharmPickups(g_currentWorld);
    }
    self->active = (self->state != SPRINT_CAPTION_STATE_OFF);
}
