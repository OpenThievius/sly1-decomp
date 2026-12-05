// SPDX-License-Identifier: CC0-1.0
// PAL: the g_spinningSpriteElement words at 0x594 and 0x598 (US 0x284 and 0x288).

// Start of a mode walker: starts the path follower, resolves its links, creates its state walker,
// adds a matrix attachment to its object, expresses the object's position in its parent frame,
// enters mode 1, and sets up the spinning sprite element's icon (animation 0x36A) with zero alpha.
void StartModeWalkerObject(ModeWalker* self)
{
    StartPathFollower(self);
    ResolveObjectLinks(self, 0xA, g_modeWalkerLinks);
    self->stateWalker = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);

    AddMatrixAttachment((PlacedObject*)self->followPart, 5, (Attachment**)&self->followAttachment);
    ((u8*)self->followAttachment)[0x10] = 9;
    ((u8*)self->followAttachment)[0x11] = 9;
    ((PlacedObject*)self->followPart)->desc02()->chooseActiveAttachments((PlacedObject*)self->followPart);
    TransformPointBetweenFrames(0, (PlacedObject*)self->aimPart, (Vec4*)((u8*)self->followPart + 0x140), (Vec4*)((u8*)self + 0xBE0));
    SetModeWalkerMode(self, 1);
    self->paceChangeTime = 3.4028234663852886e+38f;
    u8* base = (u8*)&g_spinningSpriteElement;
    ((F32P*)(base + 0x598))->v = 0.0f;
    *(AnimRecord**)(base + 0x594) = FindAnimRecord(0x36A);
}
