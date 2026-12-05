// SPDX-License-Identifier: CC0-1.0
// The file from 0x19E040 to 0x1A3AE0 (its .rodata from 0x24C930, its .data from 0x26B530): the
// effect owner (class 0x1E) and the effects it runs (CreateEffect makes one; GetEffectKindTable
// picks its kind's table of functions, the 27 tables at 0x219C20 in
// src/main/class_descriptors.cpp), with their VU0 helpers. It starts at an exact edge
// (group_marker.cpp's end). Its end is NOT proved by retail: the cut at 0x1A3AE0 follows the change
// of role only, from the effects to the walker collider (class 0x15) and the unrelated families
// of pair_controller.cpp, which no function on either side calls across. Retail's data allows it:
// the last of this file's .rodata (FLT_MAX at 0x24C9BC) and .data (g_facingEffectFadeRange) are read before
// 0x1A3598, the next file's first (0x24C9C0, g_walkerColliderLoadLinks) from 0x1A3B20 on, and no gap of
// padding marks either edge, so the cut could lie at any function start from 0x1A3598 to
// 0x1A3B20, or the two could be one file. Its name is ours, after its role.
#include "common.h"
#include "oscillator.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "vu0.h"
#include "list_iter.h"
#include "aim_blend_grid.h"
#include "effect_owner.h"
#include "effect_spawner.h"
#include "world.h"
#include "camera.h"
#include "object_gatherer.h"
#include "switched_collider.h"
#include "packet_writer.h"
#include "effect.h"
#include "globals.h"
#include "group_marker.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "paired_object.h"
#include "hit_target.h"
#include "sound_state_object.h"
#include "object_creator.h"
#include "object_pool.h"
#include "pair_controller.h"
#include "screen_element.h"
#include "shapes.h"
#include "object_link.h"
#include "target_binding.h"
#include "game_progress.h"
#include "object_message.h"
#include "object_event.h"
#include "pad_record.h"
#include "animation.h"
#include "attachment.h"
#include "message_body.h"
#include "asm_func.h"
#include "mul_rotation.h"
#include "ramp_profile.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/script_machine.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/player.h"

// A quadratic evaluated at t and clamped to a range (UpdatePairControllerTuning).
#include "clamped_quadratic.h"

// An entry of the effect kinds' tables of functions (src/main/class_descriptors.cpp).
typedef void (*Fn_Table)();

// A 0x30-byte point ComputeHullSeenFromCamera sorts by its angle about a centre (its position at 0x10, the
// angle at 0x20).
struct AngledPoint { u8 pad00[0x20]; f32 angle; };

// The next object of a list walk, and the walk moved past it.
struct NextEffect {
    static Effect* Of(ListFrame* it)
    {
        Effect* obj = *(Effect**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct NextListItem {
    static u8* Of(ListFrame* it)
    {
        u8* obj = *(u8**)it->link;
        it->link = obj + it->offset;
        return obj;
    }
};

// A list walk's end: the frame is popped from the stack of active walks (g_activeListFrames).
struct EndListWalk {
    static void Of(ListFrame* it)
    {
        g_activeListFrames = it->prev;
    }
};

// The effect kinds' tables.
extern const Fn_Table g_basicEffectMethods[];
extern const Fn_Table g_fallingEffectMethods[];
extern const Fn_Table g_risingEffectMethods[];
extern const Fn_Table g_impactEffectMethods[];
extern const Fn_Table g_growingEffectMethods[];
extern const Fn_Table g_shrinkingFallEffectMethods[];
extern const Fn_Table g_droppingEffectMethods[];
extern const Fn_Table g_streakEffectMethods[];
extern const Fn_Table g_scaledEffectMethods[];
extern const Fn_Table g_trailSegmentEffectMethods[];
extern const Fn_Table g_spawningEffectMethods[];
extern const Fn_Table g_followUpEffectMethods[];
extern const Fn_Table g_wideTrailSegmentEffectMethods[];
extern const Fn_Table g_shortFallingEffectMethods[];
extern u8 g_emitterEffectMethods[];
extern const Fn_Table g_cameraSpaceEffectMethods[];
extern const Fn_Table g_longStreakEffectMethods[];
extern const Fn_Table g_phasedEffectMethods[];
extern const Fn_Table g_projectileEffectMethods[];
extern const Fn_Table g_hitMarkEffectMethods[];
extern const Fn_Table g_tumblingEffectMethods[];
extern const Fn_Table g_aimedEffectMethods[];
extern const Fn_Table g_streakedEffectMethods[];
extern const Fn_Table g_spinningEffectMethods[];
extern const Fn_Table g_facingEffectMethods[];
extern const Fn_Table g_delayedEffectMethods[];
extern const Fn_Table g_messageEffectMethods[];

extern EffectQuad g_unitXQuad;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void InitEffect(Effect* self, void* pos, f32 scale, s32 flags);
s32 IsSpinNegligible(void* a);
s32 IsVelocityNegligible(void* a);
s32 IsAccelerationNegligible(void* a);
s32 ComputeCameraDistanceFade(Camera* self, u128 d, f32* fade, f32 radius, f32 x);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// The file's .data (0x26B530 to 0x26C3E0), all initialised, in address order.

f32 D_0026B530[4] = { 1.0f, 1.666667f, -2.666667f, 0.0f };

f32 g_attachedHitDuration = 0.5f;

f32 g_attachedHitBlend = 0.5f;

f32 g_attachedHitBriefScale = 1.5f;

f32 g_effectFloorZ = 200.0f;

// The life left to an effect that falls below the floor (HandleEffectContact reads it as a float).
f32 g_effectFloorLife = 0.25f;

// A size curve, read as one quadword (InitScaledEffect): 16-aligned, which leaves retail's 12
// bytes of zeros after the float before it.
Vec4 g_scaledEffectSizeCurve = { 0.5f, 2.0f, -2.0f, 0.0f };

f32 g_trailSegmentAlphaCurve[4] = { 0.5f, -0.5f, 0.0f, 0.0f };

f32 g_trailSegmentSizeCurve[4] = { 1.0f, -1.0f, 0.0f, 0.0f };

f32 g_spawningEffectSizeCurve[4] = { 0.0f, 2.0f, -1.0f, 0.0f };

f32 g_spawningEffectAlphaCurve[4] = { 4.0f, -4.0f, 0.0f, 0.0f };

f32 g_followUpEffectAlphaCurve[4] = { 0.699999988079071f, 0.0f, -0.699999988079071f, 0.0f };

f32 g_followUpEffectAcceleration[4] = { 0.0f, 0.0f, 50.0f, 0.0f };

f32 g_wideTrailAlphaCurve[4] = { 0.75f, -0.75f, -0.0f, 0.0f };

f32 g_wideTrailSizeCurve[4] = { 1.0f, 2.0f, -3.0f, 0.0f };

f32 g_cameraSpaceEffectLife[4] = { 0.5f, 0.0f, 0.0f, 0.0f };

f32 g_phaseFadeInSpeedCurve[4] = { 0.0f, 0.0f, 1.0f, 0.0f };

f32 g_phaseSpeedCurve[4] = { 1.0f, -0.7f, 0.0f, 0.0f };

f32 g_phaseFadeInSizeCurve[4] = { 135.0f, 0.0f, -85.0f, 0.0f };

f32 g_phaseSizeCurve[4] = { 50.0f, 170.0f, -85.0f, 0.0f };

f32 g_phaseScaleDistanceCurve[4] = { 1.0f, 0.0005f, 0.0f, 0.0f };

f32 g_phaseScaleDistanceRange[4] = { 1.0f, 10.0f, 0.0f, 0.0f };

f32 g_phaseAlphaDistanceCurve[4] = { 1.65f, -0.0002f, 0.0f, 0.0f };

f32 g_phaseAlphaDistanceRange[4] = { 0.65f, 1.0f, 0.0f, 0.0f };

f32 g_phaseDashCountCurve[4] = { 0.0f, 6.0f, 0.0f, 0.0f };

f32 g_phaseDashCountRange[4] = { 5.0f, 16.0f, 0.0f, 0.0f };

f32 g_phaseFadeInAlphaCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };

f32 g_phaseFadeOutAlphaCurve[4] = { 1.0f, -1.0f, 0.0f, 0.0f };

s32 g_effectImpactIgnoredKinds[4] = { 0x40, 5, 0x42, 0x43 };

f32 g_tumbleSpinCurve[4] = { 0.0f, -0.01f, 0.0f, 0.0f };

f32 g_tumbleSpinRange[2] = { -10.0f, 10.0f };

f32 g_tumbleAlongDrag = -1.0f;

f32 g_tumbleTargetSpeed = 200.0f;

f32 g_spinLifeScaleRange[4] = { 0.75f, 1.25f, 0.0f, 0.0f };

f32 g_spinSpeedCurve[4] = { 0.0f, 0.001f, 0.0f, 0.0f };

f32 g_facingEffectAlphaCurve[4] = { 0.0f, 4.0f, -4.0f, 0.0f };

f32 g_facingEffectSizeCurve[4] = { 0.25f, 3.0f, -3.0f, 0.0f };

f32 g_facingEffectRollCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };

f32 g_facingEffectNearCurve[4] = { 0.0f, 0.75f, 0.0f, 0.0f };

f32 g_facingEffectNearRange[4] = { 1.0f, 5.0f, 0.0f, 0.0f };

f32 g_facingEffectFadeCurve[4] = { 0.5f, 0.0f, 0.5f, 0.0f };

f32 g_facingEffectFadeRange[2] = { 0.5f, 1.0f };

// An effect owner for the world: the shared one when flag is 0 and it exists, otherwise one
// taken from the free list (it becomes the shared one when flag is 0).
EffectOwner* AcquireEffectOwner(World* self, s32 flag)
{
    if (flag == 0 && self->sharedEffectOwner != 0) {
        return self->sharedEffectOwner;
    }
    EffectOwner* n = self->freeEffectOwners;
    if (n != 0) {
        self->freeEffectOwners = n->nextFree;
        n->exclusive = flag;
        n->desc->addToParent(n);
        if (flag == 0) {
            self->sharedEffectOwner = n;
        }
    }
    return n;
}

// Initialiser of class 0x1E: a collider whose list of effects is linked at offset 0x10, with its
// flag bits set for drawing and a far fade distance of 1e10.
void InitEffectOwner(EffectOwner* self)
{
    InitCollider(self);
    SetListLinkOffset(&self->effects, 0x10);
    u64 flags = self->flags;
    flags &= (u64)(s64)(s32)0xCFFFFFFF;
    flags |= 0x20000000ULL;
    u64 wide = self->colliderFlags;
    wide |= (u64)1 << 42;
    flags &= 0xFFFFFCFFFFFFFFFFULL;
    wide |= (u64)1 << 51;
    f32 k = 1e10f;
    flags |= (u64)1 << 40;
    self->colliderFlags = wide;
    self->fadeDistanceFar = k;
    self->flags = flags;
}

// Copies a spawner record's bounds margin to the effect owner (MoveEffectsAndBounds grows the
// owner's box by it).
void CopyEffectOwnerMargin(EffectOwner* a, EffectSpawnerRecord* b)
{
    a->boundsMargin = b->boundsMargin;
}

// Removes every effect of the owner, puts the owner back on the world's free list and clears the
// shared-owner pointer if it was this one.
void ReleaseEffectOwner(EffectOwner* self)
{
    ListWalk cur(&self->effects);
    Effect* node = (Effect*)cur.First();
    while (node != 0) {
        RemoveEffect(node);
        node = (Effect*)cur.Next();
    }
    self->nextFree = self->world->freeEffectOwners;
    self->world->freeEffectOwners = self;
    if (self == self->world->sharedEffectOwner) {
        self->world->sharedEffectOwner = 0;
    }
    UnregisterCollider(self);
}

// Moves every effect of the owner that has started (method 3 with the frame time) and rebuilds the
// owner's bounds: the box of every effect's current and previous point, grown by boundsMargin, with
// the radius taken from the box's centre to its far corner.
void MoveEffectsAndBounds(EffectOwner* self, f32 dt)
{
    ListWalk walk(&self->effects);
    // Move each started effect and take the box of its path this frame.
    self->boundsMin.x = self->boundsMin.y = self->boundsMin.z = 3.4028235e+38f;
    self->boundsMax.x = self->boundsMax.y = self->boundsMax.z = -3.4028235e+38f;
    Effect* e = (Effect*)walk.First();
    while (e != 0) {
        if (e->start <= g_gameClock.time) {
            e->vt->move(e, dt);
        }
        Vu0::Q(self->boundsMin) = Vu0::Min(Vu0::Q(self->boundsMin), Vu0::Min(Vu0::Q(e->pos), Vu0::Q(e->prevPos)));
        Vu0::Q(self->boundsMax) = Vu0::Max(Vu0::Q(self->boundsMax), Vu0::Max(Vu0::Q(e->pos), Vu0::Q(e->prevPos)));
        e = (Effect*)walk.Next();
    }
    if (self->boundsMargin != 0.0f) {
        Vec4 m;
        Vu0::Q(m) = Vu0::Splat(self->boundsMargin);
        Vu0::Q(self->boundsMin) = Vu0::Sub(Vu0::Q(self->boundsMin), Vu0::Q(m));
        Vu0::Q(self->boundsMax) = Vu0::Add(Vu0::Q(self->boundsMax), Vu0::Q(m));
    }
    // The owner sits at the box's centre, its radii reaching the box's corner.
    Vec4 center;
    const PlacedObjectDescriptor* d = self->desc02();
    Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(self->boundsMin), Vu0::Scalar(0.5f), Vu0::Q(self->boundsMax), Vu0::Scalar(0.5f));
    d->setPosition(self, &center);
    f32 r = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(center), Vu0::Q(self->boundsMax))));
    self->outerRadius = r;
    self->sphereRadius = r;
    self->boundRadius = r;
    self->f2A4 = r;
}

