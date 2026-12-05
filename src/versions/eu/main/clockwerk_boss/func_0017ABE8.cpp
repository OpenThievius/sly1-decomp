// SPDX-License-Identifier: CC0-1.0
#include "math_constants.h"
#include "pal_screen_element.h"
// PAL: the aim reticle's speeds at 0x570 and its aim at 0x580 (US 0x260 and 0x270; PAL's
// ScreenElement is 0x310 bytes longer).

void SetJetpackMode(Jetpack* self, s32 mode)
{
    s32 old = self->mode;
    if (mode == old) return;
    switch (old) {
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL:
        self->pulseFadeStart = g_gameClock.time;
        break;
    }
    void* clip = 0;
    switch (mode) {
    case JETPACK_MODE_FLY: {
        Vu0::Q(((PalAimReticleElement*)&g_spinningSpriteElement)->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
        *(Vec4*)&((PalAimReticleElement*)&g_spinningSpriteElement)->rateX = g_zeroVector;
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_SHOWN);
        clip = self->leanBlend;
        break;
    }
    case 1:
        clip = self->mode1Anim;
        break;
    case JETPACK_MODE_CHARM_HIT:
        clip = self->charmHitAnim;
        self->pulseFadeStart = F32_MAX;
        break;
    case JETPACK_MODE_FALL:
        clip = self->fallAnim;
        self->pulseFadeStart = F32_MAX;
        SetFollowObjects((PlacedObject*)self->follower, self, self);
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ReplaceAnimationPlayer((Animation*)clip, self, 1, &self->modeAnimPlayer, 0.0f, 1.0f);
}
