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

// The effect kinds, the numbers CreateEffect takes, named after their tables (GetEffectKindTable;
// include/effect.h says what each does). There is no kind 1.
enum EffectKind {
    EFFECT_KIND_BASIC = 0,
    EFFECT_KIND_FALLING = 2,
    EFFECT_KIND_RISING = 3,
    EFFECT_KIND_IMPACT = 4,             // the flash where a falling effect lands (EndEffectWithImpact)
    EFFECT_KIND_GROWING = 5,
    EFFECT_KIND_SHRINKING_FALL = 6,
    EFFECT_KIND_DROPPING = 7,
    EFFECT_KIND_STREAK = 8,
    EFFECT_KIND_SCALED = 9,
    EFFECT_KIND_TRAIL_SEGMENT = 10,     // one piece of a trail (SplitTrailSegment makes the next)
    EFFECT_KIND_SPAWNING = 11,
    EFFECT_KIND_FOLLOW_UP = 12,
    EFFECT_KIND_WIDE_TRAIL_SEGMENT = 13,
    EFFECT_KIND_SHORT_FALLING = 14,
    EFFECT_KIND_EMITTER = 15,
    EFFECT_KIND_CAMERA_SPACE = 16,
    EFFECT_KIND_LONG_STREAK = 17,
    EFFECT_KIND_PHASED = 18,
    EFFECT_KIND_PROJECTILE = 19,
    EFFECT_KIND_HIT_MARK = 20,
    EFFECT_KIND_TUMBLING = 21,
    EFFECT_KIND_AIMED = 22,
    EFFECT_KIND_STREAKED = 23,
    EFFECT_KIND_SPINNING = 24,          // the one kind with its own radius, bounce and friction
    EFFECT_KIND_FACING = 25,
    EFFECT_KIND_DELAYED = 26,
    EFFECT_KIND_MESSAGE = 27,
};

// What a trail segment's far end follows (Effect::mode).
enum TrailAnchor {
    TRAIL_ANCHOR_FIXED = 0,             // its own point prevPos, carried by the velocity
    TRAIL_ANCHOR_EFFECT = 1,            // another effect (anchorEffect)
    TRAIL_ANCHOR_OBJECT = 2,            // a placed object (anchorObject)
    TRAIL_ANCHOR_NEXT_SEGMENT = 3,      // the segment split off after it (anchorEffect)
};

// The message an effect's end hooks get when its last use goes (ReleaseEffect).
#define EFFECT_ENDED_MESSAGE 0x10

// The world's keyed objects (World::keyedObjects) the effects show.
#define KEYED_FALLING_EFFECT_OBJECT 1
#define KEYED_IMPACT_EFFECT_OBJECT 2
#define KEYED_GROWING_EFFECT_OBJECT 3
#define KEYED_STREAK_EFFECT_OBJECT 4
#define KEYED_SCALED_EFFECT_OBJECT 5
#define KEYED_DROPPING_EFFECT_OBJECT 6
#define KEYED_BEAM_EFFECT_OBJECT 7      // the beam of trail segments and of a dropping effect's streak
#define KEYED_SPAWNING_EFFECT_OBJECT 8
#define KEYED_FOLLOW_UP_EFFECT_OBJECT 9
#define KEYED_WIDE_TRAIL_EFFECT_OBJECT 10
#define KEYED_STREAKED_BEAM_OBJECT 11   // DrawStreakedEffect's beam when the effect has no object
#define KEYED_STRIP_EFFECT_OBJECT 16    // the long streak's and the phased effect's
#define KEYED_FACING_EFFECT_OBJECT 18

// Bits of PlacedObject::flags: fadeCullMode (bits 28-29; 2 reads fadeDistanceFar), the 2-bit
// field at bits 40-41 [inference: a draw mode], bit 38 (the owner is done: UpdateEffectOwner
// removes it) and bit 35 (onSet: an anchor object that has it set lets its trail go).
#define OBJECT_FADE_CULL_MODE_MASK ((u64)3 << 28)
#define OBJECT_FADE_CULL_BY_FAR_DISTANCE ((u64)2 << 28)
#define OBJECT_BITS_40_41_MASK ((u64)3 << 40)
#define OBJECT_BITS_40_41_ONE ((u64)1 << 40)
#define OBJECT_DONE ((u64)1 << 38)
#define OBJECT_ON_SET ((u64)1 << 35)

// Bits of Collider::colliderFlags: effects pass through an object with bit 42 (every effect owner
// has it, so effects never hit each other's owners), and through a part with bit 43 unless the part
// moves (class flag 0x80) [inference]; bit 51 is set on every effect owner [inference].
#define COLLIDER_EFFECTS_PASS ((u64)1 << 42)
#define COLLIDER_EFFECTS_PASS_STILL_PART ((u64)1 << 43)
#define COLLIDER_BIT_51 ((u64)1 << 51)

// A class flag (BaseObjectDescriptor::flags): the object moves, so a hit takes on its motion.
#define CLASS_FLAG_MOVING 0x80
// A class flag: the object is a collider, with a mesh (HandleEffectContact bounces off its vertices).
#define CLASS_FLAG_COLLIDER 2

// The largest float (an empty box's min corner starts at it).
#define EFFECT_FLT_MAX 3.4028235e+38f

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

// A hit on a moving object (HandleEffectContact): the effect's velocity goes half way to the
// object's motion there, reaches it over 0.5 s, the effect ends then, and a brief effect 1.5 times
// its size is left at the contact.
f32 g_attachedHitDuration = 0.5f;

f32 g_attachedHitBlend = 0.5f;

f32 g_attachedHitBriefScale = 1.5f;

// The least upward speed an effect bounces off a surface with (HandleEffectContact), and the life
// left to one lifted to it.
f32 g_effectFloorZ = 200.0f;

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

// The effect owner CreateEffect and the spawners put effects in: with exclusive 0 the world's shared
// owner when there is one, otherwise one taken from the free list and added to the world (it
// becomes the shared one when exclusive is 0). Null when the free list is empty.
EffectOwner* AcquireEffectOwner(World* self, s32 exclusive)
{
    if (exclusive == 0 && self->sharedEffectOwner != 0) {
        return self->sharedEffectOwner;
    }
    EffectOwner* owner = self->freeEffectOwners;
    if (owner != 0) {
        self->freeEffectOwners = owner->nextFree;
        owner->exclusive = exclusive;
        owner->desc->addToParent(owner);
        if (exclusive == 0) {
            self->sharedEffectOwner = owner;
        }
    }
    return owner;
}

// Initialiser of class 0x1E: a collider whose list of effects is linked through Effect::next,
// faded by its far distance (1e10, so never faded out) and that effects pass through.
void InitEffectOwner(EffectOwner* self)
{
    InitCollider(self);
    SetListLinkOffset(&self->effects, 0x10);
    // The statements are interleaved as retail schedules them.
    u64 flags = self->flags;
    flags &= ~OBJECT_FADE_CULL_MODE_MASK;
    flags |= OBJECT_FADE_CULL_BY_FAR_DISTANCE;
    u64 colliderFlags = self->colliderFlags;
    colliderFlags |= COLLIDER_EFFECTS_PASS;
    flags &= ~OBJECT_BITS_40_41_MASK;
    colliderFlags |= COLLIDER_BIT_51;
    f32 farDistance = 1e10f;
    flags |= OBJECT_BITS_40_41_ONE;
    self->colliderFlags = colliderFlags;
    self->fadeDistanceFar = farDistance;
    self->flags = flags;
}

// Copies a spawner record's bounds margin to the effect owner (MoveEffectsAndBounds grows the
// owner's box by it).
void CopyEffectOwnerMargin(EffectOwner* self, EffectSpawnerRecord* record)
{
    self->boundsMargin = record->boundsMargin;
}

// Slot 7 of the effect owner: removes every effect it holds, puts it back on the world's free
// list (no longer the shared owner if it was) and unregisters its collider.
void ReleaseEffectOwner(EffectOwner* self)
{
    ListWalk walk(&self->effects);
    Effect* effect = (Effect*)walk.First();
    while (effect != 0) {
        RemoveEffect(effect);
        effect = (Effect*)walk.Next();
    }
    self->nextFree = self->world->freeEffectOwners;
    self->world->freeEffectOwners = self;
    if (self == self->world->sharedEffectOwner) {
        self->world->sharedEffectOwner = 0;
    }
    UnregisterCollider(self);
}

// Slot 27 of the effect owner (table offset 0x7C), its move: moves every effect that has started
// (its kind's move with the frame time) and rebuilds the owner's bounds: the box of every effect's
// current and previous point, grown by boundsMargin, the owner at its centre and its radii reaching
// a corner.
void MoveEffectsAndBounds(EffectOwner* self, f32 dt)
{
    ListWalk walk(&self->effects);
    // Move each started effect and take the box of its path this frame.
    self->boundsMin.x = self->boundsMin.y = self->boundsMin.z = EFFECT_FLT_MAX;
    self->boundsMax.x = self->boundsMax.y = self->boundsMax.z = -EFFECT_FLT_MAX;
    Effect* effect = (Effect*)walk.First();
    while (effect != 0) {
        if (effect->start <= g_gameClock.time) {
            effect->vt->move(effect, dt);
        }
        Vu0::Q(self->boundsMin) = Vu0::Min(Vu0::Q(self->boundsMin), Vu0::Min(Vu0::Q(effect->pos), Vu0::Q(effect->prevPos)));
        Vu0::Q(self->boundsMax) = Vu0::Max(Vu0::Q(self->boundsMax), Vu0::Max(Vu0::Q(effect->pos), Vu0::Q(effect->prevPos)));
        effect = (Effect*)walk.Next();
    }
    if (self->boundsMargin != 0.0f) {
        Vec4 margin;
        Vu0::Q(margin) = Vu0::Splat(self->boundsMargin);
        Vu0::Q(self->boundsMin) = Vu0::Sub(Vu0::Q(self->boundsMin), Vu0::Q(margin));
        Vu0::Q(self->boundsMax) = Vu0::Add(Vu0::Q(self->boundsMax), Vu0::Q(margin));
    }
    // The owner sits at the box's centre, its radii reaching the box's corner.
    Vec4 center;
    const PlacedObjectDescriptor* desc = self->desc02();
    Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(self->boundsMin), Vu0::Scalar(0.5f), Vu0::Q(self->boundsMax), Vu0::Scalar(0.5f));
    desc->setPosition(self, &center);
    f32 radius = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(center), Vu0::Q(self->boundsMax))));
    self->outerRadius = radius;
    self->sphereRadius = radius;
    self->boundRadius = radius;
    self->f2A4 = radius;
}

// Slot 50 of the effect owner (class 0x1E, updateBounds): does nothing, so the bounds stay as
// MoveEffectsAndBounds left them.
void KeepEffectOwnerBounds(void) {}

// Slot 17 of the effect owner, its per-frame update: runs each started effect's update (holding a
// use of it so it may remove itself), then removes the owner from the world when it is done or has
// no effects left, or else collides its effects.
void UpdateEffectOwner(EffectOwner* self, f32 dt)
{
    ListFrame walk;
    BeginListWalk::Of(&walk, &self->effects);
    Effect* effect;
    while ((effect = NextEffect::Of(&walk)) != 0) {
        if (effect->start >= g_gameClock.time) {
            continue;
        }
        CountEffectUse(effect);
        effect->vt->update(effect, dt);
        ReleaseEffect(effect);
    }
    if ((self->flags & OBJECT_DONE) != 0 || IsListEmpty(&self->effects) != 0) {
        self->desc->removeFromParent(self);
    } else {
        CollideEffects(self);
    }
    ClearRootTries(self);
    g_activeListFrames = walk.prev;
}

// Tests the owner's effects against the colliders it is in contact with: for each part of a
// contacted object (unless effects pass through it) it sweeps every started effect from its
// previous point to its current one through the part's tree, and gives each hit (up to four) to the
// effect's contact method until one accepts. Only for an exclusive owner (exclusive 1).
void CollideEffects(EffectOwner* self)
{
    if (self->exclusive != 1) return;
    ContactRow* contact;
    for (contact = self->contacts->head; contact != 0; contact = contact->next) {
        ListFrame partWalk;
        BeginListWalk::Of(&partWalk, &contact->other->parts);
        if (contact->other->colliderFlags & COLLIDER_EFFECTS_PASS) {
            EndListWalk::Of(&partWalk);
            continue;
        }
        Collider* part;
        for (part = (Collider*)NextListItem::Of(&partWalk); part != 0; part = (Collider*)NextListItem::Of(&partWalk)) {
            ListFrame effectWalk;
            void* nearNodes;
            ColliderSpan hits[4];
            BeginListWalk::Of(&effectWalk, &self->effects);
            if ((part->colliderFlags & COLLIDER_EFFECTS_PASS_STILL_PART) && (part->desc->flags & CLASS_FLAG_MOVING) == 0) {
                EndListWalk::Of(&effectWalk);
                continue;
            }
            // Narrow the part's tree to the nodes near the owner's sphere (12-byte entries); when
            // none is near, nothing is swept.
            // The goto stays: a flag tested before the sweep and a do/while(0) with break were tried,
            // and both compile to longer code.
            PushBackMemoryMark();
            if (part->tree.count > 0) {
                nearNodes = AllocateBackMemory(part->tree.count2 * 12);
                if (QueryPlaneTreePoint((PlaneTreeNode*)part->tree.nodes, &self->worldPos, self->outerRadius, (PlaneTreeOutput*)&nearNodes) != 2) goto done;
                nearNodes = (u8*)nearNodes - 12;
            } else {
                nearNodes = 0;
            }
            // Sweep each started effect through the part; the first hit it accepts ends its tests.
            {
                Effect* effect;
                for (effect = (Effect*)NextListItem::Of(&effectWalk); effect != 0; effect = (Effect*)NextListItem::Of(&effectWalk)) {
                    if (effect->start >= g_gameClock.time) continue;
                    s32 hitCount = CollectColliderSpansInTree(part, nearNodes, &effect->prevPos, &effect->pos, 4, hits);
                    s32 i;
                    for (i = 0; i < hitCount; i++) {
                        ColliderSpan* hit = &hits[i];
                        if (hit->time[0] == 0.0f) continue;
                        if (effect->vt->handleContact(effect, part, hit, &hit->q[2]) != 0) break;
                    }
                }
            }
        done:
            PopBackMemoryMark();
            EndListWalk::Of(&effectWalk);
        }
        EndListWalk::Of(&partWalk);
    }
    if (IsListEmpty(&self->effects) != 0) {
        self->desc->removeFromParent(self);
    }
}