// Slot 50 of the effect owner (class 0x1E, updateBounds): does nothing, so the bounds stay as
// MoveEffectsAndBounds left them.
void KeepEffectOwnerBounds(void) {}

// The effect owner's per-frame update: runs method 4 on each effect that has started (holding it so
// it may end itself), then collides the effects, or calls the owner's own method 3 instead when it
// is flagged or has no effects left.
void UpdateEffectOwner(EffectOwner* self, f32 t)
{
    ListFrame it;
    BeginListWalk::Of(&it, &self->effects);
    Effect* node;
    while ((node = NextEffect::Of(&it)) != 0) {
        if (node->start >= g_gameClock.time) {
            continue;
        }
        CountEffectUse(node);
        node->vt->update(node, t);
        ReleaseEffect(node);
    }
    s64 m = 0x8000;
    m <<= 23;
    if ((self->flags & m) != 0 || IsListEmpty(&self->effects) != 0) {
        self->desc->removeFromParent(self);
    } else {
        CollideEffects(self);
    }
    ClearRootTries(self);
    g_activeListFrames = it.prev;
}

// Tests the owner's effects against the colliders it is in contact with: for each part of a
// contacted object (not the ones flagged to be skipped) it sweeps every started effect from its
// previous point to its current one through the part's tree, and gives each hit (up to four) to the
// effect's contact method until one accepts. Only for an owner with exclusive set to 1.
void CollideEffects(EffectOwner* self)
{
    if (self->exclusive != 1) return;
    // Each part of each object in contact, unless the object or the part is marked to be skipped.
    ContactRow03* l;
    for (l = self->contacts->head; l != 0; l = l->next) {
        ListFrame it0;
        BeginListWalk::Of(&it0, &l->other->parts);
        if (l->other->colliderFlags & ((u64)0x8000 << 27)) {
            EndListWalk::Of(&it0);
            continue;
        }
        Collider* part;
        for (part = (Collider*)NextListItem::Of(&it0); part != 0; part = (Collider*)NextListItem::Of(&it0)) {
            ListFrame it1;
            void* buf;
            ColliderSpan hits[4];
            BeginListWalk::Of(&it1, &self->effects);
            if ((part->colliderFlags & ((u64)0x8000 << 28)) && (part->desc->flags & 0x80) == 0) {
                EndListWalk::Of(&it1);
                continue;
            }
            // Narrow the part's tree to the nodes near the owner's sphere.
            PushBackMemoryMark();
            if (part->tree.count > 0) {
                buf = AllocateBackMemory(part->tree.count2 * 12);
                if (QueryPlaneTreePoint((PlaneTreeNode*)part->tree.nodes, &self->worldPos, self->outerRadius, (PlaneTreeOutput*)&buf) != 2) goto skip;
                buf = (u8*)buf - 12;
            } else {
                buf = 0;
            }
            // Sweep each started effect through the part; the first hit it accepts ends its tests.
            {
                Effect* n;
                for (n = (Effect*)NextListItem::Of(&it1); n != 0; n = (Effect*)NextListItem::Of(&it1)) {
                    if (n->start >= g_gameClock.time) continue;
                    s32 cnt = CollectColliderSpansInTree(part, buf, &n->prevPos, &n->pos, 4, hits);
                    s32 i;
                    for (i = 0; i < cnt; i++) {
                        ColliderSpan* h = &hits[i];
                        if (h->time[0] == 0.0f) continue;
                        if (n->vt->handleContact(n, part, h, &h->q[2]) != 0) break;
                    }
                }
            }
        skip:
            PopBackMemoryMark();
            EndListWalk::Of(&it1);
        }
        EndListWalk::Of(&it0);
    }
    if (IsListEmpty(&self->effects) != 0) {
        self->desc->removeFromParent(self);
    }
}

// Draws every effect of the owner's list whose start time has passed (virtual draw slot 5).
void DrawEffects(EffectOwner* self, void* camera, void* matrix)
{
    ListFrame fr;
    s32 e = (s32)&self->effects;
    fr.link = (u8*)e;
    fr.list = (void*)e;
    s32 old = (s32)g_activeListFrames;
    s32 link = ((ObjectList*)e)->offset;
    g_activeListFrames = &fr;
    fr.prev = (ListFrame*)old;
    s32 h = *(s32*)e;
    fr.offset = link;
    fr.link = (u8*)(h + link);
    s32 n = h;
    while (n != 0) {
        Effect* node = (Effect*)n;
        if (node->start >= g_gameClock.time) {
        } else {
            node->vt->draw(node, camera);
        }
        s32 nx = *(s32*)fr.link;
        s32 lk = fr.offset;
        fr.link = (u8*)(nx + lk);
        n = nx;
    }
    g_activeListFrames = fr.prev;
}

// Gives the table of methods of an effect kind: kinds 0 and 2 to 27 (there is no kind 1) map to the
// tables of g_*EffectMethods in the class descriptors; any other number gives null.
const EffectKindMethods* GetEffectKindTable(u32 n)
{
    switch (n) {
    case 0: return (const EffectKindMethods*)(g_basicEffectMethods);
    case 2: return (const EffectKindMethods*)(g_fallingEffectMethods);
    case 3: return (const EffectKindMethods*)(g_risingEffectMethods);
    case 4: return (const EffectKindMethods*)(g_impactEffectMethods);
    case 5: return (const EffectKindMethods*)(g_growingEffectMethods);
    case 6: return (const EffectKindMethods*)(g_shrinkingFallEffectMethods);
    case 7: return (const EffectKindMethods*)(g_droppingEffectMethods);
    case 8: return (const EffectKindMethods*)(g_streakEffectMethods);
    case 9: return (const EffectKindMethods*)(g_scaledEffectMethods);
    case 10: return (const EffectKindMethods*)(g_trailSegmentEffectMethods);
    case 11: return (const EffectKindMethods*)(g_spawningEffectMethods);
    case 12: return (const EffectKindMethods*)(g_followUpEffectMethods);
    case 13: return (const EffectKindMethods*)(g_wideTrailSegmentEffectMethods);
    case 14: return (const EffectKindMethods*)(g_shortFallingEffectMethods);
    case 15: return (const EffectKindMethods*)g_emitterEffectMethods;
    case 16: return (const EffectKindMethods*)(g_cameraSpaceEffectMethods);
    case 17: return (const EffectKindMethods*)(g_longStreakEffectMethods);
    case 18: return (const EffectKindMethods*)(g_phasedEffectMethods);
    case 19: return (const EffectKindMethods*)(g_projectileEffectMethods);
    case 20: return (const EffectKindMethods*)(g_hitMarkEffectMethods);
    case 21: return (const EffectKindMethods*)(g_tumblingEffectMethods);
    case 22: return (const EffectKindMethods*)(g_aimedEffectMethods);
    case 23: return (const EffectKindMethods*)(g_streakedEffectMethods);
    case 24: return (const EffectKindMethods*)(g_spinningEffectMethods);
    case 25: return (const EffectKindMethods*)(g_facingEffectMethods);
    case 26: return (const EffectKindMethods*)(g_delayedEffectMethods);
    case 27: return (const EffectKindMethods*)(g_messageEffectMethods);
    default: return 0;
    }
}

// Takes an effect from the world's pool for an owner (the shared one when sys is null), clears it,
// sets its kind and function table and links it into the owner's list.
Effect* CreateEffect(s32 kind, EffectOwner* sys)
{
    if (sys == 0) {
        sys = AcquireEffectOwner(g_currentWorld, 0);
        if (sys == 0) return 0;
    }
    Effect* o = (Effect*)PopFreeSlot(&sys->world->effectPool);
    if (o != 0) {
        FillMemory(o, 0, sys->world->effectPool.size);
        const EffectKindMethods* r = GetEffectKindTable(kind);
        o->kind = kind;
        o->owner = sys;
        o->vt = r;
        AppendToList(&sys->effects, o);
        CountEffectUse(o);
    }
    return o;
}

ASM_FUNC(func_0019EB28);

// Takes the effect out of its owner's list and drops the list's use of it (ReleaseEffect).
void RemoveEffect(Effect* self)
{
    RemoveFromList(&self->owner->effects, self);
    ReleaseEffect(self);
}

// Adds a use to the effect (ReleaseEffect drops one; the last frees it).
void CountEffectUse(Effect* counter)
{
    counter->uses++;
}

// Drops one use of the effect; when the last one goes, calls its kind's destructor slot, sends
// each hook the 0x10 (ended) message and returns the effect to the pool.
void ReleaseEffect(Effect* self)
{
    s32 n = self->uses - 1;
    self->uses = n;
    if (n != 0) {
        return;
    }
    void (*fn)(Effect*) = self->vt->release;
    if (fn != 0) {
        fn(self);
    }
    EffectEndHook* head = self->hooks;
    if (head != 0) {
        self->hooks = 0;
        for (EffectEndHook* it = head; it != 0; it = it->next) {
            it->fn(it->payload, 0x10, self);
        }
        ReleaseCallRecords(g_currentWorld, head);
    }
    PushFreeSlot(&self->owner->world->effectPool, self);
}

// Removes the effect when enabled.
void EndEffect(Effect* value, s32 enabled)
{
    if (enabled) RemoveEffect(value);
}

// Cuts the effect's remaining life down to x seconds, if it is longer, keeping the fraction of
// its curve already played.
void ShortenEffectLife(Effect* self, f32 x)
{
    f32 span = g_gameClock.time - self->start;
    f32 t = self->life - span;
    if (x < t) {
        f32 r = t / self->life;
        f32 q = x / r;
        self->life = q;
        self->start = g_gameClock.time - (1.0f - r) * q;
    }
}

