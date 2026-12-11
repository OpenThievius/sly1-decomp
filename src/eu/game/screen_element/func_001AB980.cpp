// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the timer's fields sit 0x310 further on; it formats into a 16-byte stack buffer and hands it
// to SetScreenElementByteText instead of drawing with the font calls.
void SetTimerState(PalTimerElement* self, s32 state);
void SetScreenElementByteText(PalScreenElement* self, const char* s);

// Steps the timer by dt (UpdateTimerElement each frame, StartTimer with 0): while counting it
// ticks (once a second, or twice a second in the last ten seconds of a countdown), advances the
// time by dt * rate, warns once at warnAt and ends at the limit (sound, stopped, onEnd); then
// rebuilds its text (SetScreenElementByteText) when a shown digit changes.
void StepTimer(PalTimerElement* self, f32 dt)
{
    char text[16];
    f32 shownTime = __builtin_fabsf(self->time);
    s32 oldSecond = (s32)shownTime;
    s32 oldTenths = (s32)(shownTime * 10.0f);
    s32 tenthOfSecond = (s32)((shownTime - (f32)oldSecond) * 10.0f);

    // Tick sounds: one each second, or two a second in the last ten seconds of a countdown
    if (self->state == TIMER_STATE_COUNTING)
    {
        f32 rate = self->rate;
        if (rate != 0.0f)
        {
            if (rate < 0.0f && 0.0f <= self->time && self->time < 10.0f)
            {
                if (tenthOfSecond != self->lastTenth)
                {
                    if (tenthOfSecond == 9)
                        PlayTimerSound(TIMER_SOUND_COUNTDOWN_TICK);
                    else if (tenthOfSecond == 4)
                        PlayTimerSound(TIMER_SOUND_COUNTDOWN_TOCK);
                }
            }
            else if (oldSecond != self->lastSecond)
            {
                PlayTimerSound((oldSecond & 1) ? TIMER_SOUND_TICK_ODD : TIMER_SOUND_TICK_EVEN);
            }
        }
    }
    self->lastTenth = tenthOfSecond;
    self->lastSecond = oldSecond;

    // Advance the time while the game runs; warn once at warnAt, and end at the limit
    if (g_gameClock.running != 0 && self->state == TIMER_STATE_COUNTING && (g_padRouting & PAD_ROUTING_PLAYER))
    {
        s32 warn = 0;
        s32 end = 0;
        f32 rate = self->rate;
        self->time = self->time + dt * rate;
        if (rate < 0.0f)
        {
            if (self->warnAt != TIMER_NO_WARNING && self->time <= self->warnAt)
                warn = 1;
            if (self->time <= self->limit)
                end = 1;
        }
        else if (rate > 0.0f)
        {
            if (self->warnAt != TIMER_NO_WARNING && self->warnAt <= self->time)
                warn = 1;
            if (self->time >= self->limit)
                end = 1;
        }
        if (warn && self->warned == 0)
        {
            self->warned = 1;
            if (self->onWarn != 0)
                self->onWarn(self, 0);
        }
        if (end)
        {
            self->time = self->limit;
            PlayTimerSound(TIMER_SOUND_END);
            SetTimerState(self, TIMER_STATE_STOPPED);
            if (self->onEnd != 0)
                self->onEnd(self, 1);
        }
        shownTime = __builtin_fabsf(self->time);
    }

    // Rebuild the text when a shown digit changes: below ten seconds "s.t" (seconds and tenths),
    // else "m:ss"; a timer just shown builds it on its first frame
    s32 show = 0;
    s32 withTenths = 0;
    s32 high;
    s32 low;
    s32 separator;
    s32 tenths;
    if (shownTime < 10.0f && (tenths = (s32)(shownTime * 10.0f)) != oldTenths)
    {
        high = tenths / 10;
        low = tenths % 10;
        separator = '.';
        withTenths = 1;
        show = 1;
    }
    else
    {
        s32 seconds = (s32)shownTime;
        if (seconds != oldSecond
            || (self->state == TIMER_STATE_SHOWN && g_gameClock.time - self->stateSince <= g_gameClock.dt))
        {
            high = seconds / 60;
            low = seconds % 60;
            separator = ':';
            show = 1;
        }
    }
    if (show)
    {
        FormatToStringBounded(text, sizeof(text), "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        SetScreenElementByteText(self, text);
    }
}
