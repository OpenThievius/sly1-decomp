// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "hit_kind.h"
#include "player_state.h"
#include "game_progress.h"
#include "button_code.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "attachment.h"
#include "child_group_object.h"
#include "screen_element.h"
#include "object_link.h"
#include "object_message.h"
#include "hit_request.h"
#include "output_buffer.h"
#include "shapes.h"
#include "globals.h"
#include "game_clock.h"
#include "aim_blend_grid.h"
#include "placed_object.h"
#include "listed_collision_part.h"
#include "vertex_batch.h"
#include "packet_writer.h"
#include "vu0.h"
#include "ring_params.h"
#include "deferred_request.h"
#include "object_finder.h"
#include "camera.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/path_follower.h"
#include "functions/player.h"
#include "functions/player_request.h"
#include "functions/player_target.h"
#include "functions/pooled_object.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"

typedef void (*SlotMoveFn)(PoseSource* m, void* body, f32 x, f32 y, s32 z, Vec4* out, Vec4* out2);
typedef void (*PlayerRequestFn)(void* data, Player* self);

extern "C" f32 ConvertDoubleToFloat(double x);
extern "C" double ConvertFloatToDouble(f32 x);
void InterpolateBlendEntryPosition(void* collider, void* items, f32 a, f32 b, s32 i, s32 j, void* out);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

s32 g_playerBlendDeltaIdsA[2] = {286, 287};
s32 g_playerBlendDeltaIdsB[2] = {288, 289};
s32 D_00274FB0[2] = {2, 2};
s32 D_00274FB8[2] = {48, 64};

struct PlayerTableEntry { s32 id; f32 v; BaseObject* object; };
PlayerTableEntry g_playerObjectTable[8] = {
    { 0x35, 30.0f, 0 }, { 0x36, 30.0f, 0 }, { 0x37, 30.0f, 0 }, { 0x3A, 30.0f, 0 },
    { 0x50, 60.0f, 0 }, { 0x58, 30.0f, 0 }, { 0x170, 30.0f, 0 }, { 0, 0.0f, 0 }
};
float g_requestSteerProfile[4] = {0.0f, 10.0f, 0.00999999978f, 0.0f};
f32 g_requestTurnAwayRamp[4] = { 3.5f, 0.0f, 0.5f, 0.0f };
f32 g_requestDropVelocity[4] = { 0.0f, 0.0f, -1000.0f, 0.0f };
f32 g_requestLandingVolumeCurve[4] = { -0.5f, -0.0025f, 0.0f, 0.0f };
f32 g_requestLandingVolumeRange[2] = { 0.0f, 0.7f };
f32 D_00275068[1] = { 0 };
float g_hullAngleStep = 0.25f;
float g_ringSevenPoints[14] = {0.0f, 1.0f, 0.781831503f, 0.623489797f, 0.974927902f, -0.222520933f, 0.433883727f, -0.90096885f, -0.433883727f, -0.90096885f, -0.974927902f, -0.222520933f, -0.781831503f, 0.623489797f};
float g_ringSeventeenPoints[34] = {1.0f, 0.0f, 0.932472229f, 0.361241668f, 0.739008904f, 0.673695624f, 0.445738345f, 0.895163298f, 0.0922683626f, 0.995734155f, -0.273662984f, 0.961825669f, -0.602634609f, 0.798017204f, -0.850217164f, 0.526432157f, -0.982973099f, 0.183749512f, -0.982973099f, -0.183749512f, -0.850217164f, -0.526432157f, -0.602634609f, -0.798017204f, -0.273662984f, -0.961825669f, 0.0922683626f, -0.995734155f, 0.445738345f, -0.895163298f, 0.739008904f, -0.673695624f, 0.932472229f, -0.361241668f};

struct SlotMover { SlotMoveFn* vtbl; };
struct SlotMoverHolder { u8 pad00[4]; SlotMover* mover; };
// The animation of a blend item or slot (switched_collider.h) as these functions read it: its
// length and the mover of its root.
struct BlendSlotObject {
    u8 pad00[0x34];
    f32 duration;           // 0x34
    u8 pad38[0x9C - 0x38];
    SlotMoverHolder* holder; // 0x9C
};

struct PlayerBlendCurve { u8 pad00[0x10]; void* sequence; };

// Builds the combined animation blend of the six items (a 3 by 2 grid, see
// FillOuterProductTable): for each item it reads the animation's motion over its duration (a
// velocity vector) and the midpoint of two key positions, builds the blend, clears the curve
// fields of its entries and sets the item weights. Gives the blend in *out.
void CreateSixEntryBlend(TurningCollider* self, PlayerBlendItem* items, BlendAnimationView** out)
{
    Vec4 startPos;
    Vec4 endPos;
    BlendAnimationView* blend;
    s32 i;

    if (items[0].anim == 0) {
        *out = 0;
        return;
    }
    items[0].weight = 1.0f;
    ComputeWrappedDeltas(0x50, 6, (u8*)items, 0x30, 2, g_playerBlendDeltaIdsA);
    ComputeWrappedDeltas(0x50, 6, (u8*)items, 0x40, 2, g_playerBlendDeltaIdsB);
    // Each item's motion over its animation, as a velocity, and the midpoint of its two link
    // parts' key positions
    for (i = 0; i < 6; i++) {
        PlayerBlendItem* item = &items[i];
        BlendSlotObject* slotObject = item->anim;
        if (slotObject != 0) {
            f32 one = 1.0f;
            SlotMover* mover = slotObject->holder->mover;
            (*mover->vtbl)((PoseSource*)mover, self, 0.0f, one, 0, &startPos, 0);
            mover = slotObject->holder->mover;
            (*mover->vtbl)((PoseSource*)mover, self, slotObject->duration, one, 0, &endPos, 0);
            *(Vu0::Vec*)&item->velocity = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(startPos), Vu0::Vec::Of(endPos)), Vu0::Vec::ScalarAt(slotObject->duration));
            Vec4 firstKeyPos;
            mover = (SlotMover*)FindEntryByObjectId((BlendAnimationView*)item->anim, (BaseObject*)self->linkPartA)->mover;
            (*mover->vtbl)((PoseSource*)mover, self->linkPartA, item->timeAtFirstKey, one, 0, &firstKeyPos, 0);
            Vec4 secondKeyPos;
            mover = (SlotMover*)FindEntryByObjectId((BlendAnimationView*)item->anim, (BaseObject*)self->linkPartB)->mover;
            (*mover->vtbl)((PoseSource*)mover, self->linkPartB, item->timeAtSecondKey, one, 0, &secondKeyPos, 0);
            Vu0::Vec half = Vu0::Vec::Scalar(0.5f);
            *(Vu0::Vec*)&item->keyMidpoint = Vu0::MulXSum(Vu0::Vec::Of(firstKeyPos), half, Vu0::Vec::Of(secondKeyPos), half);
        }
    }
    // Build the blend: the sources keyed 0x37 to 0x39 keep their curves, 0x3A to 0x3C take the
    // blend's second sequence, all others none
    BuildCombinedBlendAnimation((TurningCollider*)self, 0x50, 6, (u8*)items, 2, D_00274FB8, D_00274FB0, (BlendAnimation**)&blend);
    for (s32 j = 0; j < blend->sourceCount; j++) {
        BlendSourceEntry* entry = (BlendSourceEntry*)(blend->sourceTable + j * 0x1C);
        s32 key = entry->key;
        if (key >= 0x37) {
            if (key < 0x3A) {
                continue;
            }
            if (key < 0x3D) {
                if (entry->mover != 0) {
                    ((PlayerBlendCurve*)entry->mover)->sequence = blend->sequences + 1;
                }
                if (entry->sub != 0) {
                    ((PlayerBlendCurve*)entry->sub)->sequence = blend->sequences + 1;
                }
                continue;
            }
        }
        if (entry->mover != 0) {
            ((PlayerBlendCurve*)entry->mover)->sequence = 0;
        }
        if (entry->sub != 0) {
            ((PlayerBlendCurve*)entry->sub)->sequence = 0;
        }
    }
    SetBlendItemWeights(blend, 0x50, 6, items);
    if (out != 0) {
        *out = blend;
    }
}