// The larger of two floats (max.s; through an inline function, b >? a reads a first and gives
// the result b's register).
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// An effect that hits something (slot 7, the shared contact): against a moving object (class
// flag 0x80) it takes on half the object's motion there; otherwise it bounces as a spinning ball
// of its radius, with a bounce and a friction (kind 24's own, 0.7 and 0.8 for the rest), off the
// object's nearest vertex along the normal when the object is a collider, and is pushed out.
s32 HandleEffectContact(Effect* self, void* hit, void* hitPoint, void* hitNormal)
{
    PlacedObject* other = (PlacedObject*)hit;
    Vec4* at = (Vec4*)hitPoint;
    Vec4* normal = (Vec4*)hitNormal;
    f32 radius;
    f32 bounce;
    f32 friction;
    if (self->kind == 24) {
        radius = self->radius;
        bounce = self->bounce;
        friction = self->friction;
    } else {
        bounce = 0.7f;
        radius = ((PlacedObject*)self->object)->boundRadius;
        friction = 0.8f;
    }
    f32 t = (g_gameTime - self->start) / self->life;
    radius *= ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, t);
    if (other->desc->flags & 0x80) {
        Vec4 target;
        GetAttachedSetPointMotion((AttachedSet*)other, at, (Quad16*)&target, 0);
        Vu0::Vec vel = Vu0::MulAddX(Vu0::Vec::Of(self->velocity), Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(self->velocity)), Vu0::Vec::ScalarAt(g_attachedHitBlend));
        f32 time = g_attachedHitDuration;
        Vu0::Q(self->velocity) = vel.q;
        Vu0::Q(self->accelerationQuad) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(target), vel), Vu0::Vec::Scalar(time)).q;
        ShortenEffectLife(self, time);
        SpawnBriefEffectAt(at, other, radius * g_attachedHitBriefScale);
        return 1;
    }
    Collider* o = (Collider*)self->object;
    Vu0::Vec nv = Vu0::Vec::Of(*normal);
    Vu0::Vec p;
    if (o->desc->flags & 2) {
        Vec4 v;
        Vu0::Q(v) = Vu0::RotateTransposed(self->rotation, nv).q;
        Vec4 cur;
        Vec4* end = (Vec4*)o->mesh.verts + o->mesh.vertCount;
        Vec4 best;
        Vu0::Q(best) = Vu0::Q(g_zeroVector);
        f32 bestD = 3.4028235e+38f;
        for (Vec4* q = (Vec4*)o->mesh.verts; q < end; q++) {
            Vu0::Q(cur) = Vu0::Q(*q);
            f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(v), Vu0::Vec::Of(cur)));
            if (d < bestD) {
                Vu0::Q(best) = Vu0::Q(cur);
                bestD = d;
            }
        }
        p = Vu0::RotateUntied(self->rotation, Vu0::Vec::Of(best));
    } else {
        p = Vu0::MulX(nv, Vu0::Vec::Scalar(-radius));
    }
    Vu0::Vec d1 = nv;
    Vu0::Vec c1 = Vu0::Cross(p, d1);
    Vec4 vAt;
    ComputeObjectMotionInFrame(other, 0, at, &vAt, 0, 0, 0);
    radius = MaxF(radius, 10.0f);
    Vu0::Vec turn = Vu0::Cross(Vu0::Vec::Of(self->spin), p);
    Vu0::Vec rel = Vu0::Sub(Vu0::Add(Vu0::Vec::Of(self->velocity), turn), Vu0::Vec::Of(vAt));
    Vu0::Vec wv1 = Vu0::MulAddX(d1, Vu0::Cross(c1, p), Vu0::Vec::Scalar(2.5f / (radius * radius)));
    f32 j1 = Vu0::ToFloatMoved(Vu0::Dot(rel, nv)) * (-1.0f - bounce) / Vu0::ToFloatMoved(Vu0::Dot(wv1, nv));
    Vu0::Vec imp1 = Vu0::MulAddX(rel, wv1, Vu0::Vec::Scalar(j1));
    Vu0::Vec tang1 = Vu0::Sub(imp1, Vu0::MulX(nv, Vu0::Dot(imp1, nv)));
    Vu0::Vec mu;
    mu.q = Vu0::Scalar(-friction);
    Vu0::Vec dir = nv;
    dir = Vu0::MulAddX(dir, Vu0::NormalizeOr(tang1, Vu0::Vec::Of(g_unitXVector)), mu);
    Vu0::Vec c2 = Vu0::Cross(p, dir);
    Vu0::Vec wv2 = Vu0::MulAddX(dir, Vu0::Cross(c2, p), Vu0::Vec::Scalar(2.5f / (radius * radius)));
    f32 j2 = Vu0::ToFloatMoved(Vu0::Dot(rel, nv)) * (-1.0f - bounce) / Vu0::ToFloatMoved(Vu0::Dot(wv2, nv));
    Vu0::Vec imp2 = Vu0::MulAddX(rel, wv2, Vu0::Vec::Scalar(j2));
    Vu0::Vec tang2 = Vu0::Sub(imp2, Vu0::MulX(nv, Vu0::Dot(imp2, nv)));
    Vec4 tangentA;
    Vec4 tangentB;
    Vu0::Set(tangentA, tang1.q);
    Vu0::Set(tangentB, tang2.q);
    f32 along;
    f32 off;
    MeasurePointToSegment((Vec4*)&g_zeroVector, &tangentA, &tangentB, &along, &off);
    *(Vu0::Vec*)&self->velocity = Vu0::Add(Vu0::Vec::Of(self->velocity), Vu0::MulXSum(d1, Vu0::Vec::Scalar((1.0f - along) * j1), dir, Vu0::Vec::Scalar(along * j2)));
    *(Vu0::Vec*)&self->spin = Vu0::MulAddX(Vu0::Vec::Of(self->spin), Vu0::MulXSum(c1, Vu0::Vec::Scalar((1.0f - along) * j1), c2, Vu0::Vec::Scalar(along * j2)), Vu0::Vec::Scalar(2.5f / (radius * radius)));
    if (((Vec4*)&self->velocity)->z < g_effectFloorZ) {
        ((Vec4*)&self->velocity)->z = g_effectFloorZ;
        ShortenEffectLife(self, g_effectFloorLife);
    }
    f32 depth = MaxF(0.0f, Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(*at), Vu0::Vec::Of(self->pos)), nv))) + 1.0f;
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Vec::Of(self->pos), nv, Vu0::Vec::Scalar(depth)).q;
    return 1;
}

// The four rows MoveEffect builds a turn in and TurnMatrixBySpin fills.
struct EffectFrame {
    Vec4 r[4];
};

// An effect's spin and motion over dt: the spin dragged and, when it is not negligible, turned
// into a rotation the placement (rot50) is multiplied by; then the velocity carried through the
// spin's frame and the position moved along it.
void MoveEffect(Effect* self, f32 dt)
{
    EffectFrame frame;

    if (IsSpinNegligible(&self->spin) == 0) {
        f32 len;
        Mat3 res;
        Vu0::Q(self->spin) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar(self->spinDrag * dt + 1.0f));
        len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->spin)));
        if (0.0001f < len) {
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar(1.0f / len));
            BuildAxisAngleMatrix(&frame.r[0], len * dt, (Mat3*)&frame.r[1]);
            MulRotationRowsIndexed(&res, *(Mat3*)&frame.r[1], *(Mat3*)self->rotation);
            *(Mat3*)self->rotation = res;
        }
    }
    self->prevPos = self->pos;
    if (IsVelocityNegligible(&self->velocity) == 0 || IsAccelerationNegligible(&self->accelerationQuad) == 0) {
        TurnMatrixBySpin((EffectSpinRecord*)&self->drag, dt, (f32*)&frame);
        u128 nv = Vu0::Transform(frame, Vu0::Q(self->velocity), 1.0f);
        Vu0::Q(self->velocity) = nv;
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), nv, Vu0::Scalar(dt));
    }
}

// Common per-frame update of an effect: removes it when its life is over, and otherwise (unless
// the owner is exclusive) tests whether its position is behind the target's collision tree and
// calls its end-or-impact slot (6) with that flag.
void UpdateEffect(Effect* self, f32 dt)
{
    f32 t = g_gameTime - self->start;
    if (self->life < t) {
        RemoveEffect(self);
        return;
    }
    EffectOwner* c = self->owner;
    if (c->exclusive == 1) {
        return;
    }
    Collider* h = self->target;
    if (h == 0) {
        return;
    }
    if (h->tree.nodes == 0) {
        return;
    }
    s32 flag = 0;
    if (IsObjectAttached(h) != 0) {
        if (FindPlaneTreeNodeForPoint((Vec4*)&self->pos, self->target->tree.nodes) != 0) {
            flag = 1;
        }
    }
    self->vt->end(self, flag);
}

// What an effect hands its object's draw method (slot 38): the placement, then the alpha and a
// scale.
struct EffectDraw {
    f32 m[4][4];            // 0x00
    f32 alpha;              // 0x40
    f32 scale;              // 0x44: 1.0
};

// Draws an effect as its object at pos with the rotation rot: the scale and the alpha are two
// quadratics of the fraction of life gone, it is culled against the camera planes and its distance
// fade, and the object is drawn with that transform (and a second time at the xy scale when it has
// one). Gives 0 when the effect is over or out of range, else 1.
s32 DrawEffectAt(Effect* self, Camera* cam, Vec4* pos, f32 (*rot)[4])
{
    PlacedObject* o = (PlacedObject*)self->object;
    if (o == 0) {
        return 1;
    }
    if (self->life <= 0.0f) {
        return 0;
    }
    // Alpha and scale at this point of its life; skip it when outside the view or faded out.
    f32 t = (g_gameTime - self->start) / self->life;
    f32 a;
    ClampedQuadratic::Get(a, (const QuadraticCoeffs*)&self->alphaCurve, t);
    f32 b = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, t);
    f32 radius = o->boundRadius * b;
    f32 fade;
    u128 d = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(cam->position));
    u128 ones = Vu0::Ones();
    if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), d, ones, Vu0::Scalar(radius)) ^ 0xF0) != 0) {
        return 1;
    }
    if (ComputeCameraDistanceFade(cam, d, &fade, radius, o->fadeDistanceFar) == 0) {
        return 0;
    }
    if (a < 0.0001f && b < 0.0001f) {
        return 1;
    }
    // Queue the object's model parts with the scaled transform.
    EffectDraw draw;
    Vec4 scale;
    Vu0::Q(scale) = Vu0::Splat(b);
    BuildScaledTransformMatrix(&pos->x, rot, &scale.x, draw.m);
    draw.alpha = a * fade;
    draw.scale = 1.0f;
    o->desc02()->queueModelParts(o, cam, &draw);
    f32 keep = o->xyScale;
    if (0.0f < keep) {
        o->xyScale = keep * b;
        SubmitScaledPlacedObjectTransform(o, cam, (Quad16*)&draw);
        o->xyScale = keep;
    }
    return 1;
}

// Draws an effect at its position and rotation (or, with an oscillator, at the oscillator's
// displaced pose); removes it when the draw reports it is finished.
void DrawEffect(Effect* self, void* camera)
{
    u8 scratch[0x40];
    void* drawPos;
    void* drawRot;
    if (self->oscillator != 0) {
        // stack scratch, not an object
        ComputeOscillatorDisplacement(self->oscillator, 50.0f, (Vec4*)&self->pos, (Vec4*)self->rotation, (Vec4*)scratch, (Vec4*)(scratch + 0x10), 0);
        drawPos = scratch;
        // stack scratch, not an object
        drawRot = scratch + 0x10;
    } else {
        drawPos = &self->pos;
        drawRot = self->rotation;
    }
    s32 r = DrawEffectAt(self, (Camera*)camera, (Vec4*)drawPos, (f32 (*)[4])drawRot);
    if (r == 0) {
        RemoveEffect(self);
    }
}

// Adds an object's own listener method (slot 0x0D of its descriptor) to the effect's hook list.
void AddEffectListener(void* obj, void* listener)
{
    const BaseObjectDescriptor* desc = ((BaseObject*)listener)->desc;
    AddCallbackNode(g_currentWorld, (ObjectCallback**)&((Effect*)obj)->hooks, (void*)desc->handleNotification, listener);
}

// Adds a callback to the effect's hook list (called when the effect ends).
void AddEffectCallback(void* obj, void* fn, void* ctx)
{
    AddCallbackNode(g_currentWorld, (ObjectCallback**)&((Effect*)obj)->hooks, fn, ctx);
}

// Removes a callback from the effect's hook list.
void RemoveEffectCallback(void* obj, void* fn, void* ctx)
{
    RemoveCallbackNode(g_currentWorld, (ObjectCallback**)&((Effect*)obj)->hooks, fn, ctx);
}

// Initialiser of the falling effect: life 5 s, accelerates with the world's gravity.
void InitFallingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 5.0f;
    World* g = g_currentWorld;
    self->objectBits = (s32)g->keyedObjects[1];
    self->accelerationQuad = *(EffectQuad*)&g->gravity;
}

// End of an effect that hit something (flag set): spawns an impact effect (kind 4, 0.75 s) at its
// last segment against the target's tree, copying the target's oscillator, and removes itself.
void EndEffectWithImpact(Effect* self, s32 flag)
{
    if (flag != 0) {
        ColliderSpan s[16];
        *(EffectQuad*)&s[0].q[0] = self->pos;
        if (self->target->tree.nodes != 0) {
            CollectTreeNodeSpans(self->target->tree.nodes, (Vec4*)&self->prevPos, (Vec4*)&self->pos, 0, 0x10, s);
        }
        Effect* p = CreateEffect(4, 0);
        if (p != 0) {
            p->vt->init(p, s, 40.0f, 0);
            p->life = 0.75f;
            p->scaleCurve[1] = 30.0f;
            if (self->target->oscillatorPart != 0) {
                p->oscillator = self->target->oscillatorPart->owner;
            }
        }
        RemoveEffect(self);
    }
}

// Initialiser of the rising effect: the falling effect's, with scale 0.33, damping -8 and a
// gentle upward acceleration (-0.2 of gravity).
void InitRisingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    Vec4 k;
    InitFallingEffect(self, pos, scale, flags);
    self->scaleCurve[0] = 0.33f;
    Vu0::Q(k) = Vu0::FromFloat(-0.2f);
    Vu0::Q(self->acceleration) = Vu0::MulX(Vu0::Q(g_currentWorld->gravity), Vu0::Q(k));
    self->drag = -8.0f;
}

// The move of a drifting effect: the plain effect move, then, in 3 of 10 frames when it has a
// velocity, a sideways push in a random direction across that velocity, at a random speed of 100 to
// 400 units/s scaled down by the roll.
void MoveDriftingEffect(Effect* self, f32 dt)
{
    MoveEffect(self, dt);
    f32 r = RandomFloatInRange(0.0f, 1.0f);
    s32 drift = 0;
    s32 still = 0;
    // Only a moving effect drifts, in three frames of ten.
    if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(self->velocity))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(self->velocity))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(self->velocity))) < 0.0001f) {
        still = 1;
    }
    if (!still && r < 0.3f) {
        drift = 1;
    }
    if (drift) {
        Vec4 dir;
        Vec4 side[2];
        Vec4 push;
        f32 s;
        f32 c;
        Vu0::Q(dir) = Vu0::Q(self->velocity);
        Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), Vu0::Length(Vu0::Q(dir)));
        BuildPerpendicularPair(&dir, side, &g_unitXVector, &g_unitZVector);
        f32 speed = RandomFloatInRange(100.0f, (1.0f - r * 3.3333333f) * 300.0f + 100.0f);
        ComputeSinCos(RandomFloatInRange(0.0f, 6.2831855f), &s, &c);
        Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(side[0]), Vu0::Scalar(s * speed), Vu0::Q(side[1]), Vu0::Scalar(c * speed));
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(push), Vu0::Scalar(dt));
    }
}