// Slot 37 of the effect owner: draws every effect of its list whose start time has passed (each
// kind's draw).
void DrawEffects(EffectOwner* self, void* camera, void* matrix)
{
    ListFrame walk;
    BeginListWalk::Of(&walk, &self->effects);
    Effect* effect;
    while ((effect = NextEffect::Of(&walk)) != 0) {
        // Not "start < time": retail tests start >= time and skips (c.le.s with the branch flipped).
        if (!(effect->start >= g_gameClock.time)) {
            effect->vt->draw(effect, camera);
        }
    }
    g_activeListFrames = walk.prev;
}

// Gives the table of functions of an effect kind (CreateEffect): one of the g_*EffectMethods tables
// of the class descriptors, null for kind 1 and any number past the last kind.
const EffectKindMethods* GetEffectKindTable(u32 kind)
{
    switch (kind) {
    case EFFECT_KIND_BASIC: return (const EffectKindMethods*)(g_basicEffectMethods);
    case EFFECT_KIND_FALLING: return (const EffectKindMethods*)(g_fallingEffectMethods);
    case EFFECT_KIND_RISING: return (const EffectKindMethods*)(g_risingEffectMethods);
    case EFFECT_KIND_IMPACT: return (const EffectKindMethods*)(g_impactEffectMethods);
    case EFFECT_KIND_GROWING: return (const EffectKindMethods*)(g_growingEffectMethods);
    case EFFECT_KIND_SHRINKING_FALL: return (const EffectKindMethods*)(g_shrinkingFallEffectMethods);
    case EFFECT_KIND_DROPPING: return (const EffectKindMethods*)(g_droppingEffectMethods);
    case EFFECT_KIND_STREAK: return (const EffectKindMethods*)(g_streakEffectMethods);
    case EFFECT_KIND_SCALED: return (const EffectKindMethods*)(g_scaledEffectMethods);
    case EFFECT_KIND_TRAIL_SEGMENT: return (const EffectKindMethods*)(g_trailSegmentEffectMethods);
    case EFFECT_KIND_SPAWNING: return (const EffectKindMethods*)(g_spawningEffectMethods);
    case EFFECT_KIND_FOLLOW_UP: return (const EffectKindMethods*)(g_followUpEffectMethods);
    case EFFECT_KIND_WIDE_TRAIL_SEGMENT: return (const EffectKindMethods*)(g_wideTrailSegmentEffectMethods);
    case EFFECT_KIND_SHORT_FALLING: return (const EffectKindMethods*)(g_shortFallingEffectMethods);
    case EFFECT_KIND_EMITTER: return (const EffectKindMethods*)g_emitterEffectMethods;
    case EFFECT_KIND_CAMERA_SPACE: return (const EffectKindMethods*)(g_cameraSpaceEffectMethods);
    case EFFECT_KIND_LONG_STREAK: return (const EffectKindMethods*)(g_longStreakEffectMethods);
    case EFFECT_KIND_PHASED: return (const EffectKindMethods*)(g_phasedEffectMethods);
    case EFFECT_KIND_PROJECTILE: return (const EffectKindMethods*)(g_projectileEffectMethods);
    case EFFECT_KIND_HIT_MARK: return (const EffectKindMethods*)(g_hitMarkEffectMethods);
    case EFFECT_KIND_TUMBLING: return (const EffectKindMethods*)(g_tumblingEffectMethods);
    case EFFECT_KIND_AIMED: return (const EffectKindMethods*)(g_aimedEffectMethods);
    case EFFECT_KIND_STREAKED: return (const EffectKindMethods*)(g_streakedEffectMethods);
    case EFFECT_KIND_SPINNING: return (const EffectKindMethods*)(g_spinningEffectMethods);
    case EFFECT_KIND_FACING: return (const EffectKindMethods*)(g_facingEffectMethods);
    case EFFECT_KIND_DELAYED: return (const EffectKindMethods*)(g_delayedEffectMethods);
    case EFFECT_KIND_MESSAGE: return (const EffectKindMethods*)(g_messageEffectMethods);
    default: return 0;
    }
}

// Makes an effect of a kind in an owner (the world's shared one when owner is null): takes a
// record from the world's pool, clears it, sets its kind and table, links it into the owner's list
// and counts the list's use of it. Null when no owner or record is free. The caller then runs the
// kind's init with the place.
Effect* CreateEffect(s32 kind, EffectOwner* owner)
{
    if (owner == 0) {
        owner = AcquireEffectOwner(g_currentWorld, 0);
        if (owner == 0) return 0;
    }
    Effect* effect = (Effect*)PopFreeSlot(&owner->world->effectPool);
    if (effect != 0) {
        FillMemory(effect, 0, owner->world->effectPool.size);
        const EffectKindMethods* methods = GetEffectKindTable(kind);
        effect->kind = kind;
        effect->owner = owner;
        effect->vt = methods;
        AppendToList(&owner->effects, effect);
        CountEffectUse(effect);
    }
    return effect;
}

ASM_FUNC(func_0019EB28);

// Takes the effect out of its owner's list and drops the list's use of it (ReleaseEffect).
void RemoveEffect(Effect* self)
{
    RemoveFromList(&self->owner->effects, self);
    ReleaseEffect(self);
}

// Adds a use to the effect (ReleaseEffect drops one; the last frees it).
void CountEffectUse(Effect* self)
{
    self->uses++;
}

// Drops one use of the effect; when the last one goes, runs its kind's release slot, sends each end
// hook the ended message and returns the record to the world's pool.
void ReleaseEffect(Effect* self)
{
    s32 usesLeft = self->uses - 1;
    self->uses = usesLeft;
    if (usesLeft != 0) {
        return;
    }
    void (*release)(Effect*) = self->vt->release;
    if (release != 0) {
        release(self);
    }
    // The hooks are detached first, so none of them sees the list it is being run from.
    EffectEndHook* hooks = self->hooks;
    if (hooks != 0) {
        self->hooks = 0;
        for (EffectEndHook* hook = hooks; hook != 0; hook = hook->next) {
            hook->fn(hook->payload, EFFECT_ENDED_MESSAGE, self);
        }
        ReleaseCallRecords(g_currentWorld, hooks);
    }
    PushFreeSlot(&self->owner->world->effectPool, self);
}

// Slot 6 (end) of the plain kinds: removes the effect when it has hit something.
void EndEffect(Effect* self, s32 hit)
{
    if (hit) RemoveEffect(self);
}

// Cuts the effect's remaining life down to newRemaining seconds, if it is longer, keeping the
// fraction of its curves already played: the life is stretched so that newRemaining is the same
// fraction of it as the time left was, and the start moved back to match.
void ShortenEffectLife(Effect* self, f32 newRemaining)
{
    f32 age = g_gameClock.time - self->start;
    f32 remaining = self->life - age;
    if (newRemaining < remaining) {
        f32 fractionLeft = remaining / self->life;
        f32 life = newRemaining / fractionLeft;
        self->life = life;
        self->start = g_gameClock.time - (1.0f - fractionLeft) * life;
    }
}

// The larger of two floats (max.s; through an inline function, b >? a reads a first and gives
// the result b's register).
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// Slot 7 of most kinds, an effect's contact with a part (CollideEffects). Against a moving object
// (class flag 0x80) it blends half way to the object's motion at the contact, keeps the rest as an
// acceleration over 0.5 s, cuts its life to that and leaves a brief effect there. Otherwise it
// bounces as a solid ball of its radius (inverse inertia 2.5/r^2 for a unit mass), touching at its
// own vertex deepest along the normal when its object is a collider, else at the sphere's point: an
// impulse along the normal with the bounce, then one tilted by the friction against the sliding
// direction, the two blended where the slide stops. Its upward speed is kept to at least
// g_effectFloorZ (then its life is cut short) and it is pushed out of the surface. Always 1.
s32 HandleEffectContact(Effect* self, void* hitPart, void* hitPoint, void* hitNormal)
{
    PlacedObject* other = (PlacedObject*)hitPart;
    Vec4* at = (Vec4*)hitPoint;
    Vec4* normal = (Vec4*)hitNormal;
    f32 radius;
    f32 bounce;
    f32 friction;
    if (self->kind == EFFECT_KIND_SPINNING) {
        radius = self->radius;
        bounce = self->bounce;
        friction = self->friction;
    } else {
        bounce = 0.7f;
        radius = ((PlacedObject*)self->object)->boundRadius;
        friction = 0.8f;
    }
    f32 lifeFraction = (g_gameTime - self->start) / self->life;
    radius *= ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, lifeFraction);
    if (other->desc->flags & CLASS_FLAG_MOVING) {
        // Ride along with a moving object.
        Vec4 target;
        GetAttachedSetPointMotion((AttachedSet*)other, at, (Quad16*)&target, 0);
        Vu0::Vec vel = Vu0::MulAddX(Vu0::Vec::Of(self->velocity), Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(self->velocity)), Vu0::Vec::ScalarAt(g_attachedHitBlend));
        f32 duration = g_attachedHitDuration;
        Vu0::Q(self->velocity) = vel.q;
        Vu0::Q(self->accelerationQuad) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(target), vel), Vu0::Vec::Scalar(duration)).q;
        ShortenEffectLife(self, duration);
        SpawnBriefEffectAt(at, other, radius * g_attachedHitBriefScale);
        return 1;
    }
    // The lever arm from the centre to the touching point.
    Collider* shape = (Collider*)self->object;
    Vu0::Vec n = Vu0::Vec::Of(*normal);
    Vu0::Vec arm;
    if (shape->desc->flags & CLASS_FLAG_COLLIDER) {
        // The mesh vertex lowest along the normal, in the effect's own frame.
        Vec4 localNormal;
        Vu0::Q(localNormal) = Vu0::RotateTransposed(self->rotation, n).q;
        Vec4 vertex;
        Vec4* end = (Vec4*)shape->mesh.verts + shape->mesh.vertCount;
        Vec4 deepest;
        Vu0::Q(deepest) = Vu0::Q(g_zeroVector);
        f32 deepestDot = EFFECT_FLT_MAX;
        for (Vec4* v = (Vec4*)shape->mesh.verts; v < end; v++) {
            Vu0::Q(vertex) = Vu0::Q(*v);
            f32 dot = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(localNormal), Vu0::Vec::Of(vertex)));
            if (dot < deepestDot) {
                Vu0::Q(deepest) = Vu0::Q(vertex);
                deepestDot = dot;
            }
        }
        arm = Vu0::RotateUntied(self->rotation, Vu0::Vec::Of(deepest));
    } else {
        arm = Vu0::MulX(n, Vu0::Vec::Scalar(-radius));
    }
    // First impulse, along the normal: j1 = -(1 + bounce) (rel . n) / (w1 . n), where w1 is the
    // velocity change at the arm per unit impulse (linear plus angular through the inverse inertia).
    Vu0::Vec dir1 = n;
    Vu0::Vec torque1 = Vu0::Cross(arm, dir1);
    Vec4 surfaceVel;
    ComputeObjectMotionInFrame(other, 0, at, &surfaceVel, 0, 0, 0);
    radius = MaxF(radius, 10.0f);
    Vu0::Vec turn = Vu0::Cross(Vu0::Vec::Of(self->spin), arm);
    Vu0::Vec rel = Vu0::Sub(Vu0::Add(Vu0::Vec::Of(self->velocity), turn), Vu0::Vec::Of(surfaceVel));
    Vu0::Vec w1 = Vu0::MulAddX(dir1, Vu0::Cross(torque1, arm), Vu0::Vec::Scalar(2.5f / (radius * radius)));
    f32 j1 = Vu0::ToFloatMoved(Vu0::Dot(rel, n)) * (-1.0f - bounce) / Vu0::ToFloatMoved(Vu0::Dot(w1, n));
    Vu0::Vec after1 = Vu0::MulAddX(rel, w1, Vu0::Vec::Scalar(j1));
    Vu0::Vec slide1 = Vu0::Sub(after1, Vu0::MulX(n, Vu0::Dot(after1, n)));
    // Second impulse: the normal tilted by -friction along the slide that would be left.
    Vu0::Vec minusFriction;
    minusFriction.q = Vu0::Scalar(-friction);
    Vu0::Vec dir2 = n;
    dir2 = Vu0::MulAddX(dir2, Vu0::NormalizeOr(slide1, Vu0::Vec::Of(g_unitXVector)), minusFriction);
    Vu0::Vec torque2 = Vu0::Cross(arm, dir2);
    Vu0::Vec w2 = Vu0::MulAddX(dir2, Vu0::Cross(torque2, arm), Vu0::Vec::Scalar(2.5f / (radius * radius)));
    f32 j2 = Vu0::ToFloatMoved(Vu0::Dot(rel, n)) * (-1.0f - bounce) / Vu0::ToFloatMoved(Vu0::Dot(w2, n));
    Vu0::Vec after2 = Vu0::MulAddX(rel, w2, Vu0::Vec::Scalar(j2));
    Vu0::Vec slide2 = Vu0::Sub(after2, Vu0::MulX(n, Vu0::Dot(after2, n)));
    // Blend the two at the point of the segment slide1-slide2 nearest no slide at all.
    Vec4 slideA;
    Vec4 slideB;
    Vu0::Set(slideA, slide1.q);
    Vu0::Set(slideB, slide2.q);
    f32 along;
    f32 distance;
    MeasurePointToSegment((Vec4*)&g_zeroVector, &slideA, &slideB, &along, &distance);
    *(Vu0::Vec*)&self->velocity = Vu0::Add(Vu0::Vec::Of(self->velocity), Vu0::MulXSum(dir1, Vu0::Vec::Scalar((1.0f - along) * j1), dir2, Vu0::Vec::Scalar(along * j2)));
    *(Vu0::Vec*)&self->spin = Vu0::MulAddX(Vu0::Vec::Of(self->spin), Vu0::MulXSum(torque1, Vu0::Vec::Scalar((1.0f - along) * j1), torque2, Vu0::Vec::Scalar(along * j2)), Vu0::Vec::Scalar(2.5f / (radius * radius)));
    // A weak rebound is lifted to the least upward speed, and the effect soon ends.
    if (((Vec4*)&self->velocity)->z < g_effectFloorZ) {
        ((Vec4*)&self->velocity)->z = g_effectFloorZ;
        ShortenEffectLife(self, g_effectFloorLife);
    }
    // Push it out of the surface, one unit past the contact point.
    f32 depth = MaxF(0.0f, Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(*at), Vu0::Vec::Of(self->pos)), n))) + 1.0f;
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Vec::Of(self->pos), n, Vu0::Vec::Scalar(depth)).q;
    return 1;
}

