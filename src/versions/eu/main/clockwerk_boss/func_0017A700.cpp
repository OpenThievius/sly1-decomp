// SPDX-License-Identifier: CC0-1.0
// PAL: the g_spinningSpriteElement aim at 0x580 (US 0x270; PAL's ScreenElement is 0x310 bytes longer).

// g_spinningSpriteElement as PAL lays it out, for the aim.
struct PalAimReticleAim {
    u8 pad000[0x580];
    Vec4 aim;                  // 0x580
};

void HandleJetpackActivation(Jetpack* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active) {
        Vu0::Q(((PalAimReticleAim*)&g_spinningSpriteElement)->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 0);
        self->pulseActive = 0;
    }
}
