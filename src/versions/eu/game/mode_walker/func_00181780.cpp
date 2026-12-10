// SPDX-License-Identifier: CC0-1.0
// PAL: the reticle's aim at 0x580 (US 0x270).
#include "pal_screen_element.h"

// Activation handler: activates the path follower, then shows the reticle aimed straight ahead
// (0, 0, 2000); on deactivation it hides the reticle and ends the pulse.
void HandleModeWalkerActivation(ModeWalker* self, void* active)
{
    HandlePathFollowerActivation(self, active);
    if (active) {
        AimReticle* reticle = &g_spinningSpriteElement;
        reticle->vt->setMode(reticle, SCREEN_ELEMENT_MODE_SHOWN);
        Vu0::Q(((PalAimReticleElement*)reticle)->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_HIDDEN);
        self->pulseActive = 0;
    }
}