// The four rows MoveEffect builds a turn in: first the spin's unit axis and its rotation matrix,
// then the three rows TurnMatrixBySpin fills to carry the velocity through a step.
struct EffectFrame {
    Vec4 r[4];
};

// Slot 3 (move) of most kinds: the spin, dragged by spinDrag, turns the placement by its angle
// over dt about its axis (when it is not negligible); then, when the effect moves or accelerates,
// the velocity is carried through a step (drag and acceleration, TurnMatrixBySpin) and the position
// moved along it. prevPos keeps last frame's point for the sweeps.
void MoveEffect(Effect* self, f32 dt)
{
    EffectFrame frame;

    if (IsSpinNegligible(&self->spin) == 0) {
        f32 rate;
        Mat3 turned;
        Vu0::Q(self->spin) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar(self->spinDrag * dt + 1.0f));
        rate = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->spin)));
        if (0.0001f < rate) {
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->spin), Vu0::Scalar(1.0f / rate));
            BuildAxisAngleMatrix(&frame.r[0], rate * dt, (Mat3*)&frame.r[1]);
            MulRotationRowsIndexed(&turned, *(Mat3*)&frame.r[1], *(Mat3*)self->rotation);
            *(Mat3*)self->rotation = turned;
        }
    }
    self->prevPos = self->pos;
    if (IsVelocityNegligible(&self->velocity) == 0 || IsAccelerationNegligible(&self->accelerationQuad) == 0) {
        TurnMatrixBySpin((EffectSpinRecord*)&self->drag, dt, (f32*)&frame);
        u128 velocity = Vu0::Transform(frame, Vu0::Q(self->velocity), 1.0f);
        Vu0::Q(self->velocity) = velocity;
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), velocity, Vu0::Scalar(dt));
    }
}

// Slot 4 (update) of most kinds, every frame: removes the effect when its life is over; otherwise,
// in a shared owner (exclusive 0; an exclusive owner's effects get contacts instead), tells its end
// slot whether it is now inside its attached target's collision tree.
void UpdateEffect(Effect* self, f32 dt)
{
    f32 age = g_gameTime - self->start;
    if (self->life < age) {
        RemoveEffect(self);
        return;
    }
    EffectOwner* owner = self->owner;
    if (owner->exclusive == 1) {
        return;
    }
    Collider* target = self->target;
    if (target == 0) {
        return;
    }
    if (target->tree.nodes == 0) {
        return;
    }
    s32 inside = 0;
    if (IsObjectAttached(target) != 0) {
        if (FindPlaneTreeNodeForPoint((Vec4*)&self->pos, self->target->tree.nodes) != 0) {
            inside = 1;
        }
    }
    self->vt->end(self, inside);
}

// What an effect hands its object's queueModelParts (slot 38): the placement, then the alpha and a
// scale.
struct EffectDraw {
    f32 m[4][4];            // 0x00
    f32 alpha;              // 0x40
    f32 scale;              // 0x44: 1.0
};

// Draws an effect as its object at pos with the rotation rot: its alpha and size are its two
// quadratics of the fraction of life gone; it is culled against the camera's side planes and faded
// by distance, then the object's model parts are queued with that transform (and its xy-scaled
// part, when it has one, at the effect's size). Gives 0 when the effect is over or too far away
// (the caller removes it), else 1.
s32 DrawEffectAt(Effect* self, Camera* cam, Vec4* pos, f32 (*rot)[4])
{
    PlacedObject* object = (PlacedObject*)self->object;
    if (object == 0) {
        return 1;
    }
    if (self->life <= 0.0f) {
        return 0;
    }
    // Alpha and size at this point of its life; skip it when outside the view or faded out.
    f32 lifeFraction = (g_gameTime - self->start) / self->life;
    f32 alpha;
    ClampedQuadratic::Get(alpha, (const QuadraticCoeffs*)&self->alphaCurve, lifeFraction);
    f32 size = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, lifeFraction);
    f32 radius = object->boundRadius * size;
    f32 fade;
    u128 fromCamera = Vu0::Sub(Vu0::Q(*pos), Vu0::Q(cam->position));
    u128 ones = Vu0::Ones();
    // 0xF0: the sphere is inside every plane.
    if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), fromCamera, ones, Vu0::Scalar(radius)) ^ 0xF0) != 0) {
        return 1;
    }
    if (ComputeCameraDistanceFade(cam, fromCamera, &fade, radius, object->fadeDistanceFar) == 0) {
        return 0;
    }
    if (alpha < 0.0001f && size < 0.0001f) {
        return 1;
    }
    // Queue the object's model parts with the scaled transform.
    EffectDraw draw;
    Vec4 scale;
    Vu0::Q(scale) = Vu0::Splat(size);
    BuildScaledTransformMatrix(&pos->x, rot, &scale.x, draw.m);
    draw.alpha = alpha * fade;
    draw.scale = 1.0f;
    object->desc02()->queueModelParts(object, cam, &draw);
    f32 xyScale = object->xyScale;
    if (0.0f < xyScale) {
        object->xyScale = xyScale * size;
        SubmitScaledPlacedObjectTransform(object, cam, (Quad16*)&draw);
        object->xyScale = xyScale;
    }
    return 1;
}

// The pose an oscillator displaces an effect to (DrawEffect).
struct OscillatedPose {
    Vec4 pos;
    Vec4 rotation[3];
};

// Slot 5 (draw) of most kinds: draws the effect at its position and rotation (or, when the object
// it hit has an oscillator, at the pose the oscillator shakes it to); removes it when the draw
// reports it is finished.
void DrawEffect(Effect* self, void* camera)
{
    OscillatedPose shaken;
    Vec4* drawPos;
    Vec4* drawRot;
    if (self->oscillator != 0) {
        ComputeOscillatorDisplacement(self->oscillator, 50.0f, (Vec4*)&self->pos, self->rotation, &shaken.pos, shaken.rotation, 0);
        drawPos = &shaken.pos;
        drawRot = shaken.rotation;
    } else {
        drawPos = (Vec4*)&self->pos;
        drawRot = self->rotation;
    }
    if (DrawEffectAt(self, (Camera*)camera, drawPos, (f32 (*)[4])drawRot) == 0) {
        RemoveEffect(self);
    }
}

// Puts an object on the effect's end hooks with its own notification method (its descriptor's
// handleNotification), so it hears the ended message.
void AddEffectListener(void* effect, void* listener)
{
    const BaseObjectDescriptor* desc = ((BaseObject*)listener)->desc;
    AddCallbackNode(g_currentWorld, (ObjectCallback**)&((Effect*)effect)->hooks, (void*)desc->handleNotification, listener);
}

// Adds fn(payload, message, effect) to the effect's end hooks (run when it ends).
void AddEffectCallback(void* effect, void* fn, void* payload)
{
    AddCallbackNode(g_currentWorld, (ObjectCallback**)&((Effect*)effect)->hooks, fn, payload);
}

// Takes fn with that payload off the effect's end hooks.
void RemoveEffectCallback(void* effect, void* fn, void* payload)
{
    RemoveCallbackNode(g_currentWorld, (ObjectCallback**)&((Effect*)effect)->hooks, fn, payload);
}

// Slot 0 (init) of the falling effect: lasts 5 s and falls with the world's gravity.
void InitFallingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 5.0f;
    World* world = g_currentWorld;
    self->objectBits = (s32)world->keyedObjects[KEYED_FALLING_EFFECT_OBJECT];
    self->accelerationQuad = *(EffectQuad*)&world->gravity;
}

// Slot 6 (end) of the falling effect: when it has gone inside its target, leaves an impact effect
// (0.75 s) where its last step crossed the target's tree (or at its point when the target has no
// tree), shaken with the target's oscillator, and removes itself.
void EndEffectWithImpact(Effect* self, s32 inside)
{
    if (inside != 0) {
        ColliderSpan crossings[16];
        *(EffectQuad*)&crossings[0].q[0] = self->pos;
        if (self->target->tree.nodes != 0) {
            CollectTreeNodeSpans(self->target->tree.nodes, (Vec4*)&self->prevPos, (Vec4*)&self->pos, 0, 0x10, crossings);
        }
        Effect* impact = CreateEffect(EFFECT_KIND_IMPACT, 0);
        if (impact != 0) {
            impact->vt->init(impact, crossings, 40.0f, 0);
            impact->life = 0.75f;
            impact->scaleCurve[1] = 30.0f;
            if (self->target->oscillatorPart != 0) {
                impact->oscillator = self->target->oscillatorPart->owner;
            }
        }
        RemoveEffect(self);
    }
}

// Slot 0 (init) of the rising effect: the falling effect's, at a third of the size, with drag -8
// and a gentle rise (-0.2 times gravity).
void InitRisingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    Vec4 riseFactor;
    InitFallingEffect(self, pos, scale, flags);
    self->scaleCurve[0] = 0.33f;
    Vu0::Q(riseFactor) = Vu0::FromFloat(-0.2f);
    Vu0::Q(self->acceleration) = Vu0::MulX(Vu0::Q(g_currentWorld->gravity), Vu0::Q(riseFactor));
    self->drag = -8.0f;
}

// Slot 3 (move) of a drifting effect: the plain MoveEffect, then, in about 3 frames of 10 while it
// moves, a sideways push across its velocity in a random direction, at a random speed from 100 up
// to a top of 100 to 400 units/s (the lower the roll that chose the frame, the higher the top).
void MoveDriftingEffect(Effect* self, f32 dt)
{
    MoveEffect(self, dt);
    f32 roll = RandomFloatInRange(0.0f, 1.0f);
    // Only a moving effect drifts, in three frames of ten. Two flags, as retail's code sets them:
    // the condition as one expression, and with the drift flag dropped, compile differently.
    s32 drift = 0;
    s32 still = 0;
    if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(self->velocity))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(self->velocity))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(self->velocity))) < 0.0001f) {
        still = 1;
    }
    if (!still && roll < 0.3f) {
        drift = 1;
    }
    if (drift) {
        Vec4 heading;
        Vec4 side[2];
        Vec4 push;
        f32 sine;
        f32 cosine;
        Vu0::Q(heading) = Vu0::Q(self->velocity);
        Vu0::Q(heading) = Vu0::DivX(Vu0::Q(heading), Vu0::Length(Vu0::Q(heading)));
        BuildPerpendicularPair(&heading, side, &g_unitXVector, &g_unitZVector);
        // roll / 0.3 runs from 0 to 1 over the frames that drift.
        f32 speed = RandomFloatInRange(100.0f, (1.0f - roll * 3.3333333f) * 300.0f + 100.0f);
        ComputeSinCos(RandomFloatInRange(0.0f, 6.2831855f), &sine, &cosine);
        Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(side[0]), Vu0::Scalar(sine * speed), Vu0::Q(side[1]), Vu0::Scalar(cosine * speed));
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(push), Vu0::Scalar(dt));
    }
}

// An end slot that ends with an impact when the effect is NOT inside its target (it has come out
// of it, or the test said 0).
void EndEffectWithImpactOnExit(Effect* self, u32 inside)
{
    EndEffectWithImpact(self, inside < 1);
}

