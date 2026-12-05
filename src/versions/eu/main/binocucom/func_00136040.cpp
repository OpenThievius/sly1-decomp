// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the state is at 0x570 and aimX .. compassScroll at 0x590 .. 0x5A0 (US 0x260 and 0x304 .. 0x314).

void UpdateBinocucomMarkers(PalBinocucomScreen* self, PadRecord* pad);

void HandleBinocucomPad(PalBinocucomScreen* self, PadRecord* pad)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK: {
        AimVector aim;
        AimVector target;
        AimVector eased;
        // The push: the two sticks' sideways pushes added, and the left stick's vertical one
        // (flipped by the invert option), each limited to -1 .. 1.
        AimRamp activeRamp = g_binocucomAimActiveRamp;
        AimRamp idleRamp = g_binocucomAimIdleRamp;
        f32 sideways = ClampHelper::Of(pad->stickX + pad->secondStickX, -1.0f, 1.0f);
        f32 vertical = pad->stickY;
        f32 lo = -1.0f;
        f32 hi = 1.0f;
        if (vertical < lo) {
            vertical = lo;
        } else if (hi < vertical) {
            vertical = hi;
        }
        if (g_saveData->optionBits & OPTION_INVERT_AIM) {
            vertical = -vertical;
        }
        // Ease the aim toward the point the push asks for, faster while a stick is pushed.
        aim.x = self->aimX;
        aim.y = self->aimY;
        aim.z = 0;
        target.x = sideways * AIM_REACH;
        target.y = vertical * AIM_REACH;
        target.z = 0;
        *(u128*)&eased = ApproachPointWithRamp(*(u128*)&aim, *(u128*)&target, g_gameClock.dt,
                                               (RampProfile*)((0.0001f < pad->stickMagnitude + pad->secondStickMagnitude) ? &activeRamp : &idleRamp), 0);
        // The compass turns with the sideways push.
        self->compassScroll += sideways * -0.08f;
        self->aimX = eased.x;
        self->aimY = eased.y;
        self->compassScroll = WrapModulo(self->compassScroll, 1.0f);
        break;
    }
    case BINOCUCOM_STATE_TURRET_SIGHT:
        self->aimY = AIM_REACH;
        break;
    }
    UpdateBinocucomMarkers(self, pad);
}
