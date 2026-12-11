// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields 0x310 further on, 69 points where US has 57, and the rest 0x520 further on.

#define PAL_ARC_POINT_COUNT 69

// Per-frame update of the arc: picks its mode and phase from its speakers (the one it shows, the
// one it is to show) and the Binocucom screen, grows or shrinks it, and outside a cutscene caption
// runs a pulse up it (bottom point to top) that brightens the point it reaches while every point
// eases back toward a faint random level. The left arc's pulse and points are livelier.
void UpdateArc(PalPortraitArc* self)
{
    UpdateScreenElementSlide((ScreenElement*)self);
    s32 mode = self->mode;
    s32 phase = self->phase;
    switch (mode)
    {
    // Hidden: shown at once while it shows a speaker, sliding in for a target while the Binocucom
    // screen shows
    case SCREEN_ELEMENT_MODE_HIDDEN:
        if (self->current != 0)
        {
            mode = SCREEN_ELEMENT_MODE_SHOWN;
        }
        else if (self->target != 0)
        {
            mode = ((PalBinocucomScreen*)&g_binocucomScreen)->mode != SCREEN_ELEMENT_MODE_HIDDEN;
        }
        break;
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        phase = ARC_PHASE_GONE;
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        switch (phase)
        {
        case ARC_PHASE_GROWING:
        {
            f32 size = self->size + g_gameClock.step * ARC_GROW_RATE;
            self->size = size;
            if (1.0f <= size)
            {
                self->size = 1.0f;
                phase = ARC_PHASE_FULL;
            }
            break;
        }
        case ARC_PHASE_SHRINKING:
        {
            f32 size = self->size - g_gameClock.step * ARC_GROW_RATE;
            self->size = size;
            if (size <= 0.0f)
            {
                self->size = 0.0f;
                phase = ARC_PHASE_GONE;
            }
            break;
        }
        // Gone: grows again for a new target, else slides out
        case ARC_PHASE_GONE:
            if (self->target != 0)
            {
                phase = ARC_PHASE_GROWING;
            }
            else
            {
                mode = SCREEN_ELEMENT_MODE_SLIDING_OUT;
            }
            break;
        }
        if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION)
        {
            // The pulse eases from 1 down to its target (pulseTarget, never written, so 0); there it
            // starts again at 1 with new speeds
            self->pulse = ApproachValueWithRamp(self->pulse, self->pulseTarget, g_gameClock.step, (RampProfile*)&self->pulseA, 0);
            if (AreFloatsNearlyEqual(self->pulse, self->pulseTarget, 1e-4f) != 0)
            {
                self->pulse = 1.0f;
                if (self->index == SCREEN_ELEMENT_LEFT_ARC)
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
            // Brighten the point under the pulse (twice as much on the left arc)
            // (just under the point count, so a pulse of 1 lands on the last point)
            s32 pulsePoint = (s32)(self->pulse * 68.999f);
            f32 boost = RandomFloatInRange(0.1f, 0.2f);
            if (self->index == SCREEN_ELEMENT_LEFT_ARC)
            {
                boost = boost + boost;
            }
            self->pts[pulsePoint].level = FadeClamp::Of(self->pts[pulsePoint].level + boost, 0.0f, 1.0f);
            // Each point eases toward its target; one that got there picks new speeds and a new
            // faint target
            for (s32 i = 0; i < PAL_ARC_POINT_COUNT; i++)
            {
                PortraitArcPoint* point = &self->pts[i];
                if (AreFloatsNearlyEqual(point->level, point->target, 1e-4f) != 0)
                {
                    if (self->index == SCREEN_ELEMENT_LEFT_ARC)
                    {
                        point->rateA = RandomFloatInRange(0.6f, 0.8f);
                        point->rateB = RandomFloatInRange(0.4f, 0.6f);
                        point->rateC = RandomFloatInRange(0.05f, 0.2f);
                    }
                    else
                    {
                        point->rateA = RandomFloatInRange(0.3f, 0.4f);
                        point->rateB = RandomFloatInRange(0.2f, 0.3f);
                        point->rateC = RandomFloatInRange(0.1f, 0.4f);
                    }
                    point->target = RandomFloatInRange(0.0f, 0.05f);
                }
                else
                {
                    point->level = ApproachValueWithRamp(point->level, point->target, g_gameClock.step, (RampProfile*)&point->rateA, 0);
                }
            }
        }
        break;
    }
    self->vt->setMode((ScreenElement*)self, mode);
    SetArcPhase(self, phase);
}