// Slot 0 (init) of the impact effect: its size is the given one capped at 200, shrinking to 0.6 of
// it per unit of life (the size curve's second term).
void InitImpactEffect(Effect* self, void* pos, f32 size, s32 flags)
{
    InitEffect(self, pos, size, flags);
    f32 maxSize = 200.0f;
    f32 capped = maxSize <? size;
    self->objectBits = (s32)g_currentWorld->keyedObjects[KEYED_IMPACT_EFFECT_OBJECT];
    self->scaleCurve[0] = capped;
    self->scaleCurve[1] = capped * 0.6f;
}

// Slot 0 (init) of the growing effect: lasts 3 s, its size growing by 0.6 per unit of life.
void InitGrowingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 3.0f;
    World* world = g_currentWorld;
    s32 object = (s32)world->keyedObjects[KEYED_GROWING_EFFECT_OBJECT];
    self->scaleCurve[1] = 0.6f;
    self->objectBits = object;
}

// Slot 0 (init) of the shrinking fall: lasts 2 s, falls with the world's gravity and shrinks
// faster and faster (the size curve's square term -1).
void InitShrinkingFallEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 2.0f;
    World* world = g_currentWorld;
    self->accelerationQuad = *(EffectQuad*)&world->gravity;
    self->scaleCurve[2] = -1.0f;
}

// Slot 0 (init) of the dropping effect: lasts 0.5 s.
void InitDroppingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    World* world = g_currentWorld;
    s32 object = (s32)world->keyedObjects[KEYED_DROPPING_EFFECT_OBJECT];
    self->life = 0.5f;
    self->objectBits = object;
}

// Slot 4 (update) of the dropping effect: while its target is detached it follows the target's
// parent instead; 0.15 s after its start it falls gently (half the world's gravity, drag -8);
// then the common UpdateEffect.
void UpdateDroppingEffect(Effect* self, f32 dt)
{
    Vec4 half;
    while (self->target != 0 && IsObjectAttached(self->target) == 0) {
        self->target = (Collider*)self->target->parent;
    }
    if (g_gameClock.time - self->start > 0.15f) {
        Vu0::Q(half) = Vu0::FromFloat(0.5f);
        self->drag = -8.0f;
        Vu0::Q(self->acceleration) = Vu0::MulX(Vu0::Q(g_currentWorld->gravity), Vu0::Q(half));
    }
    UpdateEffect(self, dt);
}

// Slot 5 (draw) of the dropping effect: the plain DrawEffect, and when it moved more than 10 units
// since the last frame a thin beam (width 0.1) along that step, as bright as its alpha curve.
void DrawDroppingEffect(Effect* self, void* camera)
{
    DrawEffect(self, camera);
    u128 step = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(self->prevPos));
    if (100.0f < Vu0::ToFloat(Vu0::Dot(step, step))) {
        f32 lifeFraction = (g_gameTime - self->start) / self->life;
        f32 alpha;
        ClampedQuadratic::Get(alpha, (const QuadraticCoeffs*)&self->alphaCurve, lifeFraction);
        DrawBeamBetweenPoints((PlacedObject*)g_currentWorld->keyedObjects[KEYED_BEAM_EFFECT_OBJECT], (PlacedObject*)camera, (Vec4*)&self->prevPos, (Vec4*)&self->pos, 0.1f, alpha);
    }
}

// Slot 6 (end) of the dropping effect: removes it once it is inside its target.
void EndDroppingEffect(Effect* self, void* inside)
{
    if (inside != 0) {
        RemoveEffect(self);
    }
}

// Slot 0 (init) of the streak effect: lasts 0.25 s at full alpha, its streak at most 0.05 s long.
void InitStreakEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 0.25f;
    s32 object = (s32)g_currentWorld->keyedObjects[KEYED_STREAK_EFFECT_OBJECT];
    self->objectBits = object;
    self->alphaCurve = g_unitXQuad;
    self->tailTime = 0.05f;
}

// Slot 5 (draw) of the streak kinds: a beam from where the velocity had it a moment ago (its age or
// tailTime back, whichever is shorter) to its point, as wide as its size curve and as bright as its
// alpha curve now. The effect is removed when either reaches zero.
void DrawStreakEffect(Effect* self, void* camera)
{
    Vec4 tail;
    f32 age = g_gameTime - self->start;
    f32 tailTime = self->tailTime;
    if (age < tailTime) {
        tailTime = age;
    }
    Vu0::Q(tail) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(-tailTime));
    f32 lifeFraction = age / self->life;
    f32 alpha;
    ClampedQuadratic::Get(alpha, (const QuadraticCoeffs*)&self->alphaCurve, lifeFraction);
    f32 width = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, lifeFraction);
    if (alpha <= 0.0f || width <= 0.0f) {
        RemoveEffect(self);
    } else {
        DrawBeamBetweenPoints((PlacedObject*)self->object, (PlacedObject*)camera, &tail, (Vec4*)&self->pos, width, alpha);
    }
}

// Slot 0 (init) of the scaled effect: lasts 0.5 s, with g_scaledEffectSizeCurve times the given
// size as its size curve.
void InitScaledEffect(Effect* self, void* pos, f32 size, s32 flags)
{
    InitEffect(self, pos, size, flags);
    self->life = 0.5f;
    s32 object = (s32)g_currentWorld->keyedObjects[KEYED_SCALED_EFFECT_OBJECT];
    u8* curve = (u8*)&g_scaledEffectSizeCurve;
    self->objectBits = object;
    // The size is copied once more before the call (factor): retail moves it between registers,
    // and passing sizeQuad straight compiles differently.
    s128 sizeQuad;
    StoreFloatAsQuadword((u128*)&sizeQuad, size);
    EffectQuad* sizeCurve = &self->scaleCurveQuad;
    s128 factor = sizeQuad;
    s128 base;
    CopyQuadword((u128*)&base, curve);
    StoreQuadword((u128*)sizeCurve, ScaleQuadword(factor, base));
}

// Slot 0 (init) of a trail segment: lasts 0.35 s, drag -15, fading out (g_trailSegmentAlphaCurve)
// and narrowing to nothing (g_trailSegmentSizeCurve times the given width).
void InitTrailSegment(Effect* self, void* pos, f32 width, s32 flags)
{
    InitEffect(self, pos, width, flags);
    EffectQuad* sizeCurve = &self->scaleCurveQuad;
    u8* curve = (u8*)g_trailSegmentSizeCurve;
    s32 object = (s32)g_currentWorld->keyedObjects[KEYED_BEAM_EFFECT_OBJECT];
    self->drag = -15.0f;
    self->objectBits = object;
    self->alphaCurve = *(EffectQuad*)g_trailSegmentAlphaCurve;
    self->life = 0.35f;
    s128 widthQuad;
    StoreFloatAsQuadword((u128*)&widthQuad, width);
    s128 factor = widthQuad;
    s128 base;
    CopyQuadword((u128*)&base, curve);
    StoreQuadword((u128*)sizeCurve, ScaleQuadword(factor, base));
}

// Slot 2 (release) of the trail segments: lets go of the anchor, so its end callback goes too.
void DetachTrailSegment(Effect* self)
{
    SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, 0);
}

// Sets what a trail segment's far end follows (TrailAnchor). It takes its end callback off the old
// anchor (a segment left fixed keeps its far end where that anchor was, or at the point given for
// an object anchor), then starts at the new anchor's position and velocity and puts
// OnTrailAnchorEnded on its end hooks. A fixed segment stops.
void SetTrailSegmentAnchor(void* segment, s32 anchor, void* target)
{
    Effect* self = (Effect*)segment;
    if (self->mode == anchor) {
        return;
    }
    // Let go of the old anchor.
    switch (self->mode) {
    case TRAIL_ANCHOR_EFFECT:
        RemoveEffectCallback(self->anchorEffect, (void*)OnTrailAnchorEnded, self);
        if (anchor == TRAIL_ANCHOR_FIXED) {
            Vu0::Q(self->prevPos) = Vu0::Q(self->anchorEffect->pos);
        }
        self->mode = anchor;
        break;
    case TRAIL_ANCHOR_OBJECT: {
        BaseObject* object = (BaseObject*)self->anchorObject;
        object->desc->removeCallback(object, (void*)OnTrailAnchorEnded, self);
        if (anchor == TRAIL_ANCHOR_FIXED) {
            if (target != 0) {
                Vu0::Q(self->prevPos) = Vu0::Q(*(EffectQuad*)target);
            } else {
                Vu0::Q(self->prevPos) = Vu0::Q(((PlacedObject*)self->anchorObject)->worldPos);
            }
        }
        self->mode = anchor;
        break;
    }
    default:
        self->mode = anchor;
        break;
    }
    // Take the new anchor: start at its position and velocity, and hear when it ends.
    switch (anchor) {
    case TRAIL_ANCHOR_EFFECT: {
        Effect* effect = (Effect*)target;
        Vu0::Q(self->pos) = Vu0::Q(effect->pos);
        Vu0::Q(self->velocity) = Vu0::Q(effect->velocity);
        self->anchorEffect = effect;
        AddEffectCallback(effect, (void*)OnTrailAnchorEnded, self);
        break;
    }
    case TRAIL_ANCHOR_OBJECT: {
        PlacedObject* object = (PlacedObject*)target;
        Vu0::Q(self->pos) = Vu0::Q(object->worldPos);
        Vu0::Q(self->velocity) = Vu0::Q(object->velocity);
        self->anchorObject = (Effect*)object;
        object->desc->addCallback(object, (void*)OnTrailAnchorEnded, self);
        break;
    }
    case TRAIL_ANCHOR_FIXED:
        Vu0::Q(self->velocity) = Vu0::Zero();
        break;
    }
}

// Lays down the next piece of a trail when the anchor has moved far enough (MoveTrailSegment): a
// new trail segment at this one's point, like it, takes over its anchor, and this segment's far
// end follows the new one. When no effect can be made the segment is left fixed instead.
void SplitTrailSegment(Effect* self)
{
    Effect* next = CreateEffect(EFFECT_KIND_TRAIL_SEGMENT, 0);
    if (next != 0) {
        next->vt->init(next, &self->pos, 0.0f, 0);
        next->objectBits = self->objectBits;
        next->drag = self->drag;
        next->alphaCurve = self->alphaCurve;
        next->life = self->life;
        Effect* anchor;
        // The new segment's width: this one's, in proportion to the anchor effect's size then and
        // now (its size curve at this segment's start and at the present), tapering to nothing;
        // behind an object the size curve passes on unchanged.
        if (self->mode == TRAIL_ANCHOR_EFFECT) {
            anchor = self->anchorEffect;
            // Written out twice: an inline SizeCurveAt(curve, fraction) helper, called in one
            // expression or two, schedules the loads differently.
            f32* curve = anchor->scaleCurve;
            f32 fraction = (self->start - anchor->start) / anchor->life;
            f32 sizeThen = anchor->scaleCurve[0] + fraction * (curve[1] + fraction * curve[2]);
            f32 width = self->scaleCurve[0] / sizeThen;
            fraction = (g_gameTime - anchor->start) / anchor->life;
            width = width * (anchor->scaleCurve[0] + fraction * (curve[1] + fraction * curve[2]));
            next->scaleCurve[0] = width;
            next->scaleCurve[1] = -width;
        } else {
            next->scaleCurveQuad = self->scaleCurveQuad;
            anchor = self->anchorObject;
        }
        SetTrailSegmentAnchor(next, self->mode, anchor);
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_NEXT_SEGMENT, next);
    } else {
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, 0);
    }
}

// Slot 3 (move) of the trail segments: the velocity dragged and accelerated over dt and the near
// end moved by it (a fixed segment's far end too). An effect or object anchor then decides: one
// slower than 200 units/s, or an object with onSet, is let go; one more than 25 units from the
// segment's point lays down the next piece (SplitTrailSegment).
void MoveTrailSegment(Effect* self, f32 dt)
{
    Vu0::Q(self->velocity) = Vu0::MulXSum(Vu0::Q(self->velocity), Vu0::Scalar(self->drag * dt + 1.0f), Vu0::Q(self->accelerationQuad), Vu0::Scalar(dt));
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
    Vec4* anchorVel;
    Vec4* anchorPos;
    switch (self->mode) {
    case TRAIL_ANCHOR_FIXED:
        Vu0::Q(self->prevPos) = Vu0::MulAddX(Vu0::Q(self->prevPos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
        return;
    case TRAIL_ANCHOR_EFFECT:
        anchorPos = (Vec4*)&self->anchorEffect->pos;
        anchorVel = (Vec4*)&self->anchorEffect->velocity;
        break;
    case TRAIL_ANCHOR_OBJECT: {
        PlacedObject* object = (PlacedObject*)self->anchorObject;
        if (object->flags & OBJECT_ON_SET) {
            SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, 0);
            return;
        }
        anchorPos = &object->worldPos;
        anchorVel = &object->velocity;
        break;
    }
    default:
        return;
    }
    // 40000 and 625: 200 and 25 squared.
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(*anchorVel), Vu0::Q(*anchorVel))) < 40000.0f) {
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, 0);
        return;
    }
    u128 gap = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(*anchorPos));
    if (625.0f < Vu0::ToFloat(Vu0::Dot(gap, gap))) {
        SplitTrailSegment(self);
    }
}