// Sums n blend items' vectors into *out: each item's velocity times its weight times its first
// key span divided by scale[1].
void SumBlendEntryVectors(s32 n, PlayerBlendItem* items, f32* scale, Vec4* out)
{
    Vec4 splat;
    Vu0::Q(*out) = Vu0::Zero();
    if (n > 0) {
        do {
            f32 weight = items->weight * (items->firstKeySpan / scale[1]);
            Vu0::Q(splat) = Vu0::FromFloat(weight);
            Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(*out), Vu0::Q(items->velocity), Vu0::Q(splat));
            items++;
        } while (--n);
    }
}
ASM_FUNC(func_001D3A38);

// Casts the segment from one point to another against the colliders in its bounding box; gives 1
// and the fraction of the way to the nearest hit in *ratio (1.0 when it hits nothing).
s32 FindObjectAlongSegment(PlacedObject* self, Vec4* from, Vec4* to, f32* ratio)
{
    Vec4 start;
    Vec4 end;
    ColliderSpan hit;
    s32 count;
    Collider** list;
    start = *from;
    end = *to;
    PushBackMemoryMark();
    GatherCollidersInBox(self->world, (Collider*)self, &start, &end, 0, 0, &count, &list);
    Collider* found = FindNearestSpanObject(0, &start, &end, count, list, &hit);
    *ratio = found != 0 ? Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.q[0]), Vu0::Q(start)))) / Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(start), Vu0::Q(end)))) : 1.0f;
    PopBackMemoryMark();
    return found != 0;
}

// Fills a table of n by m floats, spaced by stride bytes, with the products of two sets of
// weights (rows[i] * cols[j]) given as doubles, where the first of each set is one minus the sum
// of the others. Gives 1 when any entry changed.
s32 FillOuterProductTable(s32 stride, s32 n, s32 m, char* out, ...)
{
    f32 rows[16];
    f32 cols[16];
    double* ap = (double*)((char*)__builtin_next_arg(out) - 32);
    f32 sum = 0.0f;
    s32 i;
    s32 j;
    s32 changed;
    // The row and column weights, the first of each set one minus the others
    for (i = 1; i < n; i++) {
        ap++;
        rows[i] = ConvertDoubleToFloat(ap[-1]);
        sum += rows[i];
    }
    rows[0] = 1.0f - sum;
    sum = 0.0f;
    for (j = 1; j < m; j++) {
        ap++;
        cols[j] = ConvertDoubleToFloat(ap[-1]);
        sum += cols[j];
    }
    cols[0] = 1.0f - sum;
    // Each cell their product, noting any change
    char* cell = out;
    changed = 0;
    for (i = 0; i < n; i++) {
        for (j = 0; j < m; j++) {
            sum = rows[i] * cols[j];
            if (sum != *(f32*)cell) {
                *(f32*)cell = sum;
                changed = 1;
            }
            cell += stride;
        }
    }
    return changed;
}

struct BlendSpan { f32 time; u8 pad4[8]; f32 length; };
struct BlendSpans { u8 pad0[8]; BlendSpan* first; u8 padC[8]; BlendSpan* second; };

// Per-frame weights for the six-entry blend: works out two blend factors from where the player
// stands against the entries' positions and whether the segments between them hit a collider
// (FindObjectAlongSegment), turns them into the weights of a 3 by 2 grid (FillOuterProductTable)
// and, when any weight changed, sets them and the player's heading velocity.
void UpdateSixEntryBlendWeights(TurningCollider* self, PlayerBlendItem* items, BlendAnimationView* blend, void* player)
{
    f32 t;
    f32 lo;
    f32 hi;
    Vec4 va;
    Vec4 vb;
    Vec4 vd;
    Vec4 vc;
    // Across the columns: where the heading speed lies between the first two items' speeds
    if (items[1].anim == 0) {
        t = 0.0f;
    } else {
        f32 zero = 0.0f;
        f32 one = 1.0f;
        f32 firstGap = self->headingVelocity.x - items[0].velocity.x;
        f32 secondGap = self->headingVelocity.x - items[1].velocity.x;
        f32 firstSpan = items[0].firstKeySpan * firstGap;
        t = firstSpan / (firstSpan - items[1].firstKeySpan * secondGap);
        if (t < zero) {
            t = zero;
        } else if (one < t) {
            t = one;
        }
    }
    // The other two factors: the part of each key span still to come, replaced when a collider
    // stands between the item rows' interpolated positions
    if (items[2].anim == 0) {
        lo = 0.0f;
        hi = lo;
    } else {
        BlendSpans* spans = (BlendSpans*)blend->sequences;
        f32 now = ((AnimationPlayer*)player)->time;
        f32 untilFirst = spans->first->time - now;
        if (untilFirst <= 0.0f) {
            untilFirst += blend->blendedDuration;
        }
        f32 firstFraction = untilFirst / spans->first->length;
        f32 untilSecond = spans->second->time - now;
        if (untilSecond <= 0.0f) {
            untilSecond += blend->blendedDuration;
        }
        f32 secondFraction = untilSecond / spans->first->length;
        hi = firstFraction;
        lo = (secondFraction <? firstFraction);
        InterpolateBlendEntryPosition(self, items, lo, t, 2, 3, &va);
        InterpolateBlendEntryPosition(self, items, lo, t, 0, 1, &vb);
        if (FindObjectAlongSegment(self, &va, &vb, (f32*)&vc)) {
            lo = 0.0f;
            hi = 1.0f - vc.x;
        } else if (items[4].anim != 0) {
            InterpolateBlendEntryPosition(self, items, lo, t, 4, 5, &vd);
            if (FindObjectAlongSegment(self, &vb, &vd, (f32*)&vc)) {
                lo = vc.x;
                hi = 0.0f;
            } else {
                lo = 1.0f;
                hi = 0.0f;
            }
        } else {
            lo = 0.0f;
            hi = lo;
        }
    }
    // The 3 by 2 grid of weights; on a change, the blend and the heading velocity follow
    double hv = ConvertFloatToDouble(hi);
    double lv = ConvertFloatToDouble(lo);
    double tv = ConvertFloatToDouble(t);
    if (FillOuterProductTable(0x50, 3, 2, (char*)items, hv, lv, tv)) {
        SetBlendItemWeights(blend, 0x50, 6, items);
        SumBlendEntryVectors(6, items, (f32*)blend->sequences->p8, &self->headingVelocity);
    }
}

