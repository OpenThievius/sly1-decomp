// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields 0x310 further on, 69 points where US has 57, and the rest 0x520 further on.

// Per-frame update of the arc screen element (a ring of 69 points): works out the mode and phase
// from whether it has a current and a target object and the display mode, calls SetArcMode and
// SetArcPhase, and steps each point's level and target by their rates.
void UpdateArc(PalHeldItemSparkle* self)
{
    UpdateScreenElementSlide((ScreenElement*)self);
    s32 state = self->mode;
    s32 sub = self->phase;
    switch (state)
    {
    // Hidden: shown at once for a current object, or sliding in for a target when D_00270448
    // allows it
    case 0:
        if (self->current != 0)
        {
            state = 2;
        }
        else if (self->target != 0)
        {
            state = D_00270448 != 0;
        }
        break;
    // Sliding out: the arc stays gone
    case 3:
        sub = 3;
        break;
    // Shown: the arc grows (phase 0), stays (1), shrinks (2) or waits for a new target (3)
    case 2:
        switch (sub)
        {
        case 0:
        {
            f32 f = self->size + g_gameClock.step * 5.0f;
            self->size = f;
            if (1.0f <= f)
            {
                self->size = 1.0f;
                sub = 1;
            }
            break;
        }
        case 2:
        {
            f32 f = self->size - g_gameClock.step * 5.0f;
            self->size = f;
            if (f <= 0.0f)
            {
                self->size = 0.0f;
                sub = 3;
            }
            break;
        }
        case 3:
            if (self->target != 0)
            {
                sub = 0;
            }
            else
            {
                state = 3;
            }
            break;
        }
        // A pulse runs along the arc brightening the point it reaches, while each point's
        // level eases toward a random low target
        if (g_displayMode != 4)
        {
            self->pulse = ApproachValueWithRamp(self->pulse, self->pulseTarget, g_gameClock.step, (RampProfile*)&self->pulseA, 0);
            if (AreFloatsNearlyEqual(self->pulse, self->pulseTarget, 1e-4f) != 0)
            {
                self->pulse = 1.0f;
                if (self->index == 0x1A)
                {
                    self->pulseA = RandomFloatInRange(1.0f, 1.4f);
                    self->pulseB = RandomFloatInRange(0.6f, 0.8f);
                    self->pulseC = RandomFloatInRange(0.1f, 0.2f);
                }
                else
                {
                    self->pulseA = RandomFloatInRange(0.5f, 0.7f);
                    self->pulseB = RandomFloatInRange(0.2f, 0.3f);
                    self->pulseC = RandomFloatInRange(0.3f, 0.5f);
                }
            }
            s32 idx = (s32)(self->pulse * 68.999f);
            f32 d = RandomFloatInRange(0.1f, 0.2f);
            if (self->index == 0x1A)
            {
                d = d + d;
            }
            f32 lo = 0.0f;
            f32 hi = 1.0f;
            f32 v = self->pts[idx].level + d;
            if (v < lo)
            {
                v = lo;
            }
            else if (hi < v)
            {
                v = hi;
            }
            self->pts[idx].level = v;
            s32 big = 0x1A;
            f32* q;
            SparklePoint* e;
            s32 i;
            for (q = &self->pts[0].rateA, e = self->pts, i = 0; i < 69; q += 11, i++, e++)
            {
                if (AreFloatsNearlyEqual(e->level, e->target, 1e-4f) != 0)
                {
                    if (self->index == big)
                    {
                        e->rateA = RandomFloatInRange(0.6f, 0.8f);
                        e->rateB = RandomFloatInRange(0.4f, 0.6f);
                        e->rateC = RandomFloatInRange(0.05f, 0.2f);
                    }
                    else
                    {
                        e->rateA = RandomFloatInRange(0.3f, 0.4f);
                        e->rateB = RandomFloatInRange(0.2f, 0.3f);
                        e->rateC = RandomFloatInRange(0.1f, 0.4f);
                    }
                    e->target = RandomFloatInRange(0.0f, 0.05f);
                }
                else
                {
                    e->level = ApproachValueWithRamp(e->level, e->target, g_gameClock.step, (RampProfile*)q, 0);
                }
            }
        }
        break;
    }
    self->vt->setMode((ScreenElement*)self, state);
    SetArcPhase(self, sub);
}