// End slot that calls EndEffectWithImpact with its flag set only when enabled is 0.
void EndEffectWithImpactOnExit(Effect* value, u32 enabled)
{
    EndEffectWithImpact(value, enabled < 1);
}

// Initialiser of the impact effect: its size is limit capped at 200, with 0.6 of it as the second
// size.
void InitImpactEffect(Effect* self, void* pos, f32 limit, s32 flags)
{
    InitEffect(self, pos, limit, flags);
    f32 c = 200.0f;
    f32 v = c <? limit;
    self->objectBits = (s32)g_currentWorld->keyedObjects[2];
    self->scaleCurve[0] = v;
    self->scaleCurve[1] = v * 0.6f;
}

// Initialiser of the growing effect: life 3 s with a second scale of 0.6.
void InitGrowingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 3.0f;
    World* g = g_currentWorld;
    s32 v = (s32)g->keyedObjects[3];
    self->scaleCurve[1] = 0.6f;
    self->objectBits = v;
}

// Initialiser of the shrinking, falling effect: life 2 s, accelerates with the world's gravity
// while its third scale value goes down at -1.
void InitShrinkingFallEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 2.0f;
    World* g = g_currentWorld;
    self->accelerationQuad = *(EffectQuad*)&g->gravity;
    self->scaleCurve[2] = -1.0f;
}

// Initialiser of the dropping effect: life 0.5 s.
void InitDroppingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    World* g = g_currentWorld;
    s32 v = (s32)g->keyedObjects[6];
    self->life = 0.5f;
    self->objectBits = v;
}

// Per-frame update of a dropping effect: follows its target up the parent chain while the target
// is detached, and 0.15 s after its start switches to a gentle fall (half the world's gravity,
// damping -8), then runs the common UpdateEffect.
void UpdateDroppingEffect(Effect* self, f32 dt)
{
    Vec4 k;
    while (self->target != 0 && IsObjectAttached(self->target) == 0) {
        self->target = (Collider*)self->target->parent;
    }
    if (g_gameClock.time - self->start > 0.15f) {
        Vu0::Q(k) = Vu0::FromFloat(0.5f);
        self->drag = -8.0f;
        Vu0::Q(self->acceleration) = Vu0::MulX(Vu0::Q(g_currentWorld->gravity), Vu0::Q(k));
    }
    UpdateEffect(self, dt);
}

// Draws a dropping effect, and a beam from its previous point to its current one when it has moved
// more than 10 units since the last frame, with the width taken from its alpha curve.
void DrawDroppingEffect(Effect* self, void* camera)
{
    DrawEffect(self, camera);
    u128 d = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(self->prevPos));
    if (100.0f < Vu0::ToFloat(Vu0::Dot(d, d))) {
        f32 t = (g_gameTime - self->start) / self->life;
        f32 x;
        ClampedQuadratic::Get(x, (const QuadraticCoeffs*)&self->alphaCurve, t);
        DrawBeamBetweenPoints((PlacedObject*)g_currentWorld->keyedObjects[7], (PlacedObject*)camera, (Vec4*)&self->prevPos, (Vec4*)&self->pos, 0.1f, x);
    }
}

// End slot of the dropping effect: removes it when it hit something (other is not null).
void EndDroppingEffect(Effect* self, void* other)
{
    if (other != 0) {
        RemoveEffect(self);
    }
}

// Initialiser of the streak effect: life 0.25 s.
void InitStreakEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 0.25f;
    s32 v = (s32)g_currentWorld->keyedObjects[4];
    self->objectBits = v;
    self->alphaCurve = g_unitXQuad;
    self->tailTime = 0.05f;
}

// Draws a streak: a beam from the point a short way back along the velocity (the age or tailTime,
// whichever is smaller) to the current point, its width and alpha two quadratics of the fraction of
// life gone. The effect is removed when either reaches zero.
void DrawStreakEffect(Effect* self, void* camera)
{
    Vec4 pos;
    f32 t = g_gameTime - self->start;
    f32 m = self->tailTime;
    if (t < m) {
        m = t;
    }
    Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(-m));
    f32 p = t / self->life;
    f32 x;
    ClampedQuadratic::Get(x, (const QuadraticCoeffs*)&self->alphaCurve, p);
    f32 y = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, p);
    if (x <= 0.0f || y <= 0.0f) {
        RemoveEffect(self);
    } else {
        DrawBeamBetweenPoints((PlacedObject*)self->object, (PlacedObject*)camera, &pos, (Vec4*)&self->pos, y, x);
    }
}

// Initialiser of the scaled effect: life 0.5 s, a size curve scaled by f.
void InitScaledEffect(Effect* self, void* pos, f32 f, s32 flags)
{
    InitEffect(self, pos, f, flags);
    self->life = 0.5f;
    s32 v = (s32)g_currentWorld->keyedObjects[5];
    u8* p = (u8*)&g_scaledEffectSizeCurve;
    self->objectBits = v;
    s128 t;
    StoreFloatAsQuadword((u128*)&t, f);
    EffectQuad* sub = &self->scaleCurveQuad;
    s128 tv = t;
    s128 u;
    CopyQuadword((u128*)&u, p);
    StoreQuadword((u128*)sub, ScaleQuadword(tv, u));
}

// Initialiser of a trail segment effect: life 0.35 s, damping -15, and the size and alpha curves
// of the trail (the size scaled by f).
void InitTrailSegment(Effect* self, void* pos, f32 f, s32 flags)
{
    InitEffect(self, pos, f, flags);
    EffectQuad* sub = &self->scaleCurveQuad;
    u8* p = (u8*)g_trailSegmentSizeCurve;
    s32 v = (s32)g_currentWorld->keyedObjects[7];
    self->drag = -15.0f;
    self->objectBits = v;
    self->alphaCurve = *(EffectQuad*)g_trailSegmentAlphaCurve;
    self->life = 0.35f;
    s128 t;
    StoreFloatAsQuadword((u128*)&t, f);
    s128 tv = t;
    s128 u;
    CopyQuadword((u128*)&u, p);
    StoreQuadword((u128*)sub, ScaleQuadword(tv, u));
}

// Slot 2 (release) of the trail segments: drops the anchor, so its end callback goes with it.
void DetachTrailSegment(Effect* self)
{
    SetTrailSegmentAnchor(self, 0, 0);
}

// Sets what the far end of a trail segment follows: kind 0 a fixed point (its previous point), 1
// another effect, 2 a placed object, 3 a following segment. It releases the old anchor's end
// callback, copies the new anchor's position and velocity and has the new anchor call
// OnTrailAnchorEnded when it ends.
void SetTrailSegmentAnchor(void* selfv, s32 kind, void* extra)
{
    Effect* self = (Effect*)selfv;
    if (self->mode == kind) {
        return;
    }
    // Let go of the old anchor; a segment left fixed keeps its far end where the anchor was.
    switch (self->mode) {
    case 1:
        RemoveEffectCallback(self->anchorEffect, (void*)OnTrailAnchorEnded, self);
        if (kind == 0) {
            Vu0::Q(self->prevPos) = Vu0::Q(self->anchorEffect->pos);
        }
        self->mode = kind;
        break;
    case 2: {
        BaseObject* anchor = (BaseObject*)self->anchorObject;
        anchor->desc->removeCallback(anchor, (void*)OnTrailAnchorEnded, self);
        if (kind == 0) {
            if (extra != 0) {
                Vu0::Q(self->prevPos) = Vu0::Q(*(EffectQuad*)extra);
            } else {
                Vu0::Q(self->prevPos) = Vu0::Q(((PlacedObject*)self->anchorObject)->worldPos);
            }
        }
        self->mode = kind;
        break;
    }
    default:
        self->mode = kind;
        break;
    }
    // Take the new anchor: start at its position and velocity, and hear when it ends.
    switch (kind) {
    case 1: {
        Effect* other = (Effect*)extra;
        Vu0::Q(self->pos) = Vu0::Q(other->pos);
        Vu0::Q(self->velocity) = Vu0::Q(other->velocity);
        self->anchorEffect = other;
        AddEffectCallback(other, (void*)OnTrailAnchorEnded, self);
        break;
    }
    case 2: {
        PlacedObject* other = (PlacedObject*)extra;
        Vu0::Q(self->pos) = Vu0::Q(other->worldPos);
        Vu0::Q(self->velocity) = Vu0::Q(other->velocity);
        self->anchorObject = (Effect*)other;
        other->desc->addCallback(other, (void*)OnTrailAnchorEnded, self);
        break;
    }
    case 0:
        Vu0::Q(self->velocity) = Vu0::Zero();
        break;
    }
}

// Called when a trail segment's anchor ends: makes a new trail segment (kind 10) at its position
// that takes over the old anchor and the segment's width, scaled to the anchor's width curve now,
// and anchors this segment to the new one (kind 3). When no effect can be made it fixes its end at
// its last point instead.
void SplitTrailSegment(Effect* self)
{
    Effect* d = CreateEffect(10, 0);
    if (d != 0) {
        d->vt->init(d, &self->pos, 0.0f, 0);
        d->objectBits = self->objectBits;
        d->drag = self->drag;
        d->alphaCurve = self->alphaCurve;
        d->life = self->life;
        Effect* p;
        // The new segment's width: the anchor effect's at this segment's start rescaled to now,
        // tapering to nothing; an object anchor passes the width curve on unchanged.
        if (self->mode == 1) {
            p = self->anchorEffect;
            f32* m = p->scaleCurve;
            f32 q = (self->start - p->start) / p->life;
            f32 den = p->scaleCurve[0] + q * (m[1] + q * m[2]);
            f32 res = self->scaleCurve[0] / den;
            q = (g_gameTime - p->start) / p->life;
            res = res * (p->scaleCurve[0] + q * (m[1] + q * m[2]));
            d->scaleCurve[0] = res;
            d->scaleCurve[1] = -res;
        } else {
            d->scaleCurveQuad = self->scaleCurveQuad;
            p = self->anchorObject;
        }
        SetTrailSegmentAnchor(d, self->mode, p);
        SetTrailSegmentAnchor(self, 3, d);
    } else {
        SetTrailSegmentAnchor(self, 0, 0);
    }
}

// One step of a trail segment: its velocity damped by drag and pulled by acceleration over dt, its two
// ends moved by it. Then the anchor's (kind 1: another segment's, kind 2: a placed object's)
// speed and distance decide whether it lets go or splits.
void MoveTrailSegment(Effect* self, f32 dt)
{
    Vu0::Q(self->velocity) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(self->drag * dt + 1.0f), Vu0::Q(self->accelerationQuad), Vu0::Scalar(dt));
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
    Vec4* vel;
    Vec4* pos;
    switch (self->mode) {
    case 0:
        Vu0::Q(self->prevPos) = Vu0::MulAddX(Vu0::Q(self->prevPos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
        return;
    case 1:
        pos = (Vec4*)&self->anchorEffect->pos;
        vel = (Vec4*)&self->anchorEffect->velocity;
        break;
    case 2: {
        PlacedObject* o = (PlacedObject*)self->anchorObject;
        if (o->flags & ((u64)0x8000 << 20)) {
            SetTrailSegmentAnchor(self, 0, 0);
            return;
        }
        pos = &o->worldPos;
        vel = &o->velocity;
        break;
    }
    default:
        return;
    }
    // A slow anchor (under 200 units/s) is let go; one 25 units away starts a new segment.
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(*vel), Vu0::Q(*vel))) < 40000.0f) {
        SetTrailSegmentAnchor(self, 0, 0);
        return;
    }
    u128 d = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(*pos));
    if (625.0f < Vu0::ToFloat(Vu0::Dot(d, d))) {
        SplitTrailSegment(self);
    }
}

// Draws a trail segment as a beam from its point to its anchor's point (another effect, an object's
// position or its fixed point), with width 100 times the first quadratic of the fraction of life
// gone and the second as alpha, after the camera culling and distance fade. It is removed when
// either value has faded, or when it has no object.
void DrawTrailSegment(Effect* self, Camera* cam)
{
    Vec4 r;
    f32 fade;
    PlacedObject* o = (PlacedObject*)self->object;
    if (o == 0) {
        RemoveEffect(self);
        return;
    }
    f32 radius = o->boundRadius;
    s32 in = 0;
    u128 d = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(cam->position));
    u128 ones = Vu0::Ones();
    Vu0::Q(r) = Vu0::FromFloat(radius);
    if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), d, ones, Vu0::Q(r)) ^ 0xF0) == 0) {
        in = ComputeCameraDistanceFade(cam, d, &fade, radius, o->fadeDistanceFar) != 0;
    }
    if (in == 0) {
        return;
    }
    f32 t = (g_gameTime - self->start) / self->life;
    f32 a;
    ClampedQuadratic::Get(a, (const QuadraticCoeffs*)&self->alphaCurve, t);
    f32 b = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, t);
    if (0.0001f < a && 0.0001f < b) {
        void* to;
        switch (self->mode) {
        case 1:
        case 3:
            to = &self->anchorEffect->pos;
            break;
        case 2:
            to = &((PlacedObject*)self->anchorObject)->worldPos;
            break;
        case 0:
            to = &self->prevPos;
            break;
        }
        DrawBeamBetweenPoints((PlacedObject*)self->object, (PlacedObject*)cam, (Vec4*)&self->pos, (Vec4*)to, b * 100.0f, a * fade);
        return;
    }
    RemoveEffect(self);
}