#undef F
#undef W

// Stores the heading and sets the six blend weights: 1 and 0 for the first two when the second
// item has no animation, else 1-amount and amount, the rest 0; applies them to the blend and sums
// the items' vectors into the collider's heading velocity.
void SetPlayerBlendWeights(f32 heading, f32 amount, TurningCollider* self, PlayerBlendItem* items, BlendAnimationView* blend)
{
    self->heading = heading;
    if (items[1].anim == 0) {
        items[0].weight = 1.0f;
        items[1].weight = 0.0f;
    } else {
        f32 one = 1.0f;
        items[1].weight = amount;
        items[0].weight = one - amount;
    }
    items[2].weight = 0.0f;
    items[4].weight = 0.0f;
    items[3].weight = 0.0f;
    items[5].weight = 0.0f;
    SetBlendItemWeights(blend, 0x50, 6, items);
    SumBlendEntryVectors(6, items, (f32*)blend->sequences->p8, (Vec4*)&self->headingVelocity);
}

// Builds the combined animation blend of the eight entries: for each it works out the entry's
// velocity vector (from the animation's motion over its duration or from the key object) and then
// sets the weights, with slot 6 starting at 1.0. Gives the blend in *out.
void CreateEightEntryBlend(TurningCollider* self, BlendSlot* slots, BlendAnimationView** out)
{
    Vec4 here;
    Vec4 there;
    Vec4 delta;
    Vec4 scale;
    s32 i;
    slots[6].weight = 1.0f;
    // Each slot's velocity: its animation's motion over its duration, or its link part's (part A
    // for the even slots, B for the odd)
    for (i = 0; i < 8; i++) {
        BlendSlot* slot = &slots[i];
        BlendSlotObject* slotObject = slot->anim;
        if (slotObject->holder && slotObject->holder->mover) {
            SlotMover* mover = slotObject->holder->mover;
            (*mover->vtbl)((PoseSource*)mover, self, 0.0f, 1.0f, 0, &here, 0);
            mover = slotObject->holder->mover;
            (*mover->vtbl)((PoseSource*)mover, self, slotObject->duration, 1.0f, 0, &there, 0);
            Vu0::Q(delta) = Vu0::Sub(Vu0::Q(there), Vu0::Q(here));
            Vu0::Q(scale) = Vu0::FromFloat(-1.0f / slotObject->duration);
            Vu0::Q(slot->velocity) = Vu0::MulX(Vu0::Q(delta), Vu0::Q(scale));
        } else {
            switch (i) {
            case 0:
            case 2:
            case 4:
            case 6: {
                SlotMover* mover = (SlotMover*)FindEntryByObjectId((BlendAnimationView*)slot->anim, (BaseObject*)self->linkPartA)->mover;
                (*mover->vtbl)((PoseSource*)mover, self->linkPartA, 0.0f, 1.0f, 0, 0, &slot->velocity);
                break;
            }
            case 1:
            case 3:
            case 5:
            case 7: {
                SlotMover* mover = (SlotMover*)FindEntryByObjectId((BlendAnimationView*)slot->anim, (BaseObject*)self->linkPartB)->mover;
                (*mover->vtbl)((PoseSource*)mover, self->linkPartB, 0.0f, 1.0f, 0, 0, &slot->velocity);
                break;
            }
            }
        }
    }
    BuildCombinedBlendAnimation(self, 0x20, 8, (u8*)slots, 0, 0, 0, (BlendAnimation**)out);
    SetBlendItemWeights(*out, 0x20, 8, slots);
}
// The three weights of the slots slots[half], slots[half + 2] and slots[half + 4] that follow
// self->headingVelocity: each is its part along the slot's vector over the squared length, scaled
// by `scale` and at least zero. They are made to add up to at most one; what is left goes to
// slots[half + 6].
static inline void SetSlotWeights(Player* self, BlendSlot* slots, s32 half, f32 scale)
{
    f32 zero;
    // Each slot's weight: the heading velocity's part along its vector, at least 0
    u128 v = Vu0::Q(slots[half + 0].velocity);
    f32 length = scale * Vu0::ToFloatMoved(Vu0::Dot(v, v));
    f32 along = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->headingVelocity), v));
    f32 first = along / length;
    zero = 0.0f;
    u128 v2 = Vu0::Q(slots[half + 2].velocity);
    f32 length2 = scale * Vu0::ToFloatMoved(Vu0::Dot(v2, v2));
    u128 v4 = Vu0::Q(slots[half + 4].velocity);
    f32 length4 = scale * Vu0::ToFloatMoved(Vu0::Dot(v4, v4));
    f32 w0 = first >? zero;
    slots[half + 0].weight = w0;
    f32 second = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), v2)) / length2;
    f32 w2 = second >? zero;
    slots[half + 2].weight = w2;
    f32 w4 = (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), Vu0::Q(slots[half + 4].velocity))) / length4) >? zero;
    slots[half + 4].weight = w4;
    // More than 1 in all: scaled down to 1; else the rest goes to slot half + 6
    f32 sum = w0 + w2 + w4;
    if (sum < 1.0f) {
        slots[half + 6].weight = 1.0f - sum;
    } else {
        slots[half + 0].weight = w0 / sum;
        slots[half + 2].weight = w2 / sum;
        slots[half + 4].weight = w4 / sum;
        slots[half + 6].weight = zero;
    }
}