// Slot 5 (draw) of the trail segments: a beam from the segment's point to its far end (the
// anchor effect's or object's point, or its own fixed point), 100 times its size curve wide and as
// bright as its alpha curve times the distance fade; nothing when its sphere is out of view or
// too far. It is removed when either curve has faded, or when it has no object.
void DrawTrailSegment(Effect* self, Camera* cam)
{
    Vec4 radiusQuad;
    f32 fade;
    PlacedObject* object = (PlacedObject*)self->object;
    if (object == 0) {
        RemoveEffect(self);
        return;
    }
    f32 radius = object->boundRadius;
    s32 visible = 0;
    u128 fromCamera = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(cam->position));
    u128 ones = Vu0::Ones();
    Vu0::Q(radiusQuad) = Vu0::FromFloat(radius);
    // 0xF0: the sphere is inside every plane.
    if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), fromCamera, ones, Vu0::Q(radiusQuad)) ^ 0xF0) == 0) {
        visible = ComputeCameraDistanceFade(cam, fromCamera, &fade, radius, object->fadeDistanceFar) != 0;
    }
    if (visible == 0) {
        return;
    }
    f32 lifeFraction = (g_gameTime - self->start) / self->life;
    f32 alpha;
    ClampedQuadratic::Get(alpha, (const QuadraticCoeffs*)&self->alphaCurve, lifeFraction);
    f32 size = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, lifeFraction);
    if (0.0001f < alpha && 0.0001f < size) {
        void* farEnd;
        switch (self->mode) {
        case TRAIL_ANCHOR_EFFECT:
        case TRAIL_ANCHOR_NEXT_SEGMENT:
            farEnd = &self->anchorEffect->pos;
            break;
        case TRAIL_ANCHOR_OBJECT:
            farEnd = &((PlacedObject*)self->anchorObject)->worldPos;
            break;
        case TRAIL_ANCHOR_FIXED:
            farEnd = &self->prevPos;
            break;
        }
        DrawBeamBetweenPoints((PlacedObject*)self->object, (PlacedObject*)cam, (Vec4*)&self->pos, (Vec4*)farEnd, size * 100.0f, alpha * fade);
        return;
    }
    RemoveEffect(self);
}

// Callback a trail segment registers on its anchor (SetTrailSegmentAnchor): when the anchor
// reports it is gone (notice 2, 10 or EFFECT_ENDED_MESSAGE) the segment's far end stays fixed
// where it was, and on notice 3 it is fixed at the position the notice carries.
void OnTrailAnchorEnded(void* self, s32 notice, void* record)
{
    switch (notice) {
    case 2:
    case 10:
    case EFFECT_ENDED_MESSAGE:
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, 0);
        break;
    case 3:
        // the position at +0x10 of the notice's record, not an object
        SetTrailSegmentAnchor(self, TRAIL_ANCHOR_FIXED, (u8*)record + 16);
        break;
    }
}

// pi and 2 pi as the effects use them (single precision).
#define EFFECT_PI 3.14159274f
#define EFFECT_TWO_PI 6.28318548f

// curve scaled by scale, into dst: the four coefficients multiplied in one quadword (the
// shared helpers of asm_functions.h, as retail calls them).
static inline void ScaleCurveInto(EffectQuad* dst, f32 scale, void* curve)
{
    s128 scaleQuad;
    StoreFloatAsQuadword((u128*)&scaleQuad, scale);
    s128 scaleValue = scaleQuad;
    s128 curveQuad;
    CopyQuadword((u128*)&curveQuad, curve);
    StoreQuadword((u128*)dst, ScaleQuadword(scaleValue, curveQuad));
}

// Init method of the spawning effect (kind 11): lives 0.25 s, with its own size curve scaled
// by the spawn size and its own alpha curve.
void InitSpawningEffect(Effect* self, void* pos, f32 size, s32 flags)
{
    InitEffect(self, pos, size, flags);
    EffectQuad* sizeCurve = &self->scaleCurveQuad;
    void* curve = g_spawningEffectSizeCurve;
    s32 object = (s32)g_currentWorld->keyedObjects[KEYED_SPAWNING_EFFECT_OBJECT];
    self->life = 0.25f;
    self->objectBits = object;
    ScaleCurveInto(sizeCurve, size, curve);
    self->alphaCurve = *(const EffectQuad*)g_spawningEffectAlphaCurve;
}

// Update of the spawning effect: in the frame 0.15 s after its start it spawns a follow-up
// effect at its position, sized by its own size curve's last coefficient (negated).
void SpawnFollowUpEffect(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    f32 sinceSpawn = g_gameTime - self->start - 0.15f;
    if (0.0f <= sinceSpawn && sinceSpawn < dt) {
        f32 size = -self->scaleCurve[2];
        Effect* followUp = CreateEffect(EFFECT_KIND_FOLLOW_UP, 0);
        if (followUp != 0) {
            followUp->vt->init(followUp, &self->pos, size, 0);
        }
    }
}

// Init method of the follow-up effect (kind 12): lives 3 s, drifts with its own acceleration
// against a drag, and grows at a quarter of its size per second.
void InitFollowUpEffect(Effect* self, void* pos, f32 size, s32 flags)
{
    InitEffect(self, pos, size, flags);
    World* world = g_currentWorld;
    self->objectBits = (s32)world->keyedObjects[KEYED_FOLLOW_UP_EFFECT_OBJECT];
    self->life = 3.0f;
    self->alphaCurve = *(EffectQuad*)g_followUpEffectAlphaCurve;
    self->scaleCurve[1] = self->scaleCurve[0] * 0.25f;
    self->accelerationQuad = *(EffectQuad*)g_followUpEffectAcceleration;
    self->drag = -1.0f;
}

// Init method of the wide trail segment (kind 13): a trail segment's, then a stronger drag and
// the wide size curve (scaled by the spawn size) and alpha curve.
void InitWideTrailSegment(Effect* self, void* pos, f32 size, s32 flags)
{
    InitTrailSegment(self, pos, size, flags);
    EffectQuad* sizeCurve = &self->scaleCurveQuad;
    void* curve = g_wideTrailSizeCurve;
    s32 object = (s32)g_currentWorld->keyedObjects[KEYED_WIDE_TRAIL_EFFECT_OBJECT];
    self->drag = -15.0f;
    self->objectBits = object;
    self->alphaCurve = *(EffectQuad*)g_wideTrailAlphaCurve;
    ScaleCurveInto(sizeCurve, size, curve);
}

// Init method of the short falling effect (kind 14): like InitFallingEffect but lives 0.5 s.
void InitShortFallingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    World* world = g_currentWorld;
    s32 object = (s32)world->keyedObjects[KEYED_FALLING_EFFECT_OBJECT];
    self->life = 0.5f;
    self->objectBits = object;
    self->accelerationQuad = *(EffectQuad*)&world->gravity;
}

// Init method of the camera-space effect (kind 16, the flash of a collected coin, extra life
// or clue bottle): projects its position into the camera's frame, starts it off at a random
// velocity between the parameter block's rows 2 and 3 (its rows are quadwords: +0x20 the least,
// +0x30 the most), with the shared camera-space life and the block's size curve (row 5).
void InitCameraSpaceEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    const T219C_Params* params = self->params;
    ProjectPointToCamera(g_camera, (Vec4*)pos, &self->cameraPoint);
    f32 x = RandomFloatInRange(params->rows[8], params->rows[12]);
    f32 y = RandomFloatInRange(params->rows[9], params->rows[13]);
    f32 z = RandomFloatInRange(params->rows[10], params->rows[14]);
    self->life = g_cameraSpaceEffectLife[0];
    Vu0::Q(self->velocity) = Vu0::FromFloats(x, y, z);
    self->alphaCurve = g_unitXQuad;
    self->scaleCurveQuad = *(const EffectQuad*)&params->rows[20];
}

// Move method of the camera-space effect: steers its camera-frame point along a Hermite segment
// that ends, when its life runs out, at the parameter block's point (row 0) with its velocity
// (row 1), then converts the point back to a world position.
void MoveCameraSpaceEffect(Effect* self, f32 dt)
{
    EffectQuad newPoint;
    EffectQuad newVelocity;
    f32 timeLeft = self->start + self->life - g_gameTime;
    timeLeft = timeLeft >? dt;
    EvaluateHermiteVectorSegment(timeLeft, dt, 1.0f, (const Vec4*)&self->cameraPoint, (const Vec4*)&self->velocity, (const Vec4*)self->params, (const Vec4*)(self->params->rows + 4), (Vec4*)&newPoint, (Vec4*)&newVelocity, 0);
    *(EffectQuad*)&self->cameraPoint = newPoint;
    self->velocity = newVelocity;
    UnprojectCameraPoint(g_camera, (f32*)&newPoint, (Vec4*)&self->pos);
}

// Draw method of the camera-space effect: draws it at its point seen from the camera. Its
// placement follows the camera's turn more as it ages (the share of the turn from its rotation
// to the camera's that its age gives), and spins a full turn about the parameter block's axis
// (row 4) every half of its life.
void DrawCameraSpaceEffect(Effect* self, Camera* cam)
{
    Vec4 point;
    Mat3 toCamera;
    Mat3 follow;
    Mat3 spin;
    Mat3 out;
    Vec4 axis;
    f32 angle;
    f32 age;
    Mat3 rotated;
    Mat3 turnAndSpin;
    Mat3* rotation = (Mat3*)self->rotation;

    UnprojectCameraPoint(cam, &self->cameraPoint, &point);
    MultiplyMatrices3x3(rotation, (Mat3*)&cam->forward, &toCamera);
    MatrixToAxisAngle(&toCamera, &angle, &axis);
    age = (g_gameTime - self->start) / self->life;
    BuildAxisAngleMatrix(&axis, angle * age, &follow);
    BuildAxisAngleMatrix((Vec4*)&self->params->rows[16], (age + age) * EFFECT_PI, &spin);
    MulRotationRowsInto(&turnAndSpin, follow, spin);
    MulRotationRowsIntoIndexed(&rotated, turnAndSpin, *rotation);
    out = rotated;
    DrawEffectAt(self, cam, &point, (f32 (*)[4])&out);
}

// Update method of the camera-space effect: at the end of its life removes it and runs the
// parameter block's end function with the effect's owner object (source), which hands the
// player what was collected.
void RunEffectEndCallback(Effect* self)
{
    if (self->life < g_gameTime - self->start) {
        RemoveEffect(self);
        self->params->fn60(self->source);
    }
}

// Init method of the emitter effect (kind 15): lives 2 s, fully opaque.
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

// Move method of the emitter effect (kind 15): springs it toward a point on X and a turn rate
// that both follow quadratics of its age (the y of its velocity is its turn rate about the
// vertical, not a motion). Each Quadratic16 (include/shapes.h) is a brace initialiser: the
// compiler clears the local and stores the non-zero coefficients, and the CLOBBER of the first
// one's union orders the frame stores as retail has them.
void MoveEmitterEffect(Effect* self, f32 dt)
{
    Vec4 toPoint, toRate, motion, targetPoint, targetRate;
    Quadratic16 pointCurve = { 125.0f, -25.0f, 0.0f };
    Quadratic16 rateCurve = { 20.0f, 20.0f, 0.0f };
    f32 age = (g_gameTime - self->start) / self->life;
    f32 u = ClampRange(age, 0.0f, 1.0f);
    Vu0::Q(targetPoint) = Vu0::FromFloats(pointCurve.x + u * (pointCurve.y + u * pointCurve.z), 0.0f, 0.0f);
    Vu0::Q(targetRate) = Vu0::FromFloats(0.0f, rateCurve.x + u * (rateCurve.y + u * rateCurve.z), 0.0f);
    // A spring toward the point (stiffness 25) damped toward the rate (10).
    Vu0::Q(toPoint) = Vu0::Sub(Vu0::Q(targetPoint), Vu0::Q(self->pos));
    Vu0::Q(toRate) = Vu0::Sub(Vu0::Q(targetRate), Vu0::Q(self->velocity));
    Vu0::Q(toRate) = Vu0::MulXSum(Vu0::Q(toPoint), Vu0::Scalar(25.0f), Vu0::Q(toRate), Vu0::Scalar(10.0f));
    Vu0::Q(self->velocity) = Vu0::MulAddX(Vu0::Q(self->velocity), Vu0::Q(toRate), Vu0::Scalar(dt));
    // Move by the velocity without its turn rate.
    Vu0::Q(motion) = Vu0::Q(self->velocity);
    motion.y = 0.0f;
    Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(motion), Vu0::Scalar(dt));
}

// Update method of the emitter effect: turns its orientation about the vertical at its turn
// rate and, each time its first axis turns away from the camera's view direction (once it is
// over half a second old), makes a camera-space flash (0.25 s) at its turned position in its
// host's frame and counts one down (i124); the last flash removes it.
void UpdateEmitterEffect(Effect* self, f32 dt)
{
    Mat3 turn;
    Mat3 turned;
    BuildAxisAngleMatrix(&g_unitZVector, *(f32*)&self->velocity.b * dt, &turn);
    MulRotationRowsIndexed(&turned, turn, *(Mat3*)self->rotation);
    Vec4* view = (Vec4*)&g_camera->forward;
    s32 flash = 0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->rotation[0]), Vu0::Q(*view))) &&
        Vu0::ToFloat(Vu0::Dot(Vu0::Q(turned.r[0]), Vu0::Q(*view))) <= 0.0f && 0.5f < g_gameTime - self->start;
    if (flash) {
        Vec4 pos;
        u128 offset = Vu0::Rotate(turned, Vu0::Q(self->pos));
        Vu0::Set(pos, offset);
        Vu0::Set(pos, Vu0::Add(offset, Vu0::Q(((PlacedObject*)self->host)->worldPos)));
        Effect* flashEffect = CreateEffect(EFFECT_KIND_CAMERA_SPACE, 0);
        if (flashEffect != 0) {
            flashEffect->vt->init(flashEffect, &pos, 1.0f, 0);
            flashEffect->life = 0.25f;
        }
        if (--self->i124 <= 0) {
            RemoveEffect(self);
            return;
        }
    }
    self->rotation[0] = turned.r[0];
    self->rotation[1] = turned.r[1];
    self->rotation[2] = turned.r[2];
}

