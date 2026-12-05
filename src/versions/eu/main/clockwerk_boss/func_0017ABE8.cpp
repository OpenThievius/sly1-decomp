// SPDX-License-Identifier: CC0-1.0
// PAL: the g_spinningSpriteElement aim's speeds at 0x570 and the aim at 0x580 (US 0x260 and 0x270; PAL's
// ScreenElement is 0x310 bytes longer, as HandleJetpackActivation's PAL definition shows).

// g_spinningSpriteElement as PAL lays it out, for the aim's speeds and the aim.
struct PalAimReticleRates {
    u8 pad000[0x570];
    Vec4 rates;                // 0x570
    Vec4 aim;                  // 0x580
};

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
    void* anim = 0;
    switch (mode) {
    case JETPACK_MODE_FLY: {
        Vu0::Q(((PalAimReticleRates*)&g_spinningSpriteElement)->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
        ((PalAimReticleRates*)&g_spinningSpriteElement)->rates = g_zeroVector;
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 2);
        anim = self->leanBlend;
        break;
    }
    case 1:
        anim = self->mode1Anim;
        break;
    case JETPACK_MODE_CHARM_HIT:
        anim = self->charmHitAnim;
        self->pulseFadeStart = 3.4028235e+38f;
        break;
    case JETPACK_MODE_FALL:
        anim = self->fallAnim;
        self->pulseFadeStart = 3.4028235e+38f;
        SetFollowObjects((PlacedObject*)self->follower, self, self);
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ReplaceAnimationPlayer((Animation*)anim, self, 1, &self->modeAnimPlayer, 0.0f, 1.0f);
}