// Sets the weights of the eight-entry blend (animations of the eight directions of the player's
// heading velocity): picks the half (forward or back) from the sign of the velocity against the
// first slot's direction, sets the weights for it, and sets the heading velocity to the blend of
// the slots' vectors scaled by the animation's rate.
void UpdateEightEntryBlendWeights(Player* self, BlendSlot* slots, BlendAnimationView* blend)
{
    Vec4 acc;
    f32 scale = ((AnimationPlayer*)self->stateAnimPlayer)->speed;
    s32 i;
    // The half (forward or back) is chosen once, by the heading velocity against the first slot's
    if (self->eightWayHalf == -1) {
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), Vu0::Q(slots[0].velocity))) < 0.0f)
            self->eightWayHalf = 1;
        else
            self->eightWayHalf = 0;
    }
    for (i = 0; i < 8; i++)
        slots[i].weight = 0.0f;
    switch (self->eightWayHalf) {
    case -1:
        break;
    case 0:
        SetSlotWeights(self, slots, 0, scale);
        break;
    case 1:
        SetSlotWeights(self, slots, 1, scale);
        break;
    }
    // The heading velocity follows the weighted slots at the animation's rate
    Vu0::Q(acc) = Vu0::Zero();
    BlendSlot* slot = slots;
    for (i = 0; i < 8; i++) {
        Vu0::Q(acc) = Vu0::MulAddX(Vu0::Q(acc), Vu0::Q(slot->velocity), Vu0::ScalarAt(slot->weight));
        slot++;
    }
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(acc), Vu0::Scalar(scale));
    SetBlendItemWeights(blend, 0x20, 8, slots);
}
// The smaller and the larger of two floats, by g++'s minimum and maximum operators.
static inline f32 MinF(f32 a, f32 b) { return b <? a; }
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// The velocity of a heading and speed, from six of the slots' velocities: forward (y) by the
// heading's length ahead, and right or left by its side (x), the set picked by the walk mode.
void SetPlayerVelocityFromHeading(Player* self, const BlendSlot* slots, BlendAnimationView* blend, f32 heading, f32 speed)
{
    Vec4 local;
    // The heading in the player's frame: its y picks the half, unless the half is held the other
    // way, which drops the y
    ComputePolarOffset((Vec3*)&local, heading - self->heading, speed, 0.0f);
    f32 half;
    if (10.0f < local.y) {
        if (self->eightWayHalf == 0) {
            local.y = 0.0f;
            half = 0.0f;
        } else {
            half = 1.0f;
        }
    } else if (local.y < -10.0f) {
        if (self->eightWayHalf == 1) {
            local.y = 0.0f;
            half = 1.0f;
        } else {
            half = 0.0f;
        }
    } else if (self->eightWayHalf == -1) {
        half = 0.0f;
    } else {
        half = (f32)self->eightWayHalf;
    }
    // Ahead (y) and to each side (x) from the half's three slots
    if (half == 1.0f) {
        u128 forward = Vu0::Scalar(local.y);
        u128 right = Vu0::Scalar(MaxF(local.x, 0.0f));
        u128 left = Vu0::Scalar(-MinF(local.x, 0.0f));
        Vu0::Q(self->headingVelocity) = Vu0::MulXSum3(Vu0::Q(slots[1].velocity), forward, Vu0::Q(slots[3].velocity), right, Vu0::Q(slots[5].velocity), left);
    } else {
        u128 forward = Vu0::Scalar(-local.y);
        u128 right = Vu0::Scalar(MaxF(local.x, 0.0f));
        u128 left = Vu0::Scalar(-MinF(local.x, 0.0f));
        Vu0::Q(self->headingVelocity) = Vu0::MulXSum3(Vu0::Q(slots[0].velocity), forward, Vu0::Q(slots[2].velocity), right, Vu0::Q(slots[4].velocity), left);
    }
    self->headingVelocity.z = 0.0f;
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::ScalarAt(((AnimationPlayer*)self->stateAnimPlayer)->speed));
}

// Copies the 7-entry player object table (0x54 bytes) to the front heap and fills each entry's
// object by looking its id up in the world.
void ResolvePlayerTableObjects(Player* self)
{
    self->ringCount = 7;
    self->ringAnchors = CopyToFrontMemory(0x54, g_playerObjectTable);
    for (s32 i = 0; i < self->ringCount; i++) {
        PlayerTableEntry* entry = (PlayerTableEntry*)self->ringAnchors + i;
        entry->object = FindFirstObjectById(self->world, 1, entry->id, self);
    }
}

// Per-frame forces of the request sub states: in 0x25, 0x26, 0x29 and 0x30 it cancels gravity and
// steers the position toward rest (holding the height in 0x29 and 0x30 from the heading
// velocity); always turns toward the heading matrix.
void StepPlayerHurt(Player* self)
{
    Vec4 force;
    switch (self->subState) {
    // Shocked or burned: gravity cancelled, eased to rest
    case PLAYER_SUBSTATE_HURT_SHOCKED:
    case PLAYER_SUBSTATE_HURT_BURNED: {
        Vec4 negate;
        Vu0::Q(negate) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(negate));
        AddColliderForce(self, &force);
        SteerColliderTowardPosition(self, 0, 0, (Vec4*)&g_zeroVector, g_requestSteerProfile, g_gameClock.dt);
        break;
    }
    // In a pit: gravity cancelled, eased to rest but for the fall the heading velocity asks
    case PLAYER_SUBSTATE_PIT_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_PIT: {
        Vec4 aim;
        Vec4 negate;
        Vu0::Q(negate) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(negate));
        AddColliderForce(self, &force);
        f32 zero = 0.0f;
        aim = g_zeroVector;
        if (self->headingVelocity.z != zero)
            aim.z = self->velocity.z;
        SteerColliderTowardPosition(self, 0, 0, &aim, g_requestSteerProfile, g_gameClock.dt);
        if (self->headingVelocity.z != zero) {
            force = g_zeroVector;
            force.z = (-self->headingVelocity.z - aim.z) / g_gameClock.dt;
            AddColliderForce(self, &force);
        }
        break;
    }
    case PLAYER_SUBSTATE_WATER_SURVIVE: // the states that apply no force of their own
        break;
    case PLAYER_SUBSTATE_KNOCKED_DOWN:
        break;
    }
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
}

