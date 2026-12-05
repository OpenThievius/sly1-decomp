// SPDX-License-Identifier: CC0-1.0
// PAL's CounterCaption is 0x310 bytes longer before its counter fields: target, limit and rate
// sit at 0x574, 0x578 and 0x57C (US 0x264, 0x268, 0x26C), so this definition reaches them by
// offset.
#define PAL_COUNTER_CAPTION_TARGET 0x574
#define PAL_COUNTER_CAPTION_LIMIT 0x578
#define PAL_COUNTER_CAPTION_RATE 0x57C

// Start of the collider: starts the placed object, keeps its radius as the base radius, resolves
// its links, creates the state walker, and records its heading and its aim object's heading and
// the driven object's base values; it points the two counter captions at its collected count (out
// of g_hitCountCollectTotal) and its hits left, becomes the world's active follower, counts itself
// among its items and starts driving.
void StartHitCountCollider(HitCountCollider* self)
{
    StartPlacedObject(self);
    self->baseRadius = self->sphereRadius;
    ResolveObjectLinks(self, sizeof(g_hitCountColliderLinks) / sizeof(g_hitCountColliderLinks[0]) / 3, (ObjectLink*)g_hitCountColliderLinks);
    self->walker = CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 0);
    self->heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    PlacedObject* aim = (PlacedObject*)self->aimObject;
    self->aimHeading = ArctangentOfRatio(aim->rot.r[0].y, aim->rot.r[0].x);
    *(UnalignedFloatPair*)&self->drivenBaseX = *(UnalignedFloatPair*)&((IdLinkedObject*)self->drivenObject)->f2DC;
    u8* collectedCaption = (u8*)&g_hitCountCaptionA;
    ((UnalignedPointer*)(collectedCaption + PAL_COUNTER_CAPTION_TARGET))->p = (u8*)&self->collectedCount;
    u8* hitsCaption = (u8*)&g_hitCountCaptionB;
    ((UnalignedPointer*)(hitsCaption + PAL_COUNTER_CAPTION_TARGET))->p = (u8*)&self->hitsLeft;
    *(s32**)(collectedCaption + PAL_COUNTER_CAPTION_LIMIT) = &g_hitCountCollectTotal;
    *(f32*)(hitsCaption + PAL_COUNTER_CAPTION_RATE) = 4.0f;
    SetWorldActiveFollower(self->world, self);
    s32 itemCount = self->itemCount;
    self->items[itemCount] = self;
    self->itemCount = itemCount + 1;
    SetHitCountColliderState(self, HIT_COUNT_STATE_DRIVING);
}