// Draw method of the emitter effect: its position turned by its orientation, in the frame of
// the object it is tied to (host), drawn unrotated.
void DrawEmitterEffect(Effect* self, void* camera)
{
    Vec4 pos;
    Mat3 rot;
    Vu0::Q(pos) = Vu0::Rotate(self->rotation, Vu0::Q(self->pos));
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(((PlacedObject*)self->host)->worldPos));
    rot = g_identityMatrix;
    DrawEffectAt(self, (Camera*)camera, &pos, (f32 (*)[4])&rot);
}

// Init method of the long streak effect (kind 17): a streak effect's whose streak reaches
// further back along its velocity (0.15 s).
void InitLongStreakEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitStreakEffect(self, pos, scale, flags);
    World* world = g_currentWorld;
    s32 object = (s32)world->keyedObjects[KEYED_STRIP_EFFECT_OBJECT];
    self->tailTime = 0.15f;
    self->objectBits = object;
}

// The phases of a phased effect (kind 18; mode, SetEffectPhase).
enum EffectPhase {
    EFFECT_PHASE_NONE = -1,         // not started yet (InitPhasedEffect)
    EFFECT_PHASE_FADE_IN = 0,       // 0.25 s
    EFFECT_PHASE_STEADY = 1,        // for as long as its source keeps it
    EFFECT_PHASE_FADE_OUT = 2,      // 0.5 s, then it is removed
};

// Init method of the phased effect (kind 18, a strip of pieces running around a loop of points):
// starts with no phase and its piece count not yet chosen (-1).
void InitPhasedEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    s32 object = (s32)g_currentWorld->keyedObjects[KEYED_STRIP_EFFECT_OBJECT];
    self->mode = EFFECT_PHASE_NONE;
    self->objectBits = object;
    self->pieceCount = -1;
}

// Move method of the phased effect: does nothing; it stays where its source puts it.
void KeepPhasedEffectStill(Effect* self)
{
}

// Update method of the phased effect: advances its cycling phase (wrapping at 1) at the speed
// its phase's speed curve gives for its age, and when the phase's time is up goes on to the
// next phase (SetEffectPhase); the end of the fade out removes it.
void AdvanceEffectPhases(Effect* self, f32 dt)
{
    f32 age = (g_gameTime - self->start) / self->life;
    f32 speed;
    switch (self->mode) {
    case EFFECT_PHASE_FADE_IN: speed = g_phaseFadeInSpeedCurve[0] + age * (g_phaseFadeInSpeedCurve[1] + age * g_phaseFadeInSpeedCurve[2]); break;
    case EFFECT_PHASE_STEADY: speed = g_phaseSpeedCurve[0]; break;
    case EFFECT_PHASE_FADE_OUT: speed = g_phaseSpeedCurve[0] + age * (g_phaseSpeedCurve[1] + age * g_phaseSpeedCurve[2]); break;
    }
    f32 phase = self->phase + speed * dt;
    self->phase = phase;
    if (1.0f <= phase) self->phase = phase - 1.0f;
    if (1.0f < age) {
        switch (self->mode) {
        case EFFECT_PHASE_FADE_IN: SetEffectPhase(self, EFFECT_PHASE_STEADY); break;
        case EFFECT_PHASE_STEADY: SetEffectPhase(self, EFFECT_PHASE_FADE_OUT); break;
        case EFFECT_PHASE_FADE_OUT: RemoveEffect(self); break;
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

// Draw method of the phased effect (kind 18): asks its source for the loop of points, works out
// each point's heading, length and turn, then draws the strip piece by piece along the loop,
// from the point it started at (startPointId), shifted along by its cycling phase. Each piece's
// operands are formed in the order retail loads and stores them: the first loop's weights and
// ends as locals, each weight before its end, and both loops' scale after the position
// (docs/TOOLCHAIN.md, "A weighted sum's operands in insn order").
void DrawPhasedEffect(Effect* self, Camera* cam)
{
    PhasedEffectPoint pts[64];
    EffectDraw draw;
    Vec4 v;
    Mat3 headingTurn;
    Mat3 rot;
    Vec4 scale;
    f32 one = 1.0f;
    // The piece size for the phase and the time into it.
    f32 rawAge = (g_gameTime - self->start) / self->life;
    f32 t;
    if (rawAge < 0.0f) {
        t = 0.0f;
    } else if (one < rawAge) {
        t = one;
    } else {
        t = rawAge;
    }
    f32 size;
    switch (self->mode) {
    case EFFECT_PHASE_FADE_IN:
        size = g_phaseFadeInSizeCurve[0] + t * (g_phaseFadeInSizeCurve[1] + t * g_phaseFadeInSizeCurve[2]);
        break;
    case EFFECT_PHASE_STEADY:
        size = g_phaseSizeCurve[0];
        break;
    case EFFECT_PHASE_FADE_OUT:
        size = g_phaseSizeCurve[0] + t * (g_phaseSizeCurve[1] + t * g_phaseSizeCurve[2]);
        break;
    }
    // Measure the strip: each point's heading and length to the next, and the strongest alpha and
    // smallest scale its distance from the camera allows.
    f32 total = 0.0f;
    s32 i;
    s32 cur;
    PhasedEffectPoint* p;
    // up to 63 points; the entry after the last repeats the first, closing the loop
    s32 count = self->points(self->source, 0x3F, pts);
    pts[count] = pts[0];
    f32 scaleMin = EFFECT_FLT_MAX;
    draw.scale = 1.0f;
    draw.alpha = 0.0f;
    for (i = 0; i < count; i++) {
        p = &pts[i];
        Vu0::Q(v) = Vu0::Sub(Vu0::Q(pts[i + 1].at), Vu0::Q(p->at));
        f32 heading = ArctangentOfRatio(v.y, v.x) + EFFECT_PI;
        p->heading = heading;
        f32 depth = cam->nearDistance >? p->at.z;
        f32 alpha;
        f32 alphaByDepth;
        f32 scaleByDepth;
        ClampedQuadratic::Get(alpha, (const QuadraticCoeffs*)&self->alphaCurve, t);
        ClampedQuadratic::Clamp(alphaByDepth, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_phaseAlphaDistanceCurve, depth), (const ValueRange*)g_phaseAlphaDistanceRange);
        draw.alpha = alpha * alphaByDepth >? draw.alpha;
        f32 pieceScale = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, t);
        ClampedQuadratic::Clamp(scaleByDepth, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_phaseScaleDistanceCurve, depth), (const ValueRange*)g_phaseScaleDistanceRange);
        f32 length = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(v), Vu0::Q(v))));
        scaleMin = pieceScale * scaleByDepth <? scaleMin;
        p->length = length;
        total += length;
    }
    pts[count] = pts[0];
    // The turns at the corners count toward the strip's length too, as arcs.
    for (i = 0; i < count; i++) {
        p = &pts[i];
        f32 headingChange = p[1].heading - p->heading;
        if (headingChange <= 0.0f) {
            headingChange += EFFECT_TWO_PI;
        }
        f32 turn = headingChange * g_phaseSizeCurve[0] / p[1].at.z;
        p->turn = turn;
        total += turn;
    }
    pts[count] = pts[0];
    // How many pieces the strip holds (fixed the first time); start from the point reached.
    if (self->pieceCount < 0) {
        f32 pieces;
        ClampedQuadratic::Clamp(pieces, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_phaseDashCountCurve, total), (const ValueRange*)g_phaseDashCountRange);
        self->pieceCount = (s32)pieces;
        cur = count;
    } else {
        for (cur = 0; cur < count; cur++) {
            if (pts[cur].id == self->startPointId) {
                break;
            }
        }
    }
    if (!(cur < count)) {
        self->startPointId = pts[0].id;
        cur = 0;
    }
    // Lay the pieces along the strip at even spacing, shifted by the cycling phase: along each
    // straight, then around each corner.
    f32 pos = self->phase * total / (f32)self->pieceCount;
    i = 0;
    while (i < count) {
        s32 nextDone = i + 1;
        s32 next = cur + 1;
        p = &pts[cur];
        f32 step = 0.0f;
        f32 rest = pos - p->length;
        if (rest < step) {
            do {
                t = (pos + step) / (pos - rest);
                BuildAxisAngleMatrix(&g_unitXVector, p->heading, &headingTurn);
                f32 lift = size * scaleMin;
                MulRotationRowsX(&rot, cam->negatedGroundFrame, headingTurn);
                Vu0::Vec w0 = Vu0::Vec::Scalar(1.0f - t);
                u128 from = Vu0::Q(p->base);
                Vu0::Vec w1 = Vu0::Vec::Scalar(t);
                u128 to = Vu0::Q(p[1].base);
                Vu0::Q(v) = Vu0::MulXSum3(from, w0.q, to, w1.q, Vu0::Q(rot.r[2]), Vu0::Scalar(lift));
                Vu0::Q(scale) = Vu0::Splat(scaleMin);
                BuildScaledTransformMatrix(&v.x, (f32 (*)[4])&rot, &scale.x, draw.m);
                PlacedObject* model = (PlacedObject*)self->object;
                model->desc02()->queueModelParts(model, cam, &draw);
                step += total / (f32)self->pieceCount;
            } while (rest + step < 0.0f);
        }
        pos = rest + step;
        step = 0.0f;
        rest = pos - p->turn;
        if (rest < step) {
            do {
                t = (pos + step) / (pos - rest);
                f32 headingChange = p[1].heading - p->heading;
                if (headingChange <= 0.0f) {
                    headingChange += EFFECT_TWO_PI;
                }
                BuildAxisAngleMatrix(&g_unitXVector, p->heading + t * headingChange, &headingTurn);
                f32 lift = size * scaleMin;
                MulRotationRowsX(&rot, cam->negatedGroundFrame, headingTurn);
                Vu0::Q(v) = Vu0::MulAddX(Vu0::Vec::Of(p[1].base), Vu0::Vec::Of(rot.r[2]), Vu0::Vec::Scalar(lift)).q;
                Vu0::Q(scale) = Vu0::Splat(scaleMin);
                BuildScaledTransformMatrix(&v.x, (f32 (*)[4])&rot, &scale.x, draw.m);
                PlacedObject* model = (PlacedObject*)self->object;
                model->desc02()->queueModelParts(model, cam, &draw);
                step += total / (f32)self->pieceCount;
            } while (rest + step < 0.0f);
        }
        cur = next % count;
        i = nextDone;
        pos = rest + step;
    }
}

// Switches a phased effect to another phase, with that phase's alpha curve and life (fade in
// 0.25 s, steady with no end, fade out 0.5 s; DrawPhasedEffect's source calls it), and moves its
// start time back so that a fade replacing the other fade continues from the alpha that one had
// reached.
void SetEffectPhase(Effect* self, s32 phase)
{
    f32 t;
    f32 rawAge;

    if (phase == self->mode) {
        return;
    }
    f32 one = 1.0f;
    rawAge = (g_gameClock.time - self->start) / self->life;
    if (rawAge < 0.0f) {
        t = 0.0f;
    } else if (one < rawAge) {
        t = one;
    } else {
        t = rawAge;
    }
    switch (phase) {
    case EFFECT_PHASE_FADE_IN:
        self->alphaCurve = *(EffectQuad*)g_phaseFadeInAlphaCurve;
        self->life = 0.25f;
        break;
    case EFFECT_PHASE_STEADY:
        self->alphaCurve = g_unitXQuad;
        self->life = EFFECT_FLT_MAX;
        break;
    case EFFECT_PHASE_FADE_OUT:
        self->alphaCurve = *(EffectQuad*)g_phaseFadeOutAlphaCurve;
        self->life = 0.5f;
        break;
    }
    // A fade that replaces the other fade starts at the alpha that one had reached.
    if ((phase == EFFECT_PHASE_FADE_IN || phase == EFFECT_PHASE_FADE_OUT) &&
        (self->mode == EFFECT_PHASE_FADE_IN || self->mode == EFFECT_PHASE_FADE_OUT)) {
        t = 1.0f - t;
    } else {
        t = 0.0f;
    }
    self->start = g_gameClock.time - t * self->life;
    self->mode = phase;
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

// Gives the convex hull, as seen from the camera, of the count points of pts around the point
// target (binocucom.cpp's caller): builds the view frame looking from the camera toward target
// (the camera's position moved to the origin, then the basis built from the direction, its rows
// as the columns) and hands the product to ComputeProjectedHull, as a temporary returned by value.
s32 ComputeHullSeenFromCamera(Vec4* target, s32 count, HullPoint* pts)
{
    Mat4 toEye;
    Mat4 lookAt;
    Vec4 toTarget;
    Mat3 basis;
    Mat4A view;
    InitIdentityMatrix(&toEye);
    InitIdentityMatrix(&lookAt);
    // position is declared as s32[4] (camera.h); read as floats here
    toEye.m[3][0] = -((f32*)g_camera->position)[0];
    toEye.m[3][1] = -((f32*)g_camera->position)[1];
    toEye.m[3][2] = -((f32*)g_camera->position)[2];
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(*target), Vu0::Q(g_camera->position));
    BuildBasisFromX(&toTarget, &basis);
    // Screen x is the basis's -y, screen y its z, and depth its x (the view direction).
    lookAt.m[0][0] = -basis.r[1].x;
    lookAt.m[1][0] = -basis.r[1].y;
    lookAt.m[2][0] = -basis.r[1].z;
    lookAt.m[0][1] = basis.r[2].x;
    lookAt.m[1][1] = basis.r[2].y;
    lookAt.m[2][1] = basis.r[2].z;
    lookAt.m[0][2] = basis.r[0].x;
    lookAt.m[1][2] = basis.r[0].y;
    lookAt.m[2][2] = basis.r[0].z;
    view = MultiplyMatrices(*(Mat4A*)&lookAt, *(Mat4A*)&toEye);
    return ComputeProjectedHull(&view, count, pts);
}