// Per-frame update of the request sub states: in 0x2B it turns the player away from its velocity
// and calls the callback after 0.25 s on the ground; in 0x2C it waits for the animation's end and
// then calls the callback or, if it touches a target of the right kinds, picks a target by cost
// and moves to its state; otherwise it recomputes the arc to the target.
void UpdatePlayerHurt(Player* self)
{
    switch (self->subState) {
    // Turn away from the motion; once on the ground for a quarter second, continue
    case PLAYER_SUBSTATE_KNOCKED_BACK: {
        f32 moving = ArctangentOfRatio(self->velocity.y, self->velocity.x);
        self->heading = ApproachAngleWithRamp(self->heading, moving + 3.1415927f, g_gameClock.dt, g_requestTurnAwayRamp, 0);
        if (0.25f < g_gameClock.time - self->subStateStartTime && self->groundContact != 0) {
            RunPlayerCallback(self);
        }
        break;
    }
    // Continue when the arc's time is up; just before it, a landing target touched takes Sly;
    // otherwise keep the arc aimed at the target
    case PLAYER_SUBSTATE_TOSSED_TO_SAFETY: {
        if (((OwnerSnapshotAttachment*)self->selfPoseSource)->time < g_gameClock.time) {
            RunPlayerCallback(self);
        } else if (self->touchedObject != 0 && ((OwnerSnapshotAttachment*)self->selfPoseSource)->time < g_gameClock.time + 0.25f &&
                   (IsObjectOfKind((BaseObject*)self->touchedObject, 0x76) || IsObjectOfKind((BaseObject*)self->touchedObject, 0x70) ||
                    IsObjectOfKind((BaseObject*)self->touchedObject, 0x71) || IsObjectOfKind((BaseObject*)self->touchedObject, 0x81) ||
                    IsObjectOfKind((BaseObject*)self->touchedObject, 0x6F) || IsObjectOfKind((BaseObject*)self->touchedObject, 0x7F))) {
            if (self->pendingCallback != 0) {
                RunPlayerCallback(self);
            } else {
                void* touched = self->touchedObject;
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                s32 target = ChoosePlayerTargetByCost(self, (BaseObject*)touched);
                SetPlayerState(self, PLAYER_STATE_AIR, target);
            }
        } else {
            ComputeTargetArc(self, (TargetArcSource*)&self->touchedObject, ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time, 0, &((OwnerSnapshotAttachment*)self->selfPoseSource)->pos, 0);
        }
        break;
    }
    }
}

// Sets the callback RunPlayerCallback runs once.
void SetPlayerCallback(Player* self, void (*value)(Player* self))
{
    self->pendingCallback = value;
}

// Clears pending-flag bit 0x10, takes and clears the stored callback and runs it; with none, ends
// the request state when the sub-state is one of 0x2D-0x31, else enters state 2 sub-state 2.
void RunPlayerCallback(Player* self)
{
    s32 flags = self->pendingFlags;
    void (*fn)(Player* self) = self->pendingCallback;

    flags &= -0x11;
    self->pendingCallback = 0;

    self->pendingFlags = flags;
    if (fn != 0) {
        fn(self);
        return;
    }
    if ((u32)(self->subState - PLAYER_SUBSTATE_DEATH_KNOCKED) < 5) {  // one of the five deaths
        FinishPlayerDeath(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    }
}

// The player is hit (slot 76, a message of kind 0 to 6 from a guard or a hazard): refused when
// IsPlayerImmuneToHit says so, or it only ends a context move of mode 2 [inference: the barrel];
// otherwise it remembers the hit and by its kind enters a sub-state of PLAYER_STATE_HURT, a
// survival one when Water Safety, Defy Gravity or a Lucky Charm saves him, a death one when not,
// with a callback to continue. Gives back whether the hit counts (hitCounted) and then sends
// event 0x17, on which the guards taunt.
s32 ApplyHitToPlayer(Player* self, HitRequest* msg)
{
    if (self->desc05()->isImmuneToHit(self, msg->kind) != 0) {
        return 0;
    }
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
        HitRequest* held = msg;
        TriggerScriptEvent(self->heldObject, 0x13, 1, &held);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_BARREL_EXIT);
        return 0;
    }
    // Whether the hit counts: water and pits do not when the Water Safety or Defy Gravity page
    // saves Sly; a counted hit with a Lucky Charm starts the charm's protection pulse
    self->lastHit = *msg;
    if (self->state != PLAYER_STATE_HURT && self->state != PLAYER_STATE_SCRIPTED && self->pulseActive == 0 && (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) == 0 &&
        IsPadSelectFlagHeld(self->world) == 0) {
        s32 saved;
        switch (self->lastHit.kind) {
        case HIT_KIND_WATER:
            saved = GetUsableVaultRewards() & VAULT_REWARD_WATER_SAFETY;
            break;
        case HIT_KIND_PIT:
            saved = GetUsableVaultRewards() & VAULT_REWARD_DEFY_GRAVITY;
            break;
        default:
            self->hitCounted = 1;
            goto check;
        }
        if (saved == 0) {
            self->hitCounted = 1;
        }
    check:
        if (self->hitCounted != 0) {
            if (HasLuckyCharm() != 0) {
                self->pulseActive = 1;
                self->pulseStartTime = g_gameClock.time;
            }
        }
    }
    SetPlayerCallback(self, 0);
    // The sub-state by the kind of hit
    switch (msg->kind) {
    // Knocked back: the hit's own reaction, or the knockback, then ContinueAfterPlayerKnockback
    case HIT_KIND_KNOCKBACK:
        StartSoundEffect(0xA3, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        {
            PlayerRequestFn fn = (PlayerRequestFn)self->lastHit.onPlayerHit;
            if (fn != 0) {
                self->lastHit.onPlayerHit = 0;
                fn(self->lastHit.context, self);
            } else {
                SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
            }
        }
        SetPlayerCallback(self, ContinueAfterPlayerKnockback);
        break;
    // Knocked down: the same, with a sound when thrown up fast, then ContinueAfterPlayerKnockdown
    case HIT_KIND_KNOCKDOWN:
        {
            PlayerRequestFn fn = (PlayerRequestFn)self->lastHit.onPlayerHit;
            if (fn != 0) {
                self->lastHit.onPlayerHit = 0;
                fn(self->lastHit.context, self);
            } else {
                SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
            }
        }
        if (400.0f < self->velocity.z) {
            StartSoundEffect(0xA3, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        SetPlayerCallback(self, ContinueAfterPlayerKnockdown);
        break;
    // Held still while shocked or burned; RestorePlayerMotionAfterHold gives the motion back
    case HIT_KIND_SHOCK:
    case HIT_KIND_BURN: {
        s32 id;
        if (self->state == PLAYER_STATE_ROLL) {
            (*(Quad16*)&self->savedVelocity) = (*(Quad16*)&self->savedSpin) = *(const Quad16*)&g_zeroVector;
        } else {
            (*(Quad16*)&self->savedVelocity) = (*(Quad16*)&self->velocity);
            (*(Quad16*)&self->savedSpin) = (*(Quad16*)&self->angularVelocity);
        }
        self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
        self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
        switch (msg->kind) {
        case HIT_KIND_SHOCK:
            id = PLAYER_SUBSTATE_HURT_SHOCKED;
            break;
        case HIT_KIND_BURN:
            id = PLAYER_SUBSTATE_HURT_BURNED;
            break;
        }
        SetPlayerState(self, PLAYER_STATE_HURT, id);
        SetPlayerCallback(self, RestorePlayerMotionAfterHold);
        break;
    }
    // Water, sinking and pits: survived when the hit does not count or a Lucky Charm takes it,
    // else a death
    case HIT_KIND_WATER:
        if (self->hitCounted == 0 || HasLuckyCharm() != 0) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_WATER_SURVIVE);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_DROWN);
        }
        break;
    case HIT_KIND_SINK:
        self->desc02()->setVelocity(self, (Vec4*)g_requestDropVelocity);
        if (HasLuckyCharm() != 0) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_SINK_SURVIVE);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_SINK);
        }
        break;
    case HIT_KIND_PIT:
        if (self->hitCounted == 0 || HasLuckyCharm() != 0) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_PIT_SURVIVE);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_PIT);
        }
        break;
    }
    // A counted hit is announced (0x17), on which the guards taunt
    if (self->hitCounted != 0) {
        HitNotice m;
        m.receiver = self;
        m.source = msg->source;
        self->desc->sendNotification(self, 0x17, &m);
    }
    return self->hitCounted;
}