// Hook of a trail segment: when its anchor object sends message 2, 10 or 16 it detaches the
// segment, and on message 3 it re-anchors it at the position in the message.
void OnTrailAnchorEnded(void* self, s32 kind, void* extra)
{
    if (kind == 3) {
        goto three;
    }
    if (kind < 4) {
        if (kind == 2) {
            goto zero;
        }
        return;
    }
    if (kind == 10) {
        goto zero;
    }
    if (kind != 16) {
        return;
    }
zero:
    SetTrailSegmentAnchor(self, 0, 0);
    return;
three:
    // the hook's message record, not an object
    SetTrailSegmentAnchor(self, 0, (u8*)extra + 16);
}

// Initialiser of the spawning effect: life 0.25 s, with its own size curve (scaled by f) and alpha
// curve.
void InitSpawningEffect(Effect* self, void* pos, f32 f, s32 flags)
{
    InitEffect(self, pos, f, flags);
    EffectQuad* sub = &self->scaleCurveQuad;
    u8* p = (u8*)g_spawningEffectSizeCurve;
    s32 v = (s32)g_currentWorld->keyedObjects[8];
    self->life = 0.25f;
    self->objectBits = v;
    s128 t;
    StoreFloatAsQuadword((u128*)&t, f);
    s128 tv = t;
    s128 u;
    CopyQuadword((u128*)&u, p);
    (void)StoreQuadword((u128*)sub, ScaleQuadword(tv, u));
    u8* q = (u8*)g_spawningEffectAlphaCurve;
    self->alphaCurve = *(EffectQuad*)q;
}

// Updates the effect and, in the frame 0.15 s after its start, spawns a follow-up effect (kind
// 12) at its position.
void SpawnFollowUpEffect(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    f32 d = g_gameTime - self->start;
    d = d - 0.15f;
    if (0.0f <= d && d < dt) {
        dt = -self->scaleCurve[2];
        Effect* n = CreateEffect(12, 0);
        if (n != 0) {
            n->vt->init(n, &self->pos, dt, 0);
        }
    }
}

// Initialiser of the follow-up effect: life 3 s, a drifting acceleration and an alpha curve.
void InitFollowUpEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    World* sys = g_currentWorld;
    self->objectBits = (s32)sys->keyedObjects[9];
    self->life = 3.0f;
    self->alphaCurve = *(EffectQuad*)g_followUpEffectAlphaCurve;
    self->scaleCurve[1] = self->scaleCurve[0] * 0.25f;
    self->accelerationQuad = *(EffectQuad*)g_followUpEffectAcceleration;
    self->drag = -1.0f;
}

// Initialiser of the wide trail segment: the trail segment's, then the wide size and alpha
// curves.
void InitWideTrailSegment(Effect* self, void* pos, f32 f, s32 flags)
{
    InitTrailSegment(self, pos, f, flags);
    EffectQuad* sub = &self->scaleCurveQuad;
    u8* p = (u8*)g_wideTrailSizeCurve;
    s32 v = (s32)g_currentWorld->keyedObjects[10];
    self->drag = -15.0f;
    self->objectBits = v;
    self->alphaCurve = *(EffectQuad*)g_wideTrailAlphaCurve;
    s128 t;
    StoreFloatAsQuadword((u128*)&t, f);
    s128 tv = t;
    s128 u;
    CopyQuadword((u128*)&u, p);
    StoreQuadword((u128*)sub, ScaleQuadword(tv, u));
}

// Like InitFallingEffect but with life 0.5 s.
void InitShortFallingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    World* g = g_currentWorld;
    s32 v = (s32)g->keyedObjects[1];
    self->life = 0.5f;
    self->objectBits = v;
    self->accelerationQuad = *(EffectQuad*)&g->gravity;
}

// Initialiser of the effect kind that lives in camera space: projects its position into the
// camera's frame and picks a random offset within the kind's parameter ranges, with the shared
// camera-space life.
void InitCameraSpaceEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    const T219C_Params* p = self->params;
    ProjectPointToCamera(g_camera, (Vec4*)pos, &self->cameraPoint);
    f32 x = RandomFloatInRange(p->rows[8], p->rows[12]);
    f32 y = RandomFloatInRange(p->rows[9], p->rows[13]);
    f32 z = RandomFloatInRange(p->rows[10], p->rows[14]);
    self->life = g_cameraSpaceEffectLife[0];
    Vu0::Q(self->velocity) = Vu0::FromFloats(x, y, z);
    self->alphaCurve = g_unitXQuad;
    self->scaleCurveQuad = *(const EffectQuad*)&p->rows[20];
}

// Moves a camera-space effect along a Hermite segment toward its target pose over the time left
// of its life, then converts the result back to a world position.
void MoveCameraSpaceEffect(Effect* self, f32 f)
{
    EffectQuad a;
    EffectQuad b;
    f32 t = self->start + self->life - g_gameTime;
    t = t >? f;
    EvaluateHermiteVectorSegment(t, f, 1.0f, (const Vec4*)&self->cameraPoint, (const Vec4*)&self->velocity, (const Vec4*)self->params, (const Vec4*)(self->params->rows + 4), (Vec4*)&a, (Vec4*)&b, 0);
    *(EffectQuad*)&self->cameraPoint = a;
    self->velocity = b;
    UnprojectCameraPoint(g_camera, (f32*)&a, (Vec4*)&self->pos);
}

// Draws the effect at its point seen from the camera, turned by the part of the camera's turn the
// effect's age gives (twice its age times pi about the axis of its parameters, +0x40).
void DrawCameraSpaceEffect(Effect* self, Camera* cam)
{
    Vec4 point;
    Mat3 view;
    Mat3 a;
    Mat3 b;
    Mat3 out;
    Vec4 axis;
    f32 angle;
    f32 t;
    Mat3 rotated;
    Mat3 turnAndSpin;
    Mat3* c = (Mat3*)self->rotation;

    UnprojectCameraPoint(cam, &self->cameraPoint, &point);
    MultiplyMatrices3x3(c, (Mat3*)&cam->forward, &view);
    MatrixToAxisAngle(&view, &angle, &axis);
    t = (g_gameTime - self->start) / self->life;
    BuildAxisAngleMatrix(&axis, angle * t, &a);
    BuildAxisAngleMatrix((Vec4*)&self->params->rows[16], (t + t) * 3.14159274f, &b);
    MulRotationRowsInto(&turnAndSpin, a, b);
    MulRotationRowsIntoIndexed(&rotated, turnAndSpin, *c);
    out = rotated;
    DrawEffectAt(self, cam, &point, (f32 (*)[4])&out);
}

// At the end of its life removes the effect and calls the callback of its kind's parameters
// with the stored argument (source).
void RunEffectEndCallback(Effect* self)
{
    if (self->life < g_gameTime - self->start) {
        RemoveEffect(self);
        self->params->fn60(self->source);
    }
}

// Initialiser of the emitter effect: life 2 s.
void InitEmitterEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->alphaCurve = g_unitXQuad;
    self->life = 2.0f;
}

LINKER_REMNANT(func_001A1028);

// v limited to lo..hi.
static inline f32 ClampRange(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// The emitter's two targets are quadratics of its age (include/shapes.h's Quadratic16, each a
// brace initialiser: the compiler clears the local and stores the non-zero coefficients, and
// the CLOBBER of the first one's union orders the frame stores as retail has them).
void MoveEmitterEffect(Effect* self, f32 dt)
{
    Vec4 d1, d2, vel, pa, pb;
    Quadratic16 a = { 125.0f, -25.0f, 0.0f };
    Quadratic16 b = { 20.0f, 20.0f, 0.0f };
    // Spring the emitter toward a point and a speed that change with its age (the y of its
    // velocity is its turn rate, not a motion).
    f32 t = (g_gameTime - self->start) / self->life;
    f32 u = ClampRange(t, 0.0f, 1.0f);
    Vu0::Q(pa) = Vu0::FromFloats(a.x + u * (a.y + u * a.z), 0.0f, 0.0f);
    Vu0::Q(pb) = Vu0::FromFloats(0.0f, b.x + u * (b.y + u * b.z), 0.0f);
    Vu0::Q(d1) = Vu0::Sub(Vu0::Q(pa), Vu0::Q(self->pos));
    Vu0::Q(d2) = Vu0::Sub(Vu0::Q(pb), Vu0::Q(self->velocity));
    Vu0::Q(d2) = Vu0::MulXSum(Vu0::Q(d1), Vu0::Scalar(25.0f), Vu0::Q(d2), Vu0::Scalar(10.0f));
    Vu0::Q(self->velocity) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(d2), Vu0::Scalar(dt));
    Vu0::Q(vel) = Vu0::Q(self->velocity);
    vel.y = 0.0f;
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(vel), Vu0::Scalar(dt));
}

// The update of an emitter effect: turns its orientation about the vertical at its turn rate and,
// when its first axis crosses the camera's view direction (and it is over half a second old), makes
// a camera-space flash effect (kind 0x10, 0.25 s) at its turned position and counts down, removing
// itself when the count is 0.
void UpdateEmitterEffect(Effect* self, f32 dt)
{
    Mat3 axisRot;
    Mat3 m;
    BuildAxisAngleMatrix(&g_unitZVector, *(f32*)&self->velocity.b * dt, &axisRot);
    MulRotationRowsIndexed(&m, axisRot, *(Mat3*)self->rotation);
    s32 fire = 0;
    Vec4* cam = (Vec4*)&g_camera->forward;
    if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rotation[0]), Vu0::Q(*cam))) &&
        Vu0::ToFloat(Vu0::Dot(Vu0::Q(m.r[0]), Vu0::Q(*cam))) <= 0.0f && 0.5f < g_gameTime - self->start) {
        fire = 1;
    }
    if (fire) {
        Vec4 pos;
        u128 r = Vu0::Rotate(m, Vu0::Q(self->pos));
        Vu0::Set(pos, r);
        Vu0::Set(pos, Vu0::Add(r, Vu0::Q(((PlacedObject*)self->host)->worldPos)));
        Effect* e = CreateEffect(0x10, 0);
        if (e != 0) {
            e->vt->init(e, &pos, 1.0f, 0);
            e->life = 0.25f;
        }
        if (--self->i124 <= 0) {
            RemoveEffect(self);
            return;
        }
    }
    self->rotation[0] = m.r[0];
    self->rotation[1] = m.r[1];
    self->rotation[2] = m.r[2];
}

// Draws an emitter effect at its position rotated and offset by the object it is tied to.
void DrawEmitterEffect(Effect* self, void* camera)
{
    Vec4 pos;
    Mat3 rot;
    Vu0::Q(pos) = Vu0::Rotate(self->rotation, Vu0::Q(self->pos));
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(((PlacedObject*)self->host)->worldPos));
    rot = g_identityMatrix;
    DrawEffectAt(self, (Camera*)camera, &pos, (f32 (*)[4])&rot);
}

// Initialiser of the long streak effect: the streak effect's with a longer length (0.15).
void InitLongStreakEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitStreakEffect(self, pos, scale, flags);
    World* ctx = g_currentWorld;
    s32 v = (s32)ctx->keyedObjects[16];
    self->tailTime = 0.15f;
    self->objectBits = v;
}

// Initialiser of the phased effect: starts with its two phase values unset (-1).
void InitPhasedEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    s32 v = (s32)g_currentWorld->keyedObjects[16];
    self->mode = -1;
    self->objectBits = v;
    self->pieceCount = -1;
}

// Slot 3 (move) of the phased effect: does nothing; it stays where its source puts it.
void KeepPhasedEffectStill(Effect* self)
{
}

// Advances the effect's cycling phase (wrapping at 1) at a rate taken from the speed curve of
// its phase (0 fading in, 1 steady, 2 fading out), and moves to the next phase (SetEffectPhase)
// when its life fraction passes 1; the end of phase 2 removes the effect.
void AdvanceEffectPhases(Effect* c, f32 dt)
{
    f32 t = (g_gameTime - c->start) / c->life;
    f32 k;
    switch (c->mode) {
    case 0: k = g_phaseFadeInSpeedCurve[0] + t * (g_phaseFadeInSpeedCurve[1] + t * g_phaseFadeInSpeedCurve[2]); break;
    case 1: k = g_phaseSpeedCurve[0]; break;
    case 2: k = g_phaseSpeedCurve[0] + t * (g_phaseSpeedCurve[1] + t * g_phaseSpeedCurve[2]); break;
    }
    f32 p = c->phase + k * dt;
    c->phase = p;
    if (1.0f <= p) c->phase = p - 1.0f;
    if (1.0f < t) {
        switch (c->mode) {
        case 0: SetEffectPhase(c, 1); break;
        case 1: SetEffectPhase(c, 2); break;
        case 2: RemoveEffect(c); break;
        }
    }
}