// Gives the convex hull of count points projected by the matrix projection (perspective divide
// by z): finds the lowest point of the projection and puts it first, sorts the others by the
// angle around it and keeps the left turns (a Graham scan), in the same array. Gives the number
// of points on the hull.
s32 ComputeProjectedHull(void* projection, s32 count, HullPoint* pts)
{
    HullPoint swap;
    f32 lowest = EFFECT_FLT_MAX;
    s32 lowestIndex = -1;
    s32 i;
    HullPoint* p;
    // Project every point and find the lowest on screen.
    for (i = 0; i < count; i++) {
        p = &pts[i];
        TransformByMatrixWithW((const Quad16*)projection, &p->world, 1.0f, &p->screen);
        f32 depth = p->screen.z;
        p->screen.y /= depth;
        p->screen.x /= depth;
        if (p->screen.y < lowest) {
            lowest = p->screen.y;
            lowestIndex = i;
        }
    }
    swap = pts[0];
    pts[0] = pts[lowestIndex];
    pts[lowestIndex] = swap;
    // Order the rest by their angle around it (the swap's slot holds each offset)...
    for (i = 1; i < count; i++) {
        p = &pts[i];
        Vu0::Q(swap.world) = Vu0::Sub(Vu0::Q(p->screen), Vu0::Q(pts[0].screen));
        p->angle = ArctangentOfRatio(swap.world.y, swap.world.x);
    }
    SortElements(&pts[1], count - 1, sizeof(HullPoint), (s32 (*)(const void*, const void*))CompareByFloatKeyAscending);
    // ...then keep each point only while the hull so far turns left into it.
    HullPoint* out = pts;
    for (i = 0; i < count; i++) {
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

// Spawner-record method of the projectile effect (kind 19): takes the record's found object as
// its host and the record's kind flag (i124: face the camera when drawn).
void CopyEffectSourceIds(Effect* self, EffectSpawnerRecord* src)
{
    self->host = src->found[1];
    self->i124 = src->kindFlag;
}

// Draw method of the projectile effect: drawn along its direction of travel (velocity), its up
// facing back toward the camera when i124 is set, along Z otherwise.
void DrawProjectileEffect(Effect* self, void* camera)
{
    Vec4 upHint;
    Mat3 rot;
    Vec4 minusOne;
    u128 hint;
    // stored through a pointer: a direct store to upHint schedules differently
    Vec4* upHintAt = &upHint;
    if (self->i124 != 0) {
        u128 view = Vu0::Q(g_camera->forward);
        Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
        hint = Vu0::MulX(view, Vu0::Q(minusOne));
    } else {
        hint = Vu0::Q(g_unitZVector);
    }
    Vu0::Q(*upHintAt) = hint;
    BuildBasisFromXAndZHint((const Vec4*)&self->velocity, &upHint, &rot);
    DrawEffectAt(self, (Camera*)camera, (Vec4*)&self->pos, (f32 (*)[4])&rot);
}

// Makes a hit mark (kind 20) showing markObject where the effect hit another object: a random
// size around the hitting effect's current one, fading out over 5 s, lying on the surface (its
// z along the normal) at a random roll, and held in the frame of the object hit (host) so it
// moves with it. Gives it through *out when out is set (null when markObject is 0 or no effect
// could be made). On a steep surface it also slides slowly down.
void AttachHitMarkEffect(Effect* self, s32 markObject, void* other, Vec4* point, Vec4* normal, Effect** out)
{
    Effect* mark = 0;
    if (markObject != 0) {
        mark = CreateEffect(EFFECT_KIND_HIT_MARK, 0);
        if (mark != 0) {
            Vec4 local;
            Mat3 basis;
            Vec4 angles;
            Mat3 roll;
            TransformPointBetweenFrames(0, (PlacedObject*)other, point, &local);
            // A random size around the hitting effect's current one, fading out over 5 seconds.
            f32 zero = 0.0f;
            f32 age = (g_gameTime - self->start) / self->life;
            f32* sizeCurve = self->scaleCurve;
            f32 size = self->scaleCurve[0] + age * (sizeCurve[1] + age * sizeCurve[2]);
            size *= RandomFloatInRange(0.8f, 1.4f);
            mark->vt->init(mark, &local, size, 0);
            mark->objectBits = markObject;
            mark->life = 5.0f;
            mark->scaleCurve[2] = -size;
            mark->host = other;
            // Lie flat on the surface, at a random roll.
            basis.r[2] = *normal;
            BuildPerpendicularPair(normal, basis.r, &g_unitXVector, &g_unitZVector);
            angles.y = zero;
            angles.x = zero;
            angles.z = RandomFloatInRange(zero, EFFECT_TWO_PI);
            BuildEulerRotationMatrix((f32*)&angles, (f32*)&roll);
            {
                Mat3 placed;
                Vec4 x;
                Vec4 y;
                Vec4 z;
                Vu0::Q(x) = Vu0::RotateUntied(basis, Vu0::Q(roll.r[0]));
                placed.r[0] = x;
                Vu0::Q(y) = Vu0::RotateUntied(basis, Vu0::Q(roll.r[1]));
                placed.r[1] = y;
                Vu0::Q(z) = Vu0::RotateUntied(basis, Vu0::Q(roll.r[2]));
                placed.r[2] = z;
                mark->rotation[0] = placed.r[0];
                mark->rotation[1] = placed.r[1];
                mark->rotation[2] = placed.r[2];
            }
            // On a steep surface the mark slides slowly down it.
            if (__builtin_fabsf(normal->z) < 0.7f) {
                Vec4 level = *normal;
                Mat3 tilt;
                level.z = zero;
                BuildShortestArcRotation(&level, normal, &tilt);
                Vu0::Q(mark->velocity) = Vu0::Rotate(tilt, Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-50.0f)));
            }
        }
    }
    if (out != 0) {
        *out = mark;
    }
}

// Contact method of the projectile effect: passes through objects whose root is of one of the
// four classes of g_effectImpactIgnoredKinds (gives 0); otherwise leaves a hit mark of its mark
// object (mode) on the object hit, unless that is of class 0x1F, and removes itself (gives 1).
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

// Update method of the hit mark (kind 20): removes it once the object it sits on is no longer
// attached to the world.
void UpdateEffectUntilDetached(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    BaseObject* host = (BaseObject*)self->host;
    if (host != 0) {
        if (IsObjectAttached(host) == 0) {
            RemoveEffect(self);
        }
    }
}

// Draw method of the hit mark: its position and rotation, kept in the frame of the object it
// sits on, converted to world coordinates.
void DrawHitMarkEffect(Effect* self, void* camera)
{
    struct {
        Vec4 pos;
        Mat3 rot;
    } world;

    TransformPointBetweenFrames((PlacedObject*)self->host, 0, (Vec4*)&self->pos, &world.pos);
    TransformRotationBetweenFrames((PlacedObject*)self->host, 0, (Mat3*)self->rotation, &world.rot);
    DrawEffectAt(self, (Camera*)camera, &world.pos, (f32 (*)[4])&world.rot);
}

// Spawner-record method of the tumbling effect (kind 21): a random orientation, built around a
// random axis (x and y in -1..1, z in 0.2..1.0, so it points upward).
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
static inline void TurnEffectAboutRow(Effect* effect, const Mat3& rot, Mat3* turn, f32 angle)
{
    BuildAxisAngleMatrix(&rot.r[1], angle, turn);
    const u128* turnRows = (const u128*)turn;
    u128 row0 = turnRows[0];
    u128 row1 = turnRows[1];
    u128 row2 = turnRows[2];
    Vu0::Q(effect->velocity) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(effect->velocity));
    const u128* rotRows = (const u128*)&rot;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::RotateRows(row0, row1, row2, rotRows[0]);
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(row0, row1, row2, rotRows[1]);
    r.r[1] = y;
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(row0, row1, row2, rotRows[2]);
    *(Mat3*)effect->rotation = r;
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

// Move method of the tumbling effect (kind 21), a piece that flips end over end as it flies:
// its placement turns about its own second row at a spin rate set by its speed along its first
// row (g_tumbleSpinCurve, clamped to g_tumbleSpinRange); the velocity's part along the motion
// eases toward g_tumbleTargetSpeed (g_tumbleAlongDrag) and the rest slows by the effect's drag,
// which is cleared for MoveEffect and put back after. One float holds the spin input and then
// the speed: one pseudo with two deaths, which global-alloc places above the block's locals in
// both places ($f4).
void MoveTumblingEffect(Effect* self, f32 dt)
{
    f32 value = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(self->rotation[0])));
    f32 spinRate = EvalClampedQuadratic(g_tumbleSpinCurve, g_tumbleSpinRange, value);
    Mat3 turn;
    TurnEffectAboutRow(self, *(Mat3*)self->rotation, &turn, spinRate * dt);
    f32 drag = self->drag;
    self->dragBits = 0;
    Vec4 along;
    Vec4 across;
    SplitVectorAlongAxis((Vec4*)&self->velocity, self->rotation, &along, &across);
    value = NormalizeInPlace(&along, g_unitXVector);
    Vu0::Q(self->velocity) =
        Vu0::MulXSum(Vu0::Vec::Of(along), Vu0::Vec::Scalar(g_tumbleTargetSpeed + (g_tumbleAlongDrag * dt + 1.0f) * (value - g_tumbleTargetSpeed)),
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

// Collider filter of AimEffectAtNearestObject: whether other can stop the aimed effect, that is
// it is not the spawner record's own target and is not a part left out of queries.
s32 IsEffectAimCandidate(EffectSpawnerRecord* self, Collider* other)
{
    if ((other->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0) {
        return 0;
    }
    return other != self->target;
}

// Spawner-record method of the aimed effect (kind 22), a beam shot along its velocity: its reach
// is its speed times the highest value of the record's size curve over the life, cut short at the
// first collider in the way (IsEffectAimCandidate). The record's size curve scaled by the
// shortened speed becomes the effect's own, it is turned to point along its velocity, and stops.
void AimEffectAtNearestObject(Effect* self, EffectSpawnerRecord* src)
{
    // The highest value the record's size curve a + b t + c t^2 reaches for t in 0..1: at either
    // end, or at the vertex when the curve bends.
    f32* sizeCurve = src->poly1C0;
    f32 speed = self->scaleCurve[0];
    f32 peak = sizeCurve[0];
    f32 a = peak;
    f32 b = sizeCurve[1];
    f32 c = sizeCurve[2];
    peak = (a + b + c) >? peak;
    if (0.0001f < __builtin_fabsf(c)) {
        f32 vertex = -b / (c + c);
        peak = (a + vertex * (b + vertex * c)) >? peak;
    }
    Vec4 end;
    ColliderSpan span;
    s32 count;
    Collider** list;
    // Shorten the reach to the first object in the way.
    f32 reach = speed * peak;
    Vec4* from = (Vec4*)&self->pos;
    Vu0::Q(self->velocity) = Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitZVector));
    Vu0::Q(end) = Vu0::MulAddX(Vu0::Q(*from), Vu0::Q(self->velocity), Vu0::Scalar(reach * 100.0f));
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, 0, from, &end, (s32 (*)(void*, Collider*))IsEffectAimCandidate, src, &count, &list);
    if (FindNearestSpanObject(1, from, &end, count, list, &span) != 0) {
        speed = speed * span.time[0];
    }
    PopBackMemoryMark();
    ScaleCurveInto(&self->scaleCurveQuad, speed, sizeCurve);
    BuildBasisFromX((Vec4*)&self->velocity, (Mat3*)self->rotation);
    Vu0::Q(self->velocity) = Vu0::Zero();
}

// Spawner-record method of the streaked effect (kind 23), a fast shot: starts at the record's
// point (kept in its target's frame, converted to world coordinates) with no drag, and takes
// the record's bounce flag (mode) and whether it strikes what it hits (i124).
void PlaceEffectAtSource(Effect* self, void* record)
{
    EffectSpawnerRecord* src = (EffectSpawnerRecord*)record;
    TransformPointBetweenFrames((PlacedObject*)src->target, 0, &src->sourcePoint, (Vec4*)&self->pos);
    self->dragBits = 0;
    self->spinDragBits = 0;
    self->mode = src->placedMode;
    self->i124 = src->kindFlag;
}