// The callback after a kind 0 request has run: when the player touched a target of one of six
// kinds in state 0x2C, it finishes the switched collider and goes to the state for the chosen
// target; otherwise to state 0x24 (finishing the request) or 0x2D when Sly has no lucky charm;
// plays a sound whose volume follows the vertical velocity.
void ContinueAfterPlayerKnockback(Player* self)
{
    // Tossed toward a landing target: with a Lucky Charm, Sly lands on it, else he dies
    if (self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY && self->touchedObject != 0 &&
        (IsObjectOfKind((BaseObject*)self->touchedObject, 0x70) || IsObjectOfKind((BaseObject*)self->touchedObject, 0x71) ||
         IsObjectOfKind((BaseObject*)self->touchedObject, 0x81) || IsObjectOfKind((BaseObject*)self->touchedObject, 0x6F) ||
         IsObjectOfKind((BaseObject*)self->touchedObject, 0x7F) || IsObjectOfKind((BaseObject*)self->touchedObject, 0x76))) {
        if (HasLuckyCharm()) {
            FinishSwitchedCollider(self);
            void* touched = self->touchedObject;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            SetPlayerState(self, 2, ChoosePlayerTargetByCost(self, (BaseObject*)touched));
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
        }
    } else {
        // Otherwise a Lucky Charm lets him recover, else he dies
        if (HasLuckyCharm()) {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_HURT_RECOVER);
            SetPlayerCallback(self, RecoverPlayerFromHit);
        } else {
            SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
        }
    }
    // The landing sound, louder the faster he falls
    if (self->state == PLAYER_STATE_HURT) {
        f32 verticalSpeed = self->velocity.z;
        f32 volume = g_requestLandingVolumeCurve[0] + verticalSpeed * (g_requestLandingVolumeCurve[1] + verticalSpeed * g_requestLandingVolumeCurve[2]);
        f32 lo = g_requestLandingVolumeRange[0];
        f32 hi = g_requestLandingVolumeRange[1];
        if (volume < lo) {
            volume = lo;
        } else if (hi < volume) {
            volume = hi;
        }
        f32 zero = 0.0f;
        StartSoundEffect(0x49, 0, 0, 0, zero, zero, volume, D_00275068[0], zero, 0, 0);
    }
}

// After a knockdown's knockback: plays sound 0xA6, puts the player down on the ground
// (PLAYER_SUBSTATE_KNOCKED_DOWN) and sets RecoverPlayerOrDie as the callback for when that ends.
void ContinueAfterPlayerKnockdown(Player* self)
{
    StartSoundEffect(0xA6, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_DOWN);
    SetPlayerCallback(self, RecoverPlayerOrDie);
}

// The callback of sub-state 0x2A: Sly recovers (slot 0x50, RecoverPlayerFromHit) when a Lucky Charm
// takes the hit, else he dies (PLAYER_SUBSTATE_DEATH_KNOCKED).
void RecoverPlayerOrDie(Player* self)
{
    if (HasLuckyCharm()) {
        self->desc05()->finishHit(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
    }
}

// Gives the player back the velocity and spin held during a shock or burn (slots 0x20 and 0x21),
// then recovers (slot 0x50) when a Lucky Charm takes the hit, else dies (PLAYER_SUBSTATE_DEATH_KNOCKED).
void RestorePlayerMotionAfterHold(Player* self)
{
    self->desc02()->setVelocity(self, &self->savedVelocity);
    self->desc02()->setSpin(self, &self->savedSpin);
    if (HasLuckyCharm()) {
        self->desc05()->finishHit(self);
    } else {
        SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_DEATH_KNOCKED);
    }
}

// Whether a hit of kind kind cannot touch the player now: for kinds 3 and 5 (water, pit) by his state
// and sub-state, for the others while hurt or scripted, while invulnerable after a charm, under the
// button flag or while the pad select is held.
s32 IsPlayerImmuneToHit(Player* self, s32 kind)
{
    s32 state;
    s32 mode;
    // Water and pits, by the state: not again while surviving or dying of one, not in most
    // context moves or some air sub-states, nor on a swing, climb or ledge; else only when
    // scripted or while the pad select is held
    if (kind == HIT_KIND_WATER || kind == HIT_KIND_PIT) {
        switch (self->state) {
        case PLAYER_STATE_HURT:
            switch (self->subState) {
            case PLAYER_SUBSTATE_WATER_SURVIVE:
            case PLAYER_SUBSTATE_PIT_SURVIVE:
            case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            case PLAYER_SUBSTATE_DEATH_DROWN:
            case PLAYER_SUBSTATE_DEATH_PIT:
                return 1;
            case PLAYER_SUBSTATE_SINK_SURVIVE:
            case PLAYER_SUBSTATE_KNOCKED_DOWN:
            case PLAYER_SUBSTATE_KNOCKED_BACK:
            case PLAYER_SUBSTATE_DEATH_KNOCKED:
            case PLAYER_SUBSTATE_DEATH_COLLAPSE:
            default:
                return 0;
            }
        case PLAYER_STATE_CONTEXT:
            mode = self->contextMode;
            if (mode != 3) { if (mode != 6) return 1; }
            return 0;
        case PLAYER_STATE_AIR:
            if (self->subState < PLAYER_SUBSTATE_CONTEXT_IDLE) {
                if (!(self->subState < 9)) return 1;
            }
        case PLAYER_STATE_WALK_EIGHT_WAY:
        default: {
            s32 result = 0;
            if (self->state == PLAYER_STATE_SCRIPTED) goto set;
            if (IsPadSelectFlagHeld((World*)self->world) != 0) {
set:
                result = 1;
            }
            return result;
        }
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
        case PLAYER_STATE_LEDGE_HANG:
            goto one;
        }
    }
    // Any other hit: not while hurt (4) or scripted (11), during the charm's pulse, under the
    // button flag or while the pad select is held
    state = self->state;
    if (state == 4) goto one;
    if (state == 11) goto one;
    if (self->pulseActive != 0) goto one;
    if ((g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) != 0) goto one;
    if (IsPadSelectFlagHeld((World*)self->world) != 0) goto one;
    goto zero;
one:
    return 1;
zero:
    return 0;
}