// A point of a phased effect's strip, as the effect's source writes them (+0x130): where the
// piece starts, the point whose x and y head to the next one and whose z is its width, then
// what DrawPhasedEffect works out for it.
struct PhasedEffectPoint {
    Vec4 base;              // 0x00
    Vec4 at;                // 0x10
    f32 heading;            // 0x20: the angle to the next point, 0 to 2 pi
    f32 length;             // 0x24: the distance to the next point in x and y
    f32 turn;               // 0x28: the turn to the next point's heading, over its width
    s32 id;                 // 0x2C
};

// Slot 5 of the kind-18 table: works out each point's heading, length and turn, then draws the
// strip piece by piece along it, from the point the effect has reached (+0x124). Each piece's
// operands are formed in the order retail loads and stores them: the first loop's weights and
// ends as locals, each weight before its end, and both loops' scale after the position
// (docs/TOOLCHAIN.md, "A weighted sum's operands in insn order").
void DrawPhasedEffect(Effect* self, Camera* cam)
{
    PhasedEffectPoint pts[64];
    EffectDraw draw;
    Vec4 v;
    Mat3 m;
    Mat3 rot;
    Vec4 scale;
    f32 one = 1.0f;
    // The piece size for the phase and the time into it.
    f32 x = (g_gameTime - self->start) / self->life;
    f32 t;
    if (x < 0.0f) {
        t = 0.0f;
    } else if (one < x) {
        t = one;
    } else {
        t = x;
    }
    f32 size;
    switch (self->mode) {
    case 0:
        size = g_phaseFadeInSizeCurve[0] + t * (g_phaseFadeInSizeCurve[1] + t * g_phaseFadeInSizeCurve[2]);
        break;
    case 1:
        size = g_phaseSizeCurve[0];
        break;
    case 2:
        size = g_phaseSizeCurve[0] + t * (g_phaseSizeCurve[1] + t * g_phaseSizeCurve[2]);
        break;
    }
    // Measure the strip: each point's heading and length to the next, and the strongest alpha and
    // smallest scale its distance from the camera allows.
    f32 total = 0.0f;
    s32 i;
    s32 cur;
    PhasedEffectPoint* p;
    s32 n = self->points(self->source, 0x3F, pts);
    pts[n] = pts[0];
    f32 scaleMin = 3.402823466e+38f;
    draw.scale = 1.0f;
    draw.alpha = 0.0f;
    for (i = 0; i < n; i++) {
        p = &pts[i];
        Vu0::Q(v) = Vu0::Sub(Vu0::Q(pts[i + 1].at), Vu0::Q(p->at));
        f32 h = ArctangentOfRatio(v.y, v.x) + 3.14159274f;
        p->heading = h;
        f32 w = cam->nearDistance >? p->at.z;
        f32 a;
        f32 b;
        f32 c;
        ClampedQuadratic::Get(a, (const QuadraticCoeffs*)&self->alphaCurve, t);
        ClampedQuadratic::Clamp(b, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_phaseAlphaDistanceCurve, w), (const ValueRange*)g_phaseAlphaDistanceRange);
        draw.alpha = a * b >? draw.alpha;
        f32 s = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, t);
        ClampedQuadratic::Clamp(c, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_phaseScaleDistanceCurve, w), (const ValueRange*)g_phaseScaleDistanceRange);
        f32 len = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(v), Vu0::Q(v))));
        scaleMin = s * c <? scaleMin;
        p->length = len;
        total += len;
    }
    pts[n] = pts[0];
    // The turns at the corners count toward the strip's length too, as arcs.
    for (i = 0; i < n; i++) {
        p = &pts[i];
        f32 dh = p[1].heading - p->heading;
        if (dh <= 0.0f) {
            dh += 6.28318548f;
        }
        f32 turn = dh * g_phaseSizeCurve[0] / p[1].at.z;
        p->turn = turn;
        total += turn;
    }
    pts[n] = pts[0];
    // How many pieces the strip holds (fixed the first time); start from the point reached.
    if (self->pieceCount < 0) {
        f32 c;
        ClampedQuadratic::Clamp(c, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_phaseDashCountCurve, total), (const ValueRange*)g_phaseDashCountRange);
        self->pieceCount = (s32)c;
        cur = n;
    } else {
        for (cur = 0; cur < n; cur++) {
            if (pts[cur].id == self->startPointId) {
                break;
            }
        }
    }
    if (!(cur < n)) {
        self->startPointId = pts[0].id;
        cur = 0;
    }
    // Lay the pieces along the strip at even spacing, shifted by the cycling phase: along each
    // straight, then around each corner.
    f32 pos = self->phase * total / (f32)self->pieceCount;
    i = 0;
    while (i < n) {
        s32 nextI = i + 1;
        s32 next = cur + 1;
        p = &pts[cur];
        f32 step = 0.0f;
        f32 rest = pos - p->length;
        if (rest < step) {
            do {
                t = (pos + step) / (pos - rest);
                BuildAxisAngleMatrix(&g_unitXVector, p->heading, &m);
                f32 k = size * scaleMin;
                MulRotationRowsX(&rot, cam->negatedGroundFrame, m);
                Vu0::Vec w0 = Vu0::Vec::Scalar(1.0f - t);
                u128 a = Vu0::Q(p->base);
                Vu0::Vec w1 = Vu0::Vec::Scalar(t);
                u128 b = Vu0::Q(p[1].base);
                Vu0::Q(v) = Vu0::MulXSum3(a, w0.q, b, w1.q, Vu0::Q(rot.r[2]), Vu0::Scalar(k));
                Vu0::Q(scale) = Vu0::Splat(scaleMin);
                BuildScaledTransformMatrix(&v.x, (f32 (*)[4])&rot, &scale.x, draw.m);
                PlacedObject* o = (PlacedObject*)self->object;
                o->desc02()->queueModelParts(o, cam, &draw);
                step += total / (f32)self->pieceCount;
            } while (rest + step < 0.0f);
        }
        pos = rest + step;
        step = 0.0f;
        rest = pos - p->turn;
        if (rest < step) {
            do {
                t = (pos + step) / (pos - rest);
                f32 dh = p[1].heading - p->heading;
                if (dh <= 0.0f) {
                    dh += 6.28318548f;
                }
                BuildAxisAngleMatrix(&g_unitXVector, p->heading + t * dh, &m);
                f32 k = size * scaleMin;
                MulRotationRowsX(&rot, cam->negatedGroundFrame, m);
                Vu0::Q(v) = Vu0::MulAddX(Vu0::Vec::Of(p[1].base), Vu0::Vec::Of(rot.r[2]), Vu0::Vec::Scalar(k)).q;
                Vu0::Q(scale) = Vu0::Splat(scaleMin);
                BuildScaledTransformMatrix(&v.x, (f32 (*)[4])&rot, &scale.x, draw.m);
                PlacedObject* o = (PlacedObject*)self->object;
                o->desc02()->queueModelParts(o, cam, &draw);
                step += total / (f32)self->pieceCount;
            } while (rest + step < 0.0f);
        }
        cur = next % n;
        i = nextI;
        pos = rest + step;
    }
}

// Switches the effect to phase 0 (fade in, 0.25 s), 1 (steady, no end) or 2 (fade out, 0.5 s) with
// its alpha curve, and moves its start time back so that a fade picks up where the other one
// stopped (a fade in or out right after another continues from the same alpha).
void SetEffectPhase(Effect* self, s32 mode)
{
    f32 t;
    f32 x;

    if (mode == self->mode) {
        return;
    }
    f32 one = 1.0f;
    x = (g_gameClock.time - self->start) / self->life;
    if (x < 0.0f) {
        t = 0.0f;
    } else if (one < x) {
        t = one;
    } else {
        t = x;
    }
    switch (mode) {
    case 0:
        self->alphaCurve = *(EffectQuad*)g_phaseFadeInAlphaCurve;
        self->life = 0.25f;
        break;
    case 1:
        self->alphaCurve = *(EffectQuad*)((u8*)&g_unitXQuad);
        self->life = 3.4028235e+38f;
        break;
    case 2:
        self->alphaCurve = *(EffectQuad*)g_phaseFadeOutAlphaCurve;
        self->life = 0.5f;
        break;
    }
    // A fade that replaces the other fade starts at the alpha that one had reached.
    if ((mode == 0 || mode == 2) && (self->mode == 0 || self->mode == 2)) {
        t = 1.0f - t;
    } else {
        t = 0.0f;
    }
    self->start = g_gameClock.time - t * self->life;
    self->mode = mode;
}

// Sort comparison on the angle field: -1 when a's is smaller, else 1.
s32 CompareByFloatKeyAscending(AngledPoint* a, AngledPoint* b)
{
    if (a->angle < b->angle) return -1;
    return 1;
}

// A point of ComputeProjectedHull: where it is, where it projects (x and y over z), and its
// angle about the lowest one (0x30 bytes).
struct HullPoint {
    Vec4 world;             // 0x00
    Vec4 screen;            // 0x10
    f32 angle;              // 0x20
    u8 pad24[0x30 - 0x24];
};

// The frame looking from the camera toward pos: the camera's position moved to the origin, then
// the basis built from the direction (its rows as the columns), and the product passed to
// ComputeProjectedHull, returned by value as a temporary.
s32 ComputeHullSeenFromCamera(Vec4* pos, s32 n, HullPoint* pts)
{
    Mat4 m0;
    Mat4 m1;
    Vec4 v;
    Mat3 rot;
    Mat4A t;
    InitIdentityMatrix(&m0);
    InitIdentityMatrix(&m1);
    m0.m[3][0] = -((f32*)g_camera)[16];
    m0.m[3][1] = -((f32*)g_camera)[17];
    m0.m[3][2] = -((f32*)g_camera)[18];
    Vu0::Q(v) = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(g_camera->position));
    BuildBasisFromX(&v, &rot);
    m1.m[0][0] = -rot.r[1].x;
    m1.m[1][0] = -rot.r[1].y;
    m1.m[2][0] = -rot.r[1].z;
    m1.m[0][1] = rot.r[2].x;
    m1.m[1][1] = rot.r[2].y;
    m1.m[2][1] = rot.r[2].z;
    m1.m[0][2] = rot.r[0].x;
    m1.m[1][2] = rot.r[0].y;
    m1.m[2][2] = rot.r[0].z;
    t = MultiplyMatrices(*(Mat4A*)&m1, *(Mat4A*)&m0);
    return ComputeProjectedHull(&t, n, pts);
}

// Gives the convex hull of n points projected by the matrix m (perspective divide by z): finds the
// lowest point of the projection and puts it first, sorts the others by the angle around it and
// keeps the left turns (a Graham scan), in the same array. Gives the number of points on the hull.
s32 ComputeProjectedHull(void* m, s32 n, HullPoint* pts)
{
    HullPoint tmp;
    f32 lowest = 3.40282347e+38f;
    s32 low = -1;
    s32 i;
    HullPoint* p;
    // Project every point and find the lowest on screen.
    for (i = 0; i < n; i++) {
        p = &pts[i];
        TransformByMatrixWithW((const Quad16*)m, &p->world, 1.0f, &p->screen);
        f32 z = p->screen.z;
        p->screen.y /= z;
        p->screen.x /= z;
        if (p->screen.y < lowest) {
            lowest = p->screen.y;
            low = i;
        }
    }
    tmp = pts[0];
    pts[0] = pts[low];
    pts[low] = tmp;
    // Order the rest by their angle around it, then drop each point that makes a right turn.
    for (i = 1; i < n; i++) {
        p = &pts[i];
        Vu0::Q(tmp.world) = Vu0::Sub(Vu0::Q(p->screen), Vu0::Q(pts[0].screen));
        p->angle = ArctangentOfRatio(tmp.world.y, tmp.world.x);
    }
    SortElements(&pts[1], n - 1, 0x30, (s32 (*)(const void*, const void*))CompareByFloatKeyAscending);
    HullPoint* out = pts;
    for (i = 0; i < n; i++) {
        p = &pts[i];
        while (out >= &pts[2]) {
            u128 side = Vu0::Cross(Vu0::Sub(Vu0::Q(out[-1].screen), Vu0::Q(out[-2].screen)), Vu0::Q(g_unitZVector));
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(p->screen), Vu0::Q(out[-2].screen)), side)) < 0.0f) {
                break;
            }
            out--;
        }
        *out = *p;
        out++;
    }
    return out - pts;
}

// Copies the found object and the kind flag of a source record into the effect.
void CopyEffectSourceIds(Effect* self, EffectSpawnerRecord* src)
{
    self->host = src->found[1];
    self->i124 = src->kindFlag;
}

