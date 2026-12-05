// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the aim reticle's icon and alphaScale at 0x594 and 0x598 (US 0x284 and 0x288).

void StartJetpack(Jetpack* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x1A, g_jetpackLinks);
    SetFollowObjects((PlacedObject*)self->follower, self->followTarget, self->followTarget);
    ((JetpackAimMarker*)self->aimMarker)->frame = self->aimFrame;
    self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);
    BuildCombinedBlendAnimation(self, BLEND_WEIGHT_STRIDE, JETPACK_LEAN_CLIP_COUNT, (u8*)&self->restWeight, 0, 0, 0, (RuntimeAnimation**)&self->leanBlend);
    self->restWeight = 1.0f;
    SetBlendItemWeights((RuntimeAnimation*)self->leanBlend, BLEND_WEIGHT_STRIDE, JETPACK_LEAN_CLIP_COUNT, &self->restWeight);
    SetJetpackMode(self, JETPACK_MODE_FLY);
    PalAimReticleElement* reticle = (PalAimReticleElement*)&g_spinningSpriteElement;
    ((F32P*)&reticle->alphaScale)->v = 0.0f;
    reticle->icon = FindAnimRecord(JETPACK_RETICLE_ICON);
}
