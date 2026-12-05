// SPDX-License-Identifier: CC0-1.0
// PAL: the g_spinningSpriteElement words at 0x594 and 0x598 (US 0x284 and 0x288).

void StartJetpack(Jetpack* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x1A, g_jetpackLinks);
    SetFollowObjects((PlacedObject*)self->follower, self->followTarget, self->followTarget);
    ((JetpackAimMarker*)self->aimMarker)->frame = self->aimFrame;
    self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);
    BuildCombinedBlendAnimation(self, 0xC, 5, (u8*)&self->restWeight, 0, 0, 0, (BlendAnimation**)&self->leanBlend);
    self->restWeight = 1.0f;
    SetBlendItemWeights((BlendAnimationView*)self->leanBlend, 0xC, 5, &self->restWeight);
    SetJetpackMode(self, JETPACK_MODE_FLY);
    u8* base = (u8*)&g_spinningSpriteElement;
    ((F32P*)(base + 0x598))->v = 0.0f;
    *(AnimRecord**)(base + 0x594) = FindAnimRecord(0x36A);
}
