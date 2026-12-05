// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the state is at 0x570 and stickX .. tickScroll at 0x590 .. 0x5A0 (US 0x260 and 0x304 .. 0x314).

void RefreshPanelEntries(PalCaptionBox* self, PadRecord* p);

void UpdatePanelStick(PalCaptionBox* self, PadRecord* p)
{
    switch (self->state) {
    case 1: {
        StickVec4 va;
        StickVec4 vb;
        StickVec4 r;
        f32 lo = -1.0f;
        f32 hi = 1.0f;
        // The sticks' sum, each axis limited to -1 to 1, y flipped by the invert option.
        f32 sum = p->stickX + p->secondStickX;
        StickLimits activeRamp = g_panelStickActiveRamp;
        StickLimits idleRamp = g_panelStickIdleRamp;
        f32 u = (sum < lo) ? lo : ((hi < sum) ? hi : sum);
        f32 v = p->stickY;
        f32 lo2 = -1.0f;
        f32 hi2 = 1.0f;
        if (v < lo2) {
            v = lo2;
        } else if (hi2 < v) {
            v = hi2;
        }
        if (g_saveData->optionBits & 0x200) v = -v;
        // Ease the point toward it (faster while a stick is pushed) and scroll the compass with the
        // sideways push.
        va.x = self->stickX;
        va.y = self->stickY;
        va.z = 0;
        vb.x = u * 50.0f;
        vb.y = v * 50.0f;
        vb.z = 0;
        GameClock* g = &g_gameClock;
        *(u128*)&r = ApproachPointWithRamp(*(u128*)&va, *(u128*)&vb, g->dt, (RampProfile*)((0.0001f < p->stickMagnitude + p->secondStickMagnitude) ? &activeRamp : &idleRamp), 0);
        self->tickScroll += u * -0.08f;
        self->stickX = r.x;
        self->stickY = r.y;
        self->tickScroll = WrapModulo(self->tickScroll, 1.0f);
        break;
    }
    case 5:
        self->stickY = 50.0f;
        break;
    }
    RefreshPanelEntries(self, p);
}