// Ends a death sub-state: sets the object's crossfade ratio to 1 through its tree and loses a life
// (LoseLife).
void FinishPlayerDeath(void* self)
{
    SetCrossfadeRatioDeep((PlacedObject*)self, 1.0f);
    LoseLife();
}

// A point of the ring in camera space and its angle about the centre.
struct __attribute__((aligned(16))) RingEntry {
    Vec4 pos;               // 0x00
    f32 angle;              // 0x10
    u8 pad14[0x20 - 0x14];
};

// The comparison for SortElements on ring entries: -1 when a's angle is lower than b's, else 1 (so
// ascending by angle).
s32 CompareSortedTargets(RingEntry* a, RingEntry* b) { if (a->angle < b->angle) return -1; return 1; }

// The ring around a set of anchors: the points projected into camera space, the lowest first,
// sorted by angle about it, the hull (a Graham scan against the z axis), the points where the
// hull crosses the centre's x, the angles about the centre, the gaps filled every g_hullAngleStep
// radians, then the strip drawn once per texture with two rows of the three.
// `n - 1` is written at each use and never kept in a variable: the first sort's count and the
// gap loop's start are then two redundant occurrences of one expression, PRE gives them one
// reaching register, and its second life (beside n << 5 in s2) is what puts the first in s3.
// `base` is declared apart from its value: two more insns before GCSE, whose table then has
// retail's 323 buckets and numbers the four hoisted addresses in retail's spill-slot order
// (docs/toolchain/gcse.md, "One reaching register for every occurrence").
void DrawAngleSortedRing(Vec4* at, s32 nOffsets, Point2* offsets, s32 nAnchors, RingAnchor* anchors, RingParams* params, DeferredRequest* request)
{
    RingEntry entries[256];
    Vec4 pt;
    Vec4 center;
    f32 lowest = 3.4028235e+38f;
    RingEntry* low = 0;
    s32 n = 0;
    s32 i;
    s32 next;
    RingEntry* e;
    Vu0::Vec base;
    // Project each anchor's offsets into camera space, at the centre's depth, keeping the lowest
    ProjectPointToCamera(g_camera, at, (f32*)&center);
    for (s32 j = 0; j < nAnchors; j++) {
        RingAnchor* anchor = &anchors[j];
        for (s32 k = 0; k < nOffsets; k++) {
            Point2* off = &offsets[k];
            f32 s = anchor->scale;
            Camera* cam = g_camera;
            base = Vu0::Vec::Of(anchor->obj->worldPos);
            Vu0::Vec sx = Vu0::Vec::Scalar(off->x * s);
            Vu0::Vec ax = Vu0::Vec::Of(cam->rotationMatrix.r[1]);
            Vu0::Vec sy = Vu0::Vec::Scalar(off->y * s);
            Vu0::Vec ay = Vu0::Vec::Of(cam->rotationMatrix.r[2]);
            *(Vu0::Vec*)&pt = Vu0::MulAddX2(base, ax, sx, ay, sy);
            e = &entries[n];
            ProjectPointToCamera(g_camera, &pt, (f32*)e);
            n++;
            e->pos.z = center.z;
            if (e->pos.y < lowest) {
                lowest = e->pos.y;
                low = e;
            }
        }
    }
    // The lowest point first, the rest sorted by their angle about it
    {
        RingEntry t = *low;
        *low = entries[0];
        entries[0] = t;
    }
    for (s32 j = 1; j < n; j++) {
        Vec4 d;
        e = &entries[j];
        *(Vu0::Vec*)&d = Vu0::Sub(Vu0::Vec::Of(e->pos), Vu0::Vec::Of(entries[0].pos));
        e->angle = ArctangentOfRatio(d.y, d.x);
    }
    SortElements(&entries[1], n - 1, 0x20, (s32 (*)(const void*, const void*))CompareSortedTargets);
    // The convex hull (Graham scan), closed by its first point
    RingEntry* top = entries;
    for (i = 0; i < n;) {
        next = i + 1;
        e = &entries[i];
        while (top >= &entries[2]) {
            Vu0::Vec c = Vu0::Cross(Vu0::Sub(Vu0::Vec::Of(top[-1].pos), Vu0::Vec::Of(top[-2].pos)), Vu0::Vec::Of(g_unitZVector));
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(e->pos), Vu0::Vec::Of(top[-2].pos)), c)) < 0.0f) {
                break;
            }
            top--;
        }
        *top = *e;
        top++;
        i = next;
    }
    n = top - entries;
    entries[n] = entries[0];
    // The hull's centre, from its bounds
    Vec4 lo;
    Vec4 hi;
    lo = hi = center;
    for (i = n - 1; i >= 0; i--) {
        e = &entries[i];
        *(Vu0::Vec*)&lo = Vu0::Min(Vu0::Vec::Of(lo), Vu0::Vec::Of(e->pos));
        *(Vu0::Vec*)&hi = Vu0::Max(Vu0::Vec::Of(hi), Vu0::Vec::Of(e->pos));
    }
    *(Vu0::Vec*)&center = Vu0::MulXSum(Vu0::Vec::Of(lo), Vu0::Vec::Scalar(0.5f), Vu0::Vec::Of(hi), Vu0::Vec::Scalar(0.5f));
    // Add the points where the hull crosses the centre's x
    for (i = n - 1; i >= 0; i--) {
        e = &entries[i];
        f32 x0 = e[0].pos.x;
        f32 x1 = e[1].pos.x;
        if ((x0 - center.x) * (x1 - center.x) < 0.0f) {
            f32 t = (center.x - x0) / (x1 - x0);
            Vu0::Vec s0 = Vu0::Vec::Scalar(1.0f - t);
            Vu0::Vec p0 = Vu0::Vec::Of(e[0].pos);
            Vu0::Vec s1 = Vu0::Vec::Scalar(t);
            Vu0::Vec p1 = Vu0::Vec::Of(e[1].pos);
            *(Vu0::Vec*)&entries[n++].pos = Vu0::MulXSum(p0, s0, p1, s1);
        }
    }
    // Sort the points by their angle about the centre
    for (i = n - 1; i >= 0; i--) {
        Vec4 d;
        e = &entries[i];
        *(Vu0::Vec*)&d = Vu0::Sub(Vu0::Vec::Of(e->pos), Vu0::Vec::Of(center));
        e->angle = WrapAngle(ArctangentOfRatio(d.y, d.x));
    }
    SortElements(entries, n, 0x20, (s32 (*)(const void*, const void*))CompareSortedTargets);
    entries[n] = entries[0];
    // Fill each gap wider than g_hullAngleStep with points along its edge, and sort again
    {
        Vu0::Vec prev = Vu0::Vec::Of(e[n].pos);
        f32 prevAngle = e[n].angle;
        for (i = n - 1; i >= 0;) {
            s32 down = i - 1;
            Vu0::Vec from;
            Vu0::Vec to;
            from = prev;
            to = Vu0::Vec::Of(entries[i].pos);
            prev = to;
            f32 a = prevAngle;
            prevAngle = entries[i].angle;
            s32 steps = (s32)(__builtin_fabsf(WrapAngle(a - prevAngle)) / g_hullAngleStep);
            if (steps > 0) {
                for (i = 0; i < steps;) {
                    i++;
                    f32 t = (f32)i / (f32)(steps + 1);
                    Vec4 d;
                    e = &entries[n++];
                    *(Vu0::Vec*)&e->pos = Vu0::MulXSum(to, Vu0::Vec::Scalar(1.0f - t), from, Vu0::Vec::Scalar(t));
                    *(Vu0::Vec*)&d = Vu0::Sub(Vu0::Vec::Of(e->pos), Vu0::Vec::Of(center));
                    e->angle = ArctangentOfRatio(d.y, d.x);
                }
            }
            i = down;
        }
    }
    SortElements(entries, n, 0x20, (s32 (*)(const void*, const void*))CompareSortedTargets);
    entries[n] = entries[0];
    // Draw: each row's shape scaled by the depth
    VertexBatch batch;
    InitVertexBatch(&batch);
    BeginDmaTag(&g_vifPacketWriter);
    SetVertexBatchTransform(&batch, (u8*)&g_zeroVector, (u8*)&g_identityMatrix);
    Vec4 rows[3];
    s32 r;
    for (r = 0; r < 3; r++) {
        rows[r] = *(Vec4*)&params->rows[r].shape;
        rows[r].x = rows[r].x / center.z;
        rows[r].z = rows[r].z * center.z;
    }
    // For each texture, a strip between two of the three rows: u runs round the ring (in mode 1
    // by the angle from straight up) and scrolls with time
    for (s32 s = 0; s < 2; s++) {
        AnimRecord* tex = params->textures[s];
        if (tex == 0) {
            continue;
        }
        f32 prev = -3.1415927f;
        SetVertexBatchMode(&batch, (u8*)tex);
        f32 u0 = WrapModulo(g_gameClock.time * params->rate, 1.0f);
        for (i = 0; i <= n;) {
            Vec4 d;
            f32 uv[2];
            next = i + 1;
            e = &entries[i];
            *(Vu0::Vec*)&d = Vu0::Sub(Vu0::Vec::Of(e->pos), Vu0::Vec::Of(center));
            f32 a = e->angle;
            while (a < prev) {
                a += 6.2831855f;
            }
            prev = a;
            switch (params->mode) {
            case 0:
            default:
                uv[0] = u0 + params->uScale * a * 0.15915494f;
                break;
            case 1:
                uv[0] = u0 + params->uScale * __builtin_fabsf(WrapAngle(a - 1.5707964f)) * 0.15915494f;
                break;
            }
            for (r = s; r <= s + 1; r++) {
                uv[1] = params->rows[r].v;
                f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(d)));
                Vu0::Vec w = Vu0::Vec::Scalar(((rows + r)->x + len * ((rows + r)->y + len * (rows + r)->z)) / len);
                *(Vu0::Vec*)&pt = Vu0::MulAddX2(Vu0::Vec::Of(center), Vu0::Vec::Of(d), w, Vu0::Vec::Of(g_unitZVector), Vu0::Vec::ScalarAtValue(params->rows[r].lift));
                UnprojectCameraPoint(g_camera, (f32*)&pt, &pt);
                SetVertexTexCoord(&batch, (U64P*)uv);
                Rgba4 c = *(Rgba4*)&params->rows[r].color;
                SetVertexColor(&batch, &c);
                SetVertexPosition(&batch, (Vec3*)&pt);
                AddVertex(&batch, 0);
            }
            i = next;
        }
        FlushVertexBatch(&batch);
    }
    CloseDmaTag(&g_vifPacketWriter);
    DestroyVertexBatch(&batch, 2);
}