// Draw method of the streaked effect (kind 23): without an object of its own, a beam 100 long
// trailing behind it along its velocity (the world's KEYED_STREAKED_BEAM_OBJECT); otherwise its
// object, pointing along its velocity. The beam's object is read first, before the stores of dir
// and tail: a load through the world pointer would wait for them (docs/TOOLCHAIN.md, "A pointer
// read before the frame stores").
void DrawStreakedEffect(Effect* self, void* camera)
{
    if (self->objectBits == 0) {
        BaseObject* beam = g_currentWorld->keyedObjects[KEYED_STREAKED_BEAM_OBJECT];
        Vec4 dir;
        Vec4 tail;
        u128 velocity = Vu0::Q(self->velocity);
        Vu0::Q(dir) = velocity;
        Vu0::Q(dir) = Vu0::DivX(velocity, Vu0::Length(velocity));
        Vu0::Q(tail) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(dir), Vu0::Scalar(100.0f));
        DrawBeamBetweenPoints((PlacedObject*)beam, (PlacedObject*)camera, &tail, (Vec4*)&self->pos, 10.0f, 1.0f);
    } else {
        Mat3 rot;
        BuildBasisFromXAndYHint((Vec4*)&self->velocity, (Vec4*)((Camera*)camera)->forward, &rot);
        DrawEffectAt(self, (Camera*)camera, (Vec4*)&self->pos, (f32 (*)[4])&rot);
    }
}

// Contact method of the streaked effect: when it strikes (i124) it first sends the object hit an
// event of ATTACK_KIND_PROJECTILE and is removed if the object takes it. If it bounces (mode) it
// moves to the hit point and reflects its velocity (the part along the hit direction reversed and
// scaled by 0.85 to 0.95, the others given up to 400 of random spread); otherwise it is removed.
// Always gives 1.
s32 HandleStreakedEffectImpact(Effect* self, PlacedObject* hit, Vec4* where, Vec4* dir)
{
    // The goto shares retail's single removal block: an early return in the strike branch and a
    // "taken" flag tested with mode both compile differently.
    if (self->i124 != 0) {
        ObjectEvent ev;
        FillMemory(&ev, 0, sizeof(ev));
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

// Spawner-record method of the spinning effect (kind 24), a piece that bounces about: its life
// scaled by a random factor (g_spinLifeScaleRange), the record's radius, bounce and friction
// for its contacts, and a random spin about each axis of up to 10 times the spin-speed curve of
// its speed.
void RandomizeEffectSpin(Effect* self, EffectSpawnerRecord* src)
{
    self->life *= RandomFloatInRange(g_spinLifeScaleRange[0], g_spinLifeScaleRange[1]);
    f32 speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
    f32 spinSpeed;
    self->radius = src->radius;
    self->bounce = src->bounce;
    self->friction = src->friction;
    ClampedQuadratic::Get(spinSpeed, (const QuadraticCoeffs*)g_spinSpeedCurve, speed);
    f32 maxSpin = spinSpeed * 10.0f;
    f32* spin = (f32*)&self->spin;
    for (s32 axis = 0; axis < 3; axis++) {
        spin[axis] = RandomFloatInRange(-maxSpin, maxSpin);
    }
}

// Contact method of the spinning effect: passes through objects whose root is of class 6 (gives
// 0), otherwise bounces off like any effect (HandleEffectContact).
s32 HandleEffectContactUnlessKind6(Effect* self, PlacedObject* other, void* point, void* normal)
{
    if (IsObjectOfKind(other->root, 6) != 0) {
        return 0;
    }
    return HandleEffectContact(self, other, point, normal);
}

// Draw method of the spinning effect: drawn at its point lifted along Z by its radius, so that it
// rests on the ground it bounces on.
void DrawSpinningEffect(Effect* self, void* camera)
{
    Vec4 pos;
    Vec4 radius;
    Vu0::Q(radius) = Vu0::FromFloatAt(self->radius);
    Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(g_unitZVector), Vu0::Q(radius));
    DrawEffectAt(self, (Camera*)camera, &pos, (f32 (*)[4])self->rotation);
}

// Init method of the facing effect (kind 25), a sprite turned to the camera: lives 0.5 s, with its
// own alpha and size curves.
void InitFacingEffect(Effect* self, void* pos, f32 scale, s32 flags)
{
    InitEffect(self, pos, scale, flags);
    self->life = 0.5f;
    self->objectBits = (s32)g_currentWorld->keyedObjects[KEYED_FACING_EFFECT_OBJECT];
    self->alphaCurve = *(EffectQuad*)g_facingEffectAlphaCurve;
    self->scaleCurveQuad = *(EffectQuad*)g_facingEffectSizeCurve;
}

// Draw method of the facing effect: removes it once its object's bounding sphere is outside the
// camera's view; otherwise draws its object (in its host's frame) turned to face the camera and
// rolled by g_facingEffectRollCurve, its size from its age and its distance (smaller up close),
// its alpha from its age and faded by its distance.
void DrawFacingEffect(Effect* self, Camera* cam)
{
    Vec4 pos;
    Vec4 toCamera;
    Vec4 scale;
    Mat3 roll;
    Mat3 basis;
    Mat3 rot;
    EffectDraw draw;
    PlacedObject* model = (PlacedObject*)self->object;
    if (model != 0) {
        TransformPointBetweenFrames((PlacedObject*)self->host, 0, (Vec4*)&self->pos, &pos);
        // Gone once its bounding sphere is outside one of the view's side planes.
        u128 radius = Vu0::ScalarAt(model->boundRadius);
        u128 ones = Vu0::Ones();
        u128 fromEye = Vu0::Sub(Vu0::Q(pos), Vu0::Q(cam->position));
        if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), fromEye, ones, radius) ^ 0xF0) != 0) {
            RemoveEffect(self);
            return;
        }
        // Turn to face the camera; its size and alpha come from its age and its distance (in
        // thousands of units).
        Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(pos));
        BuildBasisFromXAndZHint(&toCamera, (const Vec4*)&g_unitZVector, &basis);
        f32 age = (g_gameTime - self->start) / self->life;
        f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toCamera))) * 0.001f;
        f32 size = ClampedQuadratic::Eval((const QuadraticCoeffs*)&self->scaleCurveQuad, age);
        f32 near;
        ClampedQuadratic::Clamp(near, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_facingEffectNearCurve, distance), (const ValueRange*)g_facingEffectNearRange);
        Vu0::Q(scale) = Vu0::Splat(size * near);
        f32 alpha;
        ClampedQuadratic::Get(alpha, (const QuadraticCoeffs*)&self->alphaCurve, age);
        f32 fade;
        ClampedQuadratic::Clamp(fade, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_facingEffectFadeCurve, distance), (const ValueRange*)g_facingEffectFadeRange);
        draw.alpha = alpha * fade;
        draw.scale = 1.0f;
        BuildAxisAngleMatrix(&g_unitXVector, ClampedQuadratic::Eval((const QuadraticCoeffs*)g_facingEffectRollCurve, age), &roll);
        MulRotationRowsX(&rot, basis, roll);
        BuildScaledTransformMatrix(&pos.x, (f32(*)[4])&rot, &scale.x, draw.m);
        // re-read from the effect: reusing model holds it across the calls and changes the code
        ((PlacedObject*)self->object)->desc02()->queueModelParts((PlacedObject*)self->object, cam, &draw);
    }
}

// Init method of the delayed effect (kind 26), which carries an object from where its source
// sits to where the object belongs: fully opaque, its size curve growing from the spawn size at
// the start to 1 at the end.
void InitDelayedEffect(Effect* self, void* pos, f32 size, s32 flags)
{
    InitEffect(self, pos, size, flags);
    self->alphaCurve = *(EffectQuad*)&g_unitXQuad;
    self->scaleCurve[0] = size;
    self->scaleCurve[1] = 1.0f - size;
    *(s32*)&self->scaleCurve[2] = 0;
}

// Called by the delayed effect's update once it starts: takes its source object's pose and then
// removes the source from its parent. From there it heads over its life to where its object will
// be at the end (a velocity that, with its acceleration, gets there in time) and turns by the
// rotation between the two frames, taken the long way round (one more full turn).
void TakeDelayedEffectSourcePose(Effect* self)
{
    Vec4 endPos;
    Mat3 endRot;
    Mat3 turn;
    PlacedObject* src = (PlacedObject*)self->source;
    *(Vec4*)&self->pos = src->worldPos;
    self->rotation[0] = src->worldRot.r[0];
    self->rotation[1] = src->worldRot.r[1];
    self->rotation[2] = src->worldRot.r[2];
    ComputeObjectFrameAtTime((PlacedObject*)self->object, 0, self->life, &endPos, &endRot, 0, 0);
    // v = (end - start) / life - acceleration * life / 2
    Vu0::Q(self->velocity) = Vu0::MulXSum(Vu0::Sub(Vu0::Q(endPos), Vu0::Q(self->pos)), Vu0::Scalar(1.0f / self->life),
                                     Vu0::Q(self->accelerationQuad), Vu0::Scalar(self->life * -0.5f));
    MultiplyMatrices3x3(&endRot, (Mat3*)self->rotation, &turn);
    MatrixToAxisAngle(&turn, &self->turnAngle, (Vec4*)&self->turnAxis);
    if (0.0f < self->turnAngle) {
        self->turnAngle = self->turnAngle + EFFECT_TWO_PI;
    } else {
        self->turnAngle = self->turnAngle - EFFECT_TWO_PI;
    }
    ((BaseObject*)self->source)->desc->removeFromParent((BaseObject*)self->source);
    self->source = 0;
}

// The product a b with MulRotationRowsX's locals, its rows stored to out as quadwords.
static inline void MulRows(Vec4* out, const Mat3& a, const Mat3& b)
{
    const u128* aRows = (const u128*)&a;
    u128 row0 = aRows[0];
    u128 row1 = aRows[1];
    u128 row2 = aRows[2];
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

// Move method of the delayed effect: once started, steers its position and velocity along a
// Hermite segment (EvaluateHermiteVectorSegment) that ends on its object's frame when its life
// runs out, and sets its placement to the object's rotation then, turned back about turnAxis by
// turnAngle times the share of its life left.
void MoveDelayedEffect(Effect* self, f32 dt)
{
    Vec4 endPos;
    Vec4 endTangent;
    Vec4 newPos;
    Vec4 newVel;
    Mat3 endRot;
    Mat3 turn;
    f32 timeLeft;

    if (!(g_gameClock.time < self->start)) {
        self->prevPos = self->pos;
        timeLeft = self->start + self->life - g_gameClock.time;
        timeLeft = dt >? timeLeft;
        ComputeObjectFrameAtTime((PlacedObject*)self->object, 0, timeLeft, &endPos, &endRot, 0, 0);
        // The velocity to arrive with: 1.5 (end - pos) / timeLeft - velocity / 2
        // + acceleration * timeLeft / 4.
        u128 toEnd = Vu0::Sub(Vu0::Q(endPos), Vu0::Q(self->pos));
        u128 w1 = Vu0::Scalar(1.5f / timeLeft);
        u128 w2 = Vu0::Scalar(-0.5f);
        u128 w3 = Vu0::Scalar(0.25f);
        u128 pull = Vu0::MulX(Vu0::Q(self->accelerationQuad), Vu0::Scalar(timeLeft));
        Vu0::Q(endTangent) = Vu0::MulXSum3(toEnd, w1, Vu0::Q(self->velocity), w2, pull, w3);
        EvaluateHermiteVectorSegment(timeLeft, dt, 1.0f, (const Vec4*)&self->pos, (const Vec4*)&self->velocity, &endPos, &endTangent, &newPos, &newVel, 0);
        BuildAxisAngleMatrix((Vec4*)&self->turnAxis, self->turnAngle * timeLeft / self->life, &turn);
        self->pos = *(EffectQuad*)&newPos;
        self->velocity = *(EffectQuad*)&newVel;
        MulRows(self->rotation, turn, endRot);
    }
}

// Update method of the delayed effect: once started, takes its source's pose while it still has
// a source; at the end of its life hands its object back to its parent and removes itself.
void UpdateDelayedEffect(Effect* self)
{
    if (self->start <= g_gameClock.time) {
        if (self->sourceBits != 0) {
            TakeDelayedEffectSourcePose(self);
        }
    }
    f32 age = g_gameClock.time - self->start;
    if (self->life < age) {
        BaseObject* object = (BaseObject*)self->object;
        object->desc->addToParent(object);
        RemoveEffect(self);
    }
}

// Draw method of the delayed effect: drawn only once its start time has come.
void DrawDelayedEffect(Effect* self, void* camera)
{
    if (g_gameTime < self->start) {
        return;
    }
    DrawEffect(self, camera);
}

// Spawner-record method of the message effect (kind 27): finds the object it sends messages to
// (host; by the record's id and target) and takes the record's message rate.
void ResolveEffectTarget(Effect* self, void* record)
{
    EffectSpawnerRecord* src = (EffectSpawnerRecord*)record;
    self->host = FindFirstObjectById(g_currentWorld, 0x104, src->targetId, src->target);
    self->messageRate = src->messageRate;
}

// Update method of the message effect: sends its host a message carrying the effect's position
// (flag 4: the qb field) messageRate times per second, keeping the fraction of a message left
// over for the next update.
void SendEffectMessagesAtRate(Effect* self, f32 dt)
{
    UpdateEffect(self, dt);
    if (self->host == 0) return;
    f32 due = self->messageCarry + dt * self->messageRate;
    self->messageCarry = due;
    if (!(1.0f <= due)) return;
    f32 left;
    do {
        SlotMessage message;
        message.kind = 4;
        message.qb = *(Quad16*)&self->pos;
        BaseObject* host = (BaseObject*)self->host;
        host->desc->receiveMessage(host, &message);
        left = self->messageCarry - 1.0f;
        self->messageCarry = left;
    } while (1.0f <= left);
}

LINKER_REMNANT(func_001A3AC8);
