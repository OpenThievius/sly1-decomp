// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the timer's fields sit 0x310 further on; it formats into a 16-byte stack buffer and hands it
// to func_eu_001AB238 instead of drawing with the font calls.
void SetTimerState(PalTimerElement* self, s32 state);
void SetScreenElementByteText(PalScreenElement* self, const char* s);

// Per-frame update of the timer element (state 2 is running): plays tick sounds (a 10-second
// countdown has its own pair of sounds at the tenths 9 and 4), advances the time by dt * rate,
// raises the warning once at warnAt, ends at the limit (sound, state 0, onEnd) and rebuilds its
// text when a displayed digit changes.
void StepTimer(PalTimerElement* self, f32 dt)
{
    char buf[16];
    f32 t = __builtin_fabsf(self->time);
    s32 sec = (s32)t;
    s32 hund = (s32)(t * 10.0f);
    s32 tenth = (s32)((t - (f32)sec) * 10.0f);

    // Tick sounds: one each second, or two a second in the last ten seconds of a countdown
    if (self->state == 2)
    {
        f32 rate = self->rate;
        if (rate != 0.0f)
        {
            if (rate < 0.0f && 0.0f <= self->time && self->time < 10.0f)
            {
                if (tenth != self->lastTenth)
                {
                    if (tenth == 9)
                        StartSoundEffect(0x7E, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                    else if (tenth == 4)
                        StartSoundEffect(0x7F, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                }
            }
            else if (sec != self->lastSecond)
            {
                StartSoundEffect((sec & 1) ? 0x72 : 0x73, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        }
    }
    self->lastTenth = tenth;
    self->lastSecond = sec;

    // Advance the time; warn once at warnAt, and end at the limit
    if (g_gameClock.running != 0 && self->state == 2 && (g_padRouting & 2))
    {
        s32 warn = 0;
        s32 end = 0;
        f32 rate = self->rate;
        self->time = self->time + dt * rate;
        if (rate < 0.0f)
        {
            if (self->warnAt != 3.4028235e+38f && self->time <= self->warnAt)
                warn = 1;
            if (self->time <= self->limit)
                end = 1;
        }
        else if (rate > 0.0f)
        {
            if (self->warnAt != 3.4028235e+38f && self->warnAt <= self->time)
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
            StartSoundEffect(1, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            SetTimerState(self, 0);
            if (self->onEnd != 0)
                self->onEnd(self, 1);
        }
        t = __builtin_fabsf(self->time);
    }

    // Rebuild the text when a shown digit changes: seconds and tenths below ten seconds, else
    // minutes and seconds
    s32 show = 0;
    s32 tenths = 0;
    s32 hi;
    s32 lo;
    s32 sep;
    s32 h;
    if (t < 10.0f && (h = (s32)(t * 10.0f)) != hund)
    {
        hi = h / 10;
        lo = h % 10;
        sep = '.';
        tenths = 1;
        show = 1;
    }
    else
    {
        s32 s = (s32)t;
        if (s != sec || (self->state == 1 && g_gameClock.time - self->stateSince <= g_gameClock.dt))
        {
            hi = s / 60;
            lo = s % 60;
            sep = ':';
            show = 1;
        }
    }
    if (show)
    {
        FormatToStringBounded(buf, 0x10, "%c%d%c%s%d", 0x54, hi, sep, (lo < 10 && !tenths) ? "0" : "", lo);
        SetScreenElementByteText(self, buf);
    }
}
