// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the fields sit 0x310 bytes later (0x568..0x57C); the best-time text is a translated label
// (text id 0xAB) followed by the formatted time, built in a 16-bit string on the stack, and the
// opening line is text id 0xA9.
const char* GetTextTableEntry(s32 id);
u16* CopyWideString(u16* dst, const char* src);
u16* AppendStringToWide(u16* dst, const u8* src);
s32 FormatToString(char* dst, const char* fmt, ...);
void SetScreenElementHoldTime(PalScreenElement* o, f32 v);

// Changes the state of the sprint caption, as US's SetBestTimeState.
void SetBestTimeState(PalSprintCaption* self, s32 n)
{
    if (self->state == n) {
        return;
    }
    // Leaving the old state.
    switch (self->state) {
    case 1:
        if (self->pressed != 0) {
            self->vt->hide((ScreenElement*)self);
            self->pressed = 0;
        }
        break;
    case 2:
        StopTimer(&g_timerElement);
        g_timerElement.vt->hide(&g_timerElement);
        self->vt->hide((ScreenElement*)self);
        break;
    }
    // Entering the new one.
    switch (n) {
    // Running: no charms, the countdown starts, and the caption shows the best time or the start
    // message.
    case 2: {
        f32 zero = 0.0f;
        f32 one = 1.0f;
        StartSoundEffect(0x6D, 0, 0, 0, 3000.0f, 300.0f, one, zero, zero, 0, 0);
        SetLuckyCharms(0);
        PopActiveSequenceElement(g_currentWorld);
        StartTimer(&g_timerElement, g_currentWorld->timerDuration + 0.99f);
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_timerRateExponent));
        SetTimerLimit(&g_timerElement, zero, 0);
        StartTimerCounting(&g_timerElement);
        LevelRecord* cam = g_currentLevel;
        if (cam->flags & 8) {
            char time[32];
            u16 text[128];
            f32 t = cam->sprintBestTimeLeft;
            if (t < one) {
                FormatToString(time, " &10.%d", (s32)(t * 10.0f));
            } else {
                s32 s = (s32)t;
                s32 minutes = s / 60;
                s32 seconds = s % 60;
                FormatToString(time, " &1%d:%02d", minutes, seconds);
            }
            CopyWideString(text, GetTextTableEntry(0xAB));
            AppendStringToWide(text, (u8*)time);
            SetScreenElementHoldTime(self, zero);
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
    case 3: {
        PalTimerElement* o = (PalTimerElement*)&g_timerElement;
        s32 id;
        f32 t = o->time;
        if (0.0f < t) {
            LevelRecord* cam = g_currentLevel;
            if (cam->flags & 8) {
                if (cam->sprintBestTimeLeft < t) {
                    cam->sprintBestTimeLeft = t;
                    id = PAUSE_MENU_PAGE_SPRINT_NEW_BEST;
                    StartMemoryCardSave(&g_memoryCard);
                } else {
                    id = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
                }
            } else {
                id = PAUSE_MENU_PAGE_SPRINT_BEATEN;
                cam->flags |= 8;
                cam->sprintBestTimeLeft = o->time;
                g_currentEpisode->sprintsBeaten = g_currentEpisode->sprintsBeaten + 1;
                if (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) {
                    UnlockGoalRewards(LEVEL_FLAG_SPRINT);
                    StartMemoryCardSave(&g_memoryCard);
                }
            }
        } else {
            id = PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED;
            if (g_currentLevel->flags & 8) {
                id = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
            }
        }
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, id);
        break;
    }
    }
    self->state = n;
    self->stateSince = *self->clock;
    if (n == 2) {
        RemoveLuckyCharmPickups(g_currentWorld);
    }
    self->active = (self->state != 0);
}