// The three rings each keep their parameter block as a function-local static with a brace
// initialiser (include/ring_params.h); the textures are looked up at every call. Each is a
// deferred request's callback (QueuePlayerEffectRingDraw), the player the request's argument.
void DrawPlayerShockRing(DeferredRequest* request)
{
    Player* player = (Player*)request->arg;
    static RingParams params = {
        0, 5.0f, 1.0f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, RingColor(0x00000000) },
            { { 0.0f, 1.0f, 0.0f }, 0.5f, -100.0f, RingColor(0xFFFFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, 0.0f, RingColor(0xFFFFFFFF) },
        },
    };
    params.textures[0] = 0;
    params.textures[1] = FindAnimRecord(0x15C);
    DrawAngleSortedRing(&player->worldPos, 7, (Point2*)g_ringSevenPoints, player->ringCount, (RingAnchor*)player->ringAnchors, &params, request);
}

// Deferred draw callback of the second marker ring: draws the ring of seven points around the
// player from the player's ring anchors with a fixed parameter set and the texture of animation
// record 0x15D.
void DrawPlayerBurnRing(DeferredRequest* request)
{
    Player* player = (Player*)request->arg;
    static RingParams params = {
        1, 5.0f, 0.5f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    AnimRecord* texture = FindAnimRecord(0x15D);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawAngleSortedRing(&player->worldPos, 7, (Point2*)g_ringSevenPoints, player->ringCount, (RingAnchor*)player->ringAnchors, &params, request);
}

// Deferred draw callback of the third marker ring: draws a ring of 17 points around the player
// with the texture of animation record 0x15C, scaled to 60.
void DrawPlayerElectricRollRing(DeferredRequest* request)
{
    Player* player = (Player*)request->arg;
    static RingParams params = {
        0, 5.0f, 1.0f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, RingColor(0x00000000) },
            { { 0.0f, 1.0f, 0.0f }, 0.5f, -100.0f, RingColor(0xFFFFFFFF) },
            { { 25.0f, 1.0f, 0.0f }, 1.0f, 0.0f, RingColor(0xFFFFFFFF) },
        },
    };
    RingAnchor anchor;
    params.textures[0] = 0;
    params.textures[1] = FindAnimRecord(0x15C);
    anchor.scale = 60.0f;
    anchor.obj = (PlacedObject*)player;
    DrawAngleSortedRing(&player->worldPos, 0x11, (Point2*)g_ringSeventeenPoints, 1, &anchor, &params, request);
}