// Draws a projectile effect along its direction (velocity), with up pointing at the camera when i124
// is set and along Z otherwise.
void DrawProjectileEffect(Effect* self, void* camera)
{
    Vec4 dir;
    Mat3 rot;
    Vec4 k;
    u128 d;
    Vec4* p = &dir;
    if (self->i124 != 0) {
        u128 g = Vu0::Q(g_camera->forward);
        Vu0::Q(k) = Vu0::FromFloat(-1.0f);
        d = Vu0::MulX(g, Vu0::Q(k));
    } else {
        d = Vu0::Q(g_unitZVector);
    }
    Vu0::Q(*p) = d;
    BuildBasisFromXAndZHint((const Vec4*)&self->velocity, &dir, &rot);
    DrawEffectAt(self, (Camera*)camera, (Vec4*)&self->pos, (f32 (*)[4])&rot);
}

// Makes a hit-mark effect (kind 0x14) of a random size at a point on another object where the
// effect hit, turned to lie on the surface normal with a random roll, and tied to that object.
// Gives it through *out (null if target is 0 or no effect could be made). On steep surfaces it also
// gets a small downward drift.
void AttachHitMarkEffect(Effect* self, s32 target, void* other, Vec4* point, Vec4* normal, Effect** out)
{
    Effect* e = 0;
    if (target != 0) {
        e = CreateEffect(0x14, 0);
        if (e != 0) {
            Vec4 local;
            Mat3 basis;
            Vec4 angles;
            Mat3 turn;
            TransformPointBetweenFrames(0, (PlacedObject*)other, point, &local);
            // A random size around the hitting effect's current one, fading out over 5 seconds.
            f32 zero = 0.0f;
            f32 t = (g_gameTime - self->start) / self->life;
            f32* m = self->scaleCurve;
            f32 size = self->scaleCurve[0] + t * (m[1] + t * m[2]);
            size *= RandomFloatInRange(0.8f, 1.4f);
            e->vt->init(e, &local, size, 0);
            e->objectBits = target;
            e->life = 5.0f;
            e->scaleCurve[2] = -size;
            e->host = other;
            // Lie flat on the surface, at a random roll.
            basis.r[2] = *normal;
            BuildPerpendicularPair(normal, basis.r, &g_unitXVector, &g_unitZVector);
            angles.y = zero;
            angles.x = zero;
            angles.z = RandomFloatInRange(zero, 6.2831855f);
            BuildEulerRotationMatrix((f32*)&angles, (f32*)&turn);
            {
                Mat3 r;
                Vec4 x;
                Vec4 y;
                Vec4 z;
                Vu0::Q(x) = Vu0::RotateUntied(basis, Vu0::Q(turn.r[0]));
                r.r[0] = x;
                Vu0::Q(y) = Vu0::RotateUntied(basis, Vu0::Q(turn.r[1]));
                r.r[1] = y;
                Vu0::Q(z) = Vu0::RotateUntied(basis, Vu0::Q(turn.r[2]));
                r.r[2] = z;
                e->rotation[0] = r.r[0];
                e->rotation[1] = r.r[1];
                e->rotation[2] = r.r[2];
            }
            // On a steep surface the mark slides slowly down it.
            if (__builtin_fabsf(normal->z) < 0.7f) {
                Vec4 up = *normal;
                Mat3 arc;
                up.z = zero;
                BuildShortestArcRotation(&up, normal, &arc);
                Vu0::Q(e->velocity) = Vu0::Rotate(arc, Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-50.0f)));
            }
        }
    }
    if (out != 0) {
        *out = e;
    }
}

// Impact handler: ignores the colliders of four kinds, otherwise attaches a hit mark to the
// object hit (unless it is of kind 0x1F) and removes the effect; gives 1 when it handled it.
s32 HandleEffectImpact(Effect* self, PlacedObject* other, void* point, void* normal)
{
    u32 i;
    for (i = 0; i < 4; i++) {
        if (IsObjectOfKind(other->root, g_effectImpactIgnoredKinds[i]) != 0) {
            return 0;
        }
    }
    if (IsObjectOfKind(other, 0x1F) == 0) {
        AttachHitMarkEffect(self, self->mode, other, (Vec4*)point, (Vec4*)normal, 0);
    }
    RemoveEffect(self);
    return 1;
}

// Updates the effect and removes it when the object it follows is no longer attached.
void UpdateEffectUntilDetached(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    BaseObject* h = (BaseObject*)self->host;
    if (h != 0) {
        if (IsObjectAttached(h) == 0) {
            RemoveEffect(self);
        }
    }
}

// Draws a hit mark at its position and rotation, which are stored in the frame of the object it
// is attached to, converted to world coordinates.
void DrawHitMarkEffect(Effect* self, void* camera)
{
    u8 scratch[0x40];

    TransformPointBetweenFrames((PlacedObject*)self->host, 0, (Vec4*)&self->pos, (Vec4*)scratch);
    // stack scratch, not an object
    TransformRotationBetweenFrames((PlacedObject*)self->host, 0, (Mat3*)self->rotation, (Mat3*)(scratch + 0x10));
    // stack scratch, not an object
    DrawEffectAt(self, (Camera*)camera, (Vec4*)scratch, (f32 (*)[4])(scratch + 0x10));
}

// Gives the effect a random orientation: a basis built around a random axis (x and y in -1..1,
// z in 0.2..1.0).
void SetRandomEffectSpin(Effect* self)
{
    Quad16 axis;
    f32 x = RandomFloatInRange(-1.0f, 1.0f);
    f32 y = RandomFloatInRange(-1.0f, 1.0f);
    f32 z = RandomFloatInRange(0.1f, 0.9f) + 0.1f;
    Vu0::Q(axis) = Vu0::FromFloats(x, y, z);
    BuildBasisFromX((Vec4*)&axis, (Mat3*)self->rotation);
}

// A quadratic in z (poly[0] + poly[1] z + poly[2] z^2), clamped to range[0]..range[1]; the same
// inline as player_state2.cpp's.
static inline f32 EvalClampedQuadratic(const f32* poly, const f32* range, f32 z)
{
    f32 v = poly[0] + z * (poly[1] + z * poly[2]);
    f32 lo = range[0];
    f32 hi = range[1];
    if (v < lo) {
        v = lo;
    } else if (hi < v) {
        v = hi;
    }
    return v;
}

// Turns an effect by angle about the second row of rot (its placement): the turn built into the
// caller's matrix, then the velocity and the placement's rows rotated by it, rot's rows read by
// index through the parameter and the result stored through the effect. The parameter is a
// pseudo of the inline's own, without the pointer flag a declared pointer gets, set before the
// call; its row loads may alias the frame's stores, so each waits for the row before
// (docs/TOOLCHAIN.md, "An inline's pointer parameter and frame stores").
static inline void TurnEffectAboutRow(Effect* o, const Mat3& rot, Mat3* turn, f32 angle)
{
    BuildAxisAngleMatrix(&rot.r[1], angle, turn);
    const u128* p = (const u128*)turn;
    u128 row0 = p[0];
    u128 row1 = p[1];
    u128 row2 = p[2];
    Vu0::Q(o->velocity) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(o->velocity));
    const u128* q = (const u128*)&rot;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::RotateRows(row0, row1, row2, q[0]);
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(row0, row1, row2, q[1]);
    r.r[1] = y;
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(row0, row1, row2, q[2]);
    *(Mat3*)o->rotation = r;
}

// v made unit length in place, or set to fallback when shorter than 0.0001; returns the length.
static inline f32 NormalizeInPlace(Vec4* v, const Vec4& fallback)
{
    Vu0::Vec t = Vu0::Vec::Of(*v);
    Vu0::Vec l = Vu0::Length(t);
    if (Vu0::ToFloat(l) < 0.0001f) {
        *v = fallback;
    } else {
        Vu0::Q(*v) = Vu0::DivX(t, l).q;
    }
    return Vu0::ToFloatMoved(l);
}

// A tumbling effect's motion over dt: the placement turned about its own second row at a rate
// from the velocity along its first (g_tumbleSpinCurve, clamped to g_tumbleSpinRange), the velocity's part
// along the motion scaled by g_tumbleAlongDrag towards the speed g_tumbleTargetSpeed and the rest by the drag at
// +0xB0, which is cleared for MoveEffect and put back after. One float scratch holds the spin
// and then the speed: one pseudo with two deaths, which global-alloc places above the block's
// locals in both places ($f4).
void MoveTumblingEffect(Effect* self, f32 dt)
{
    f32 t = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(self->rotation[0])));
    f32 w = EvalClampedQuadratic(g_tumbleSpinCurve, g_tumbleSpinRange, t);
    Mat3 turn;
    TurnEffectAboutRow(self, *(Mat3*)self->rotation, &turn, w * dt);
    f32 drag = self->drag;
    self->dragBits = 0;
    Vec4 along;
    Vec4 across;
    SplitVectorAlongAxis((Vec4*)&self->velocity, self->rotation, &along, &across);
    t = NormalizeInPlace(&along, g_unitXVector);
    Vu0::Q(self->velocity) =
        Vu0::MulXSum(Vu0::Vec::Of(along), Vu0::Vec::Scalar(g_tumbleTargetSpeed + (g_tumbleAlongDrag * dt + 1.0f) * (t - g_tumbleTargetSpeed)),
                     Vu0::Vec::Of(across), Vu0::Vec::Scalar(drag * dt + 1.0f)).q;
    MoveEffect(self, dt);
    self->drag = drag;
}

// Impact handler of the tumbling effect: ignores objects of kinds 0x40 and 6, otherwise attaches a
// hit mark, re-expresses its rotation in the struck object's frame and removes the effect.
s32 HandleTumblingEffectImpact(Effect* self, void* hit, void* point, void* normal)
{
    PlacedObject* other = (PlacedObject*)hit;
    u8 out[0x10];
    void* p;

    if (IsObjectOfKind(other->root, 0x40) != 0) {
        return 0;
    }
    if (IsObjectOfKind(other->root, 6) != 0) {
        return 0;
    }
    AttachHitMarkEffect(self, self->objectBits, other, (Vec4*)point, (Vec4*)normal, (Effect**)out);
    p = *(void**)out;
    if (p != 0) {
        TransformRotationBetweenFrames(0, other, (Mat3*)((Effect*)p)->rotation, (Mat3*)((Effect*)p)->rotation);
    }
    RemoveEffect(self);
    return 1;
}

// Whether other can be aimed at from the source record: it is not the record's own target and
// does not have bit 43 of its flags set.
s32 IsEffectAimCandidate(EffectSpawnerRecord* self, Collider* other)
{
    u64 flag = 0x8000;

    flag <<= 28;
    if ((other->colliderFlags & flag) != 0) {
        return 0;
    }
    return other != self->target;
}

// Aims an effect along its direction: works out how far it can travel from the peak of the
// source's curve and sweeps that segment against the candidate colliders; if something is hit the
// speed is cut to the distance of the hit. The speed times the curve becomes the effect's scale
// (scaleCurveQuad), its orientation is built from the direction and the direction is cleared.
void AimEffectAtNearestObject(Effect* self, EffectSpawnerRecord* src)
{
    // The highest value the source's scale curve reaches over the life.
    f32* poly = src->poly1C0;
    f32 speed = self->scaleCurve[0];
    f32 peak = poly[0];
    f32 a = peak;
    f32 b = poly[1];
    f32 c = poly[2];
    peak = (a + b + c) >? peak;
    if (0.0001f < __builtin_fabsf(c)) {
        f32 t = -b / (c + c);
        peak = (a + t * (b + t * c)) >? peak;
    }
    Vec4 end;
    ColliderSpan span;
    s32 n;
    Collider** list;
    s128 tq;
    s128 uq;
    // Shorten the reach to the first object in the way.
    f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
    f32 reach = speed * peak;
    Vec4* from = (Vec4*)&self->pos;
    Vu0::Q(self->velocity) = Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitZVector));
    Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(*from), Vu0::Q(self->velocity), Vu0::Scalar(reach * 100.0f));
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, 0, from, &end, (s32 (*)(void*, Collider*))IsEffectAimCandidate, src, &n, &list);
    if (FindNearestSpanObject(1, from, &end, n, list, &span) != 0) {
        speed = speed * span.time[0];
    }
    PopBackMemoryMark();
    StoreFloatAsQuadword((u128*)&tq, speed);
    s128 tv = tq;
    CopyQuadword((u128*)&uq, poly);
    StoreQuadword((u128*)&self->scaleCurveQuad, ScaleQuadword(tv, uq));
    BuildBasisFromX((Vec4*)&self->velocity, (Mat3*)self->rotation);
    Vu0::Q(self->velocity) = Vu0::Zero();
}

// Places an effect at a source record's point (converted from the source's target's frame to
// world coordinates) and copies two of its values.
void PlaceEffectAtSource(Effect* dst, void* source)
{
    EffectSpawnerRecord* src = (EffectSpawnerRecord*)source;
    TransformPointBetweenFrames((PlacedObject*)src->target, 0, &src->sourcePoint, (Vec4*)&dst->pos);
    dst->dragBits = 0;
    dst->spinDragBits = 0;
    dst->mode = src->placedMode;
    dst->i124 = src->kindFlag;
}

