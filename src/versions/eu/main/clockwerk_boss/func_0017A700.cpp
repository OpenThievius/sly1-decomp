// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the aim reticle's aim at 0x580 (US 0x270; PAL's ScreenElement is 0x310 bytes longer).

void HandleJetpackActivation(Jetpack* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active) {
        Vu0::Q(((PalAimReticleElement*)&g_spinningSpriteElement)->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_HIDDEN);
        self->pulseActive = 0;
    }
}
