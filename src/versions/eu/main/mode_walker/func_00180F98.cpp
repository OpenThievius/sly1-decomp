// SPDX-License-Identifier: CC0-1.0
// PAL: the reticle's icon and alpha at 0x594 and 0x598 (US 0x284 and 0x288).
#include "pal_screen_element.h"

// Start of a mode walker: starts the path follower, resolves its links, creates its state walker,
// hangs the follow part on a matrix attachment and notes its offset in the aim part's frame, enters
// MODE_WALKER_MODE_READY, and gives the reticle its icon with zero alpha.
void StartModeWalkerObject(ModeWalker* self)
{
    StartPathFollower(self);
    ResolveObjectLinks(self, 0xA, g_modeWalkerLinks);
    self->stateWalker = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);

    AddMatrixAttachment(self->followPart, 5, (Attachment**)&self->followAttachment);
    self->followAttachment->positionMode = 9;
    self->followAttachment->rotationMode = 9;
    self->followPart->desc02()->chooseActiveAttachments(self->followPart);
    TransformPointBetweenFrames(0, self->aimPart, &self->followPart->worldPos, &self->followOffset);
    SetModeWalkerMode(self, MODE_WALKER_MODE_READY);
    self->paceChangeTime = F32_MAX;
    PalAimReticleElement* reticle = (PalAimReticleElement*)&g_spinningSpriteElement;
    ((F32P*)&reticle->alphaScale)->v = 0.0f;
    reticle->icon = FindAnimRecord(MODE_WALKER_RETICLE_ICON);
}