// The streak from the place along the velocity's direction, 100 long, drawn with the world's
// template slot 11, or DrawEffectAt in the velocity's frame. The template is read first, before
// the stores of dir and tail: a load through the world pointer would wait for them (docs/TOOLCHAIN.md,
// "A pointer read before the frame stores").
void DrawStreakedEffect(Effect* self, void* camera)
{
    if (self->objectBits == 0) {
        BaseObject* beamTemplate = g_currentWorld->keyedObjects[11];
        Vec4 dir;
        Vec4 tail;
        u128 v = Vu0::Q(self->velocity);
        Vu0::Q(dir) = v;
        Vu0::Q(dir) = Vu0::DivX(v, Vu0::Length(v));
        Vu0::Q(tail) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(dir), Vu0::Scalar(100.0f));
        DrawBeamBetweenPoints((PlacedObject*)beamTemplate, (PlacedObject*)camera, &tail, (Vec4*)&self->pos, 10.0f, 1.0f);
    } else {
        Mat3 rot;
        BuildBasisFromXAndYHint((Vec4*)&self->velocity, (Vec4*)((Camera*)camera)->forward, &rot);
        DrawEffectAt(self, (Camera*)camera, (Vec4*)&self->pos, (f32 (*)[4])&rot);
    }
}

// The contact method of a streaked effect: when it checks (i124) it first sends the object it hit
// an event of ATTACK_KIND_PROJECTILE and removes itself if an object takes it. If it bounces (mode)
// it moves to the hit point and reflects its velocity (the part along the hit direction scaled by
// -0.85 to -0.95, the others given up to 400 of random spread); otherwise it is removed. Always
// gives 1.
s32 HandleStreakedEffectImpact(Effect* self, PlacedObject* hit, Vec4* where, Vec4* dir)
{
    if (self->i124 != 0) {
        ObjectEvent ev;
        FillMemory(&ev, 0, 0x40);
        ev.pos = *where;
        ev.velocity = *(Vec4*)&self->velocity;
        ev.target = hit;
        ev.source = self->owner;
        ev.attackMask = ATTACK_KIND_PROJECTILE;
        if (DeliverObjectEvent(&ev, 0, 0) != 0) {
            goto remove;
        }
    }
    if (self->mode != 0) {
        Mat3 basis;
        Vec4 v;
        *(Vec4*)&self->pos = *where;
        BuildBasisFromX(dir, &basis);
        Vu0::Q(v) = Vu0::RotateTransposed(basis, Vu0::Q(self->velocity));
        v.x *= RandomFloatInRange(-0.95f, -0.85f);
        v.y += RandomFloatInRange(-400.0f, 400.0f);
        v.z += RandomFloatInRange(-400.0f, 400.0f);
        Vu0::Q(self->velocity) = Vu0::Rotate(basis, Vu0::Q(v));
        return 1;
    }
remove:
    RemoveEffect(self);
    return 1;
}

// Sets up an effect's spin: scales its life by a random factor, copies three floats of the source
// record (+0x1F0) and gives it a random spin on each axis of up to 10 times the spin-speed curve of
// its velocity's length.
void RandomizeEffectSpin(Effect* self, EffectSpawnerRecord* src)
{
    self->life *= RandomFloatInRange(g_spinLifeScaleRange[0], g_spinLifeScaleRange[1]);
    f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
    f32 t;
    self->radius = src->radius;
    self->bounce = src->bounce;
    self->friction = src->friction;
    ClampedQuadratic::Get(t, (const QuadraticCoeffs*)g_spinSpeedCurve, len);
    f32 s = t * 10.0f;
    f32* p = (f32*)&self->spin;
    for (s32 i = 2; i >= 0; i--) {
        *p++ = RandomFloatInRange(-s, s);
    }
}

// Contact handler that ignores objects of kind 6 and otherwise defers to HandleEffectContact.
s32 HandleEffectContactUnlessKind6(Effect* self, PlacedObject* other, void* point, void* normal)
{
    if (IsObjectOfKind(other->root, 6) != 0) {
        return 0;
    }
    return HandleEffectContact(self, other, point, normal);
}

// A spinning effect drawn at its centre moved along g_unitZVector by its radius.
void DrawSpinningEffect(Effect* self, void* camera)
{
    Vec4 pos;
    Vec4 k;
    Vu0::Q(k) = Vu0::FromFloatAt(self->radius);
    Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(g_unitZVector), Vu0::Q(k));
    DrawEffectAt(self, (Camera*)camera, &pos, (f32 (*)[4])self->rotation);
}

// Initialiser of the camera-facing effect: life 0.5 s and its own alpha and size curves.
void InitFacingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    f32 half = 0.5f;
    self->life = half;
    self->objectBits = (s32)g_currentWorld->keyedObjects[18];
    self->alphaCurve = *(EffectQuad*)g_facingEffectAlphaCurve;
    self->scaleCurveQuad = *(EffectQuad*)g_facingEffectSizeCurve;
}

// Draws a facing effect: an object turned to the camera, scaled and faded by the distance and
// by the effect's age.
void DrawFacingEffect(Effect* self, Camera* cam)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 scale;
    Mat3 axis;
    Mat3 basis;
    Mat3 rot;
    EffectDraw draw;
    PlacedObject* o = (PlacedObject*)self->object;
    // Turn to face the camera; its size and alpha come from its age and its distance.
    if (o != 0) {
        TransformPointBetweenFrames((PlacedObject*)self->host, 0, (Vec4*)&self->pos, &pos);
        u128 r = Vu0::ScalarAt(o->boundRadius);
        u128 ones = Vu0::Ones();
        u128 d = Vu0::Sub(Vu0::Q(pos), Vu0::Q(cam->position));
        if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), d, ones, r) ^ 0xF0) != 0) {
            RemoveEffect(self);
            return;
        }
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(pos));
        BuildBasisFromXAndZHint(&dir, (const Vec4*)&g_unitZVector, &basis);
        f32 t = (g_gameTime - self->start) / self->life;
        f32 k = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(dir))) * 0.001f;
        f32 s = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, t);
        f32 near;
        ClampedQuadratic::Clamp(near, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_facingEffectNearCurve, k), (const ValueRange*)g_facingEffectNearRange);
        Vu0::Q(scale) = Vu0::Splat(s * near);
        f32 a;
        ClampedQuadratic::Get(a, (const QuadraticCoeffs*)&self->alphaCurve, t);
        f32 fade;
        ClampedQuadratic::Clamp(fade, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_facingEffectFadeCurve, k), (const ValueRange*)g_facingEffectFadeRange);
        draw.alpha = a * fade;
        draw.scale = 1.0f;
        BuildAxisAngleMatrix(&g_unitXVector, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_facingEffectRollCurve, t), &axis);
        MulRotationRowsX(&rot, basis, axis);
        BuildScaledTransformMatrix(&pos.x, (f32(*)[4])&rot, &scale.x, draw.m);
        ((PlacedObject*)self->object)->desc02()->queueModelParts((PlacedObject*)self->object, cam, &draw);
    }
}

// Initialiser of the delayed effect: keeps x and 1 - x as its two scale values.
void InitDelayedEffect(Effect* self, void* pos, f32 x, s32 flags)
{
    InitEffect(self, pos, x, flags);
    self->alphaCurve = *(EffectQuad*)&g_unitXQuad;
    self->scaleCurve[0] = x;
    self->scaleCurve[1] = 1.0f - x;
    *(s32*)&self->scaleCurve[2] = 0;
}

// Takes the source object's pose (+0x134) and lets it go: the effect starts there and moves
// over its life to where its target object (+0x20) will be then, turning by the rotation
// between the two frames.
void TakeDelayedEffectSourcePose(Effect* self)
{
    Vec4 pos;
    Mat3 rot;
    Mat3 turn;
    PlacedObject* src = (PlacedObject*)self->source;
    *(Vec4*)&self->pos = src->worldPos;
    self->rotation[0] = src->worldRot.r[0];
    self->rotation[1] = src->worldRot.r[1];
    self->rotation[2] = src->worldRot.r[2];
    ComputeObjectFrameAtTime((PlacedObject*)self->object, 0, self->life, &pos, &rot, 0, 0);
    Vu0::Q(self->velocity) = Vu0::MulXSum(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.0f / self->life),
                                     Vu0::Q(self->accelerationQuad), Vu0::Scalar(self->life * -0.5f));
    MultiplyMatrices3x3(&rot, (Mat3*)self->rotation, &turn);
    MatrixToAxisAngle(&turn, &self->turnAngle, (Vec4*)&self->turnAxis);
    if (0.0f < self->turnAngle) {
        self->turnAngle = self->turnAngle + 6.28318548f;
    } else {
        self->turnAngle = self->turnAngle - 6.28318548f;
    }
    ((BaseObject*)self->source)->desc->removeFromParent((BaseObject*)self->source);
    self->source = 0;
}

// The product a b with MulRotationRowsX's locals, its rows stored to out as quadwords.
static inline void MulRows(Vec4* out, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 row0 = p[0];
    u128 row1 = p[1];
    u128 row2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[0]));
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[1]));
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[2]));
    Vu0::Q(out[0]) = Vu0::Q(r.r[0]);
    Vu0::Q(out[1]) = Vu0::Q(r.r[1]);
    Vu0::Q(out[2]) = Vu0::Q(r.r[2]);
}

// An effect homing on its object's frame at the end of its life (once started): its position
// and velocity steered there through EvaluateHermiteVectorSegment over the time left, and its placement the
// object's rotation then, turned about turnAxis by turnAngle times the share of its life left.
void MoveDelayedEffect(Effect* self, f32 dt)
{
    Vec4 pos;
    Vec4 endTangent;
    Vec4 newPos;
    Vec4 newVel;
    Mat3 rot;
    Mat3 turn;
    f32 t;

    // Steer along a curve that ends on the object's frame when the life runs out.
    if (!(g_gameClock.time < self->start)) {
        self->prevPos = self->pos;
        t = self->start + self->life - g_gameClock.time;
        t = dt >? t;
        ComputeObjectFrameAtTime((PlacedObject*)self->object, 0, t, &pos, &rot, 0, 0);
        u128 d = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos));
        u128 w1 = Vu0::Scalar(1.5f / t);
        u128 w2 = Vu0::Scalar(-0.5f);
        u128 w3 = Vu0::Scalar(0.25f);
        u128 c = Vu0::MulX(Vu0::Q(self->accelerationQuad), Vu0::Scalar(t));
        Vu0::Q(endTangent) = Vu0::MulXSum3(d, w1, Vu0::Q(self->velocity), w2, c, w3);
        EvaluateHermiteVectorSegment(t, dt, 1.0f, (const Vec4*)&self->pos, (const Vec4*)&self->velocity, &pos, &endTangent, &newPos, &newVel, 0);
        BuildAxisAngleMatrix((Vec4*)&self->turnAxis, self->turnAngle * t / self->life, &turn);
        self->pos = *(EffectQuad*)&newPos;
        self->velocity = *(EffectQuad*)&newVel;
        MulRows(self->rotation, turn, rot);
    }
}

// Update of the delayed effect: once started, copies the source pose while i134 is set; at the end
// of its life calls slot 2 of the object it holds and removes itself.
void UpdateDelayedEffect(Effect* self)
{
    if (self->start <= g_gameClock.time) {
        if (self->sourceBits != 0) {
            TakeDelayedEffectSourcePose(self);
        }
    }
    f32 span = g_gameClock.time - self->start;
    if (self->life < span) {
        BaseObject* o = (BaseObject*)self->object;
        o->desc->addToParent(o);
        RemoveEffect(self);
    }
}

// Draws the effect only once its start time has come.
void DrawDelayedEffect(Effect* self, void* camera)
{
    if (g_gameTime < self->start) {
        return;
    }
    DrawEffect(self, camera);
}

// Finds the object (by id and name from the source record) that the effect follows and copies the
// record's rate value.
void ResolveEffectTarget(Effect* self, void* otherv)
{
    EffectSpawnerRecord* other = (EffectSpawnerRecord*)otherv;
    self->host = FindFirstObjectById(g_currentWorld, 0x104, other->targetId, other->target);
    self->messageRate = other->messageRate;
}

// Updates the effect, and sends the object it is tied to (host) a kind 4 message at the
// effect's position messageRate times per unit of scale, carrying the remainder over.
void SendEffectMessagesAtRate(Effect* self, f32 scale)
{
    UpdateEffect(self, scale);
    if (self->host == 0) return;
    f32 t = scale * self->messageRate;
    f32 v = self->messageCarry + t;
    self->messageCarry = v;
    if (!(1.0f <= v)) return;
    f32 nv;
    do {
        SlotMessage buf;
        buf.kind = 4;
        buf.qb = *(Quad16*)&self->pos;
        BaseObject* obj = (BaseObject*)self->host;
        obj->desc->receiveMessage(obj, &buf);
        nv = self->messageCarry - 1.0f;
        self->messageCarry = nv;
    } while (1.0f <= nv);
}

LINKER_REMNANT(func_001A3AC8);
