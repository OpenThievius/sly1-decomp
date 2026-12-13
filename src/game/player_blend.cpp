// SPDX-License-Identifier: CC0-1.0
// From 0x1D36F0 to 0x1D4848 (its .rodata CreateEightEntryBlend's jump table from 0x24DBD0 to
// 0x24DBF0, its .data from 0x274FA0 to 0x274FC0): the player's locomotion blends: the six-entry
// run blend, whose two first items the stick's level weighs (CreateSixEntryBlend,
// UpdateSixEntryBlendWeights, SetPlayerBlendWeights, with its helpers), the eight-entry walk
// blend (CreateEightEntryBlend, UpdateEightEntryBlendWeights), and the planar velocity the
// heading gives through the eight-entry blend's slots (SetPlayerVelocityFromHeading).
// Evidence: its start is player_hurt.cpp's former start, the edge after power_up.cpp.
// Choice: its end, the cut from player_hurt.cpp, is by role (2026-12-13); no signal shows it.
// Each side's .rodata and .data are read only by its own functions: the last of this file's
// that reads any is CreateEightEntryBlend (0x1D4148, jtbl_0024DBD0), the first of
// player_hurt.cpp's ResolvePlayerRingAnchors (0x1D4848, g_playerRingAnchors at 0x274FC0) or,
// without it, StepPlayerHurt (0x1D48E8, jtbl_0024DBF0 and g_hurtHoldVelocityGain at 0x275020).
// The next .rodata, a jump table, is on 16 at 0x24DBF0, and both possible .data starts are on 16
// (each unit's .data is on 8), so by the data the cut could be at any function start from
// 0x1D4348 to 0x1D48E8; built whole, the cuts at 0x1D4348, 0x1D4848 and 0x1D48E8 all printed
// MATCH (2026-12-13). It is at 0x1D4848, where the blends end; the ring anchors go with the
// rings they hold (player_hurt.cpp). Its name is ours, after the blends.
#include "common.h"
#include "switched_collider.h"
#include "attachment.h"
#include "shapes.h"
#include "aim_blend_grid.h"
#include "placed_object.h"
#include "vu0.h"
#include "functions/blend_animation.h"
#include "functions/heap.h"
#include "functions/player_blend.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/placed_object.h"

extern "C" f32 ConvertDoubleToFloat(double x);
extern "C" double ConvertFloatToDouble(f32 x);
void InterpolateBlendEntryPosition(void* collider, void* items, f32 a, f32 b, s32 i, s32 j, void* out);

s32 g_playerBlendMarkerIdsA[2] = {286, 287};
s32 g_playerBlendMarkerIdsB[2] = {288, 289};
s32 g_sixBlendKeyCounts[2] = {2, 2};
s32 g_sixBlendKeyOffsets[2] = {offsetof(PlayerBlendItem, timeAtFirstKey), offsetof(PlayerBlendItem, timeAtSecondKey)};

// The six-entry blend's grid: three rows of two items (FillOuterProductTable).

#define SIX_BLEND_ROWS 3
#define SIX_BLEND_COLUMNS 2
#define SIX_BLEND_ITEMS (SIX_BLEND_ROWS * SIX_BLEND_COLUMNS)
// The eight-entry blend's slot count.
#define EIGHT_BLEND_SLOTS 8
// Track keys (object ids) of the six-entry blend: 0x37..0x39 keep their own curves, 0x3A..0x3C
// follow the blend's second sequence [inference: the two legs' sides; 0x37 and 0x38 are the link
// ids of footTipA and legPartA, 0x3A and 0x3B those of footTipB and legPartB].
#define SIX_BLEND_KEY_OWN_CURVE_FIRST 0x37
#define SIX_BLEND_KEY_SECOND_SEQUENCE_FIRST 0x3A
#define SIX_BLEND_KEY_SECOND_SEQUENCE_END 0x3D

// Builds the combined animation blend of the six items (a 3 by 2 grid, see
// FillOuterProductTable): for each item it reads the animation's motion over its duration (a
// velocity vector) and the midpoint of two key positions, builds the blend, clears the curve
// fields of its entries and sets the item weights. Gives the blend in *out.
void CreateSixEntryBlend(TurningCollider* self, PlayerBlendItem* items, BlendAnimation** out)
{
    Vec4 startPos;
    Vec4 endPos;
    BlendAnimation* blend;
    s32 i;

    if (items[0].anim == NULL) {
        *out = NULL;
        return;
    }
    items[0].weight = 1.0f;
    FillBlendItemKeyRanges(sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, (u8*)items, offsetof(PlayerBlendItem, timeAtFirstKey), 2, g_playerBlendMarkerIdsA);
    FillBlendItemKeyRanges(sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, (u8*)items, offsetof(PlayerBlendItem, timeAtSecondKey), 2, g_playerBlendMarkerIdsB);
    // Each item's motion over its animation, as a velocity, and the midpoint of its two link
    // parts' key positions
    for (i = 0; i < SIX_BLEND_ITEMS; i++) {
        PlayerBlendItem* item = &items[i];
        Animation* slotObject = item->anim;
        if (slotObject != NULL) {
            PositionCurve* mover = slotObject->movedTrack->pos;
            mover->vt->eval(mover, self, 0.0f, 1.0f, 0, &startPos, NULL);
            mover = slotObject->movedTrack->pos;
            mover->vt->eval(mover, self, slotObject->length, 1.0f, 0, &endPos, NULL);
            Vu0::Q(item->velocity) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(startPos), Vu0::Vec::Of(endPos)), Vu0::Vec::ScalarAt(slotObject->length)).q;
            Vec4 firstKeyPos;
            mover = (PositionCurve*)FindEntryByObjectId(item->anim, self->footA)->mover;
            mover->vt->eval(mover, self->footA, item->timeAtFirstKey, 1.0f, 0, &firstKeyPos, NULL);
            Vec4 secondKeyPos;
            mover = (PositionCurve*)FindEntryByObjectId(item->anim, self->footB)->mover;
            mover->vt->eval(mover, self->footB, item->timeAtSecondKey, 1.0f, 0, &secondKeyPos, NULL);
            Vu0::Vec half = Vu0::Vec::Scalar(0.5f);
            Vu0::Q(item->keyMidpoint) = Vu0::MulXSum(Vu0::Vec::Of(firstKeyPos), half, Vu0::Vec::Of(secondKeyPos), half).q;
        }
    }
    // Build the blend: the sources keyed 0x37 to 0x39 keep their curves, 0x3A to 0x3C take the
    // blend's second sequence, all others none
    BuildCombinedBlendAnimation((TurningCollider*)self, sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, (u8*)items, 2, g_sixBlendKeyOffsets, g_sixBlendKeyCounts, &blend);
    for (s32 j = 0; j < blend->trackCount; j++) {
        BlendSourceEntry* entry = &((BlendSourceEntry*)blend->tracks)[j];
        s32 key = entry->key;
        if (key >= SIX_BLEND_KEY_OWN_CURVE_FIRST) {
            if (key < SIX_BLEND_KEY_SECOND_SEQUENCE_FIRST) {
                continue;
            }
            if (key < SIX_BLEND_KEY_SECOND_SEQUENCE_END) {
                if (entry->mover != NULL) {
                    ((BlendedPositionCurve*)entry->mover)->sequence = blend->sequences + 1;
                }
                if (entry->sub != NULL) {
                    ((BlendedRotationCurve*)entry->sub)->sequence = blend->sequences + 1;
                }
                continue;
            }
        }
        if (entry->mover != NULL) {
            ((BlendedPositionCurve*)entry->mover)->sequence = NULL;
        }
        if (entry->sub != NULL) {
            ((BlendedRotationCurve*)entry->sub)->sequence = NULL;
        }
    }
    SetBlendItemWeights(blend, sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, items);
    if (out != NULL) {
        *out = blend;
    }
}

// Sums count blend items' vectors into *out: each item's velocity times its weight times its first
// key span divided by scale[1].
void SumBlendEntryVectors(s32 count, PlayerBlendItem* items, f32* scale, Vec4* out)
{
    Vec4 splat;
    Vu0::Q(*out) = Vu0::Zero();
    if (count > 0) {
        do {
            f32 weight = items->weight * (items->firstKeySpan / scale[1]);
            Vu0::Q(splat) = Vu0::FromFloat(weight);
            Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(*out), Vu0::Q(items->velocity), Vu0::Q(splat));
            items++;
        } while (--count);
    }
}
// The probe vertex's place at two blend factors of a pair of blend entries: the entries'
// velocities and key midpoints blended by the factors, carried into the player's heading frame.
void InterpolateBlendEntryPosition(void* collider, void* entries, f32 a, f32 b, s32 i, s32 j, void* outPos)
{
    TurningCollider* self = (TurningCollider*)collider;
    PlayerBlendItem* first = &((PlayerBlendItem*)entries)[i];
    PlayerBlendItem* second = &((PlayerBlendItem*)entries)[j];
    f32 inv = 1.0f - b;
    f32 firstSpan = inv * first->firstKeySpan;
    f32 secondSpan = b * second->firstKeySpan;
    f32 sum = firstSpan + secondSpan;
    f32 along = a * inv * first->firstKeyReturnSpan + a * b * second->firstKeyReturnSpan;
    Vec4 start, velocity, mid, offset, turned;
    u128 firstWeight = Vu0::Scalar(firstSpan / sum);
    u128 firstVelocity = Vu0::Q(first->velocity);
    u128 secondWeight = Vu0::Scalar(secondSpan / sum);
    u128 secondVelocity = Vu0::Q(second->velocity);
    Vu0::Q(velocity) = Vu0::MulXSum(firstVelocity, firstWeight, secondVelocity, secondWeight);
    u128 probe = Vu0::Q(self->mesh.verts[self->probeIndex]);
    Vu0::Q(start) = Vu0::MulAddX(probe, Vu0::Q(velocity), Vu0::Scalar(along));
    u128 firstMidWeight = Vu0::Scalar(inv);
    u128 firstMid = Vu0::Q(first->keyMidpoint);
    u128 secondMidWeight = Vu0::Scalar(b);
    u128 secondMid = Vu0::Q(second->keyMidpoint);
    Vu0::Q(mid) = Vu0::MulXSum(firstMid, firstMidWeight, secondMid, secondMidWeight);
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(mid), Vu0::Q(start));
    Vu0::Q(turned) = Vu0::Rotate(self->headingMatrix, Vu0::Q(offset));
    Vu0::Q(*(Vec4*)outPos) = Vu0::Add(Vu0::Q(*self->probeVertex), Vu0::Q(turned));
}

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
    GatherCollidersInBox(self->world, (Collider*)self, &start, &end, NULL, NULL, &count, &list);
    Collider* found = FindNearestSpanObject(0, &start, &end, count, list, &hit);
    *ratio = found != NULL ? Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.q[0]), Vu0::Q(start)))) / Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(start), Vu0::Q(end)))) : 1.0f;
    PopBackMemoryMark();
    return found != NULL;
}

// Fills a table of rowCount by columnCount floats, spaced by stride bytes, with the products of two sets of
// weights (rows[i] * cols[j]) given as doubles, where the first of each set is one minus the sum
// of the others. Gives 1 when any entry changed.
s32 FillOuterProductTable(s32 stride, s32 rowCount, s32 columnCount, char* out, ...)
{
    f32 rows[16];
    f32 cols[16];
    double* argument = (double*)((char*)__builtin_next_arg(out) - 32);
    f32 sum = 0.0f;
    s32 i;
    s32 j;
    s32 changed;
    // The row and column weights, the first of each set one minus the others
    for (i = 1; i < rowCount; i++) {
        argument++;
        rows[i] = ConvertDoubleToFloat(argument[-1]);
        sum += rows[i];
    }
    rows[0] = 1.0f - sum;
    sum = 0.0f;
    for (j = 1; j < columnCount; j++) {
        argument++;
        cols[j] = ConvertDoubleToFloat(argument[-1]);
        sum += cols[j];
    }
    cols[0] = 1.0f - sum;
    // Each cell their product, noting any change
    char* cell = out;
    changed = 0;
    for (i = 0; i < rowCount; i++) {
        for (j = 0; j < columnCount; j++) {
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

// Per-frame weights for the six-entry blend: works out two blend factors from where the player
// stands against the entries' positions and whether the segments between them hit a collider
// (FindObjectAlongSegment), turns them into the weights of a 3 by 2 grid (FillOuterProductTable)
// and, when any weight changed, sets them and the player's heading velocity.
void UpdateSixEntryBlendWeights(TurningCollider* self, PlayerBlendItem* items, BlendAnimation* blend, void* player)
{
    f32 columnWeight;
    f32 lastRowWeight;
    f32 middleRowWeight;
    Vec4 middleRowPos;
    Vec4 firstRowPos;
    Vec4 lastRowPos;
    f32 hitRatio;
    // Across the columns: where the heading speed lies between the first two items' speeds
    if (items[1].anim == NULL) {
        columnWeight = 0.0f;
    } else {
        f32 firstGap = self->headingVelocity.x - items[0].velocity.x;
        f32 secondGap = self->headingVelocity.x - items[1].velocity.x;
        f32 firstSpan = items[0].firstKeySpan * firstGap;
        columnWeight = firstSpan / (firstSpan - items[1].firstKeySpan * secondGap);
        f32 minWeight = 0.0f;
        f32 maxWeight = 1.0f;
        if (columnWeight < minWeight) {
            columnWeight = minWeight;
        } else if (maxWeight < columnWeight) {
            columnWeight = maxWeight;
        }
    }
    // The other two factors: the part of each key span still to come, replaced when a collider
    // stands between the item rows' interpolated positions
    if (items[2].anim == NULL) {
        lastRowWeight = 0.0f;
        middleRowWeight = lastRowWeight;
    } else {
        // The first key range of each of the blend's two sequences; both fractions are of the
        // length of the first sequence's second range.
        BlendSequence* spans = blend->sequences;
        f32 now = ((AnimationPlayer*)player)->time;
        f32 untilFirst = spans[0].ranges[0].start - now;
        if (untilFirst <= 0.0f) {
            untilFirst += blend->length;
        }
        f32 firstFraction = untilFirst / spans[0].ranges[1].length;
        f32 untilSecond = spans[1].ranges[0].start - now;
        if (untilSecond <= 0.0f) {
            untilSecond += blend->length;
        }
        f32 secondFraction = untilSecond / spans[0].ranges[1].length;
        middleRowWeight = firstFraction;
        lastRowWeight = (secondFraction <? firstFraction);
        InterpolateBlendEntryPosition(self, items, lastRowWeight, columnWeight, 2, 3, &middleRowPos);
        InterpolateBlendEntryPosition(self, items, lastRowWeight, columnWeight, 0, 1, &firstRowPos);
        if (FindObjectAlongSegment(self, &middleRowPos, &firstRowPos, &hitRatio)) {
            lastRowWeight = 0.0f;
            middleRowWeight = 1.0f - hitRatio;
        } else if (items[4].anim != NULL) {
            InterpolateBlendEntryPosition(self, items, lastRowWeight, columnWeight, 4, 5, &lastRowPos);
            if (FindObjectAlongSegment(self, &firstRowPos, &lastRowPos, &hitRatio)) {
                lastRowWeight = hitRatio;
                middleRowWeight = 0.0f;
            } else {
                lastRowWeight = 1.0f;
                middleRowWeight = 0.0f;
            }
        } else {
            lastRowWeight = 0.0f;
            middleRowWeight = lastRowWeight;
        }
    }
    // The 3 by 2 grid of weights; on a change, the blend and the heading velocity follow
    double middleRowArg = ConvertFloatToDouble(middleRowWeight);
    double lastRowArg = ConvertFloatToDouble(lastRowWeight);
    double columnArg = ConvertFloatToDouble(columnWeight);
    if (FillOuterProductTable(sizeof(PlayerBlendItem), SIX_BLEND_ROWS, SIX_BLEND_COLUMNS, (char*)items, middleRowArg, lastRowArg, columnArg)) {
        SetBlendItemWeights(blend, sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, items);
        SumBlendEntryVectors(SIX_BLEND_ITEMS, items, (f32*)blend->sequences->ranges, &self->headingVelocity);
    }
}

// Stores the heading and sets the six blend weights: 1 and 0 for the first two when the second
// item has no animation, else 1-amount and amount, the rest 0; applies them to the blend and sums
// the items' vectors into the collider's heading velocity. ControlPlayer calls it each frame of
// PLAYER_STATE_RUN with the camera-relative stick heading and level: the heading is taken at once
// (ApplyPlayerDefaultSteering then turns the body toward it), and the speed is that of the two
// clips' own motion mixed by how far the stick is pushed [inference: a walk clip and a run clip],
// with no speed constant of its own.
void SetPlayerBlendWeights(f32 heading, f32 amount, TurningCollider* self, PlayerBlendItem* items, BlendAnimation* blend)
{
    self->heading = heading;
    if (items[1].anim == NULL) {
        items[0].weight = 1.0f;
        items[1].weight = 0.0f;
    } else {
        items[1].weight = amount;
        items[0].weight = 1.0f - amount;
    }
    items[2].weight = 0.0f;
    items[4].weight = 0.0f;
    items[3].weight = 0.0f;
    items[5].weight = 0.0f;
    SetBlendItemWeights(blend, sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, items);
    SumBlendEntryVectors(SIX_BLEND_ITEMS, items, (f32*)blend->sequences->ranges, (Vec4*)&self->headingVelocity);
}

// Builds the combined animation blend of the eight entries: for each it works out the entry's
// velocity vector (from the animation's motion over its duration or from the key object) and then
// sets the weights, with slot 6 starting at 1.0. Gives the blend in *out.
void CreateEightEntryBlend(TurningCollider* self, BlendSlot* slots, BlendAnimation** out)
{
    Vec4 here;
    Vec4 there;
    Vec4 delta;
    Vec4 scale;
    s32 i;
    slots[6].weight = 1.0f;
    // Each slot's velocity: its animation's motion over its duration, or its foot's (footA for
    // the even slots, footB for the odd)
    for (i = 0; i < EIGHT_BLEND_SLOTS; i++) {
        BlendSlot* slot = &slots[i];
        Animation* slotObject = slot->anim;
        if (slotObject->movedTrack && slotObject->movedTrack->pos) {
            PositionCurve* mover = slotObject->movedTrack->pos;
            mover->vt->eval(mover, self, 0.0f, 1.0f, 0, &here, NULL);
            mover = slotObject->movedTrack->pos;
            mover->vt->eval(mover, self, slotObject->length, 1.0f, 0, &there, NULL);
            Vu0::Q(delta) = Vu0::Sub(Vu0::Q(there), Vu0::Q(here));
            Vu0::Q(scale) = Vu0::FromFloat(-1.0f / slotObject->length);
            Vu0::Q(slot->velocity) = Vu0::MulX(Vu0::Q(delta), Vu0::Q(scale));
        } else {
            // The even slots follow footA, the odd ones footB
            switch (i) {
            case 0:
            case 2:
            case 4:
            case 6: {
                PositionCurve* mover = (PositionCurve*)FindEntryByObjectId(slot->anim, self->footA)->mover;
                mover->vt->eval(mover, self->footA, 0.0f, 1.0f, 0, NULL, &slot->velocity);
                break;
            }
            case 1:
            case 3:
            case 5:
            case 7: {
                PositionCurve* mover = (PositionCurve*)FindEntryByObjectId(slot->anim, self->footB)->mover;
                mover->vt->eval(mover, self->footB, 0.0f, 1.0f, 0, NULL, &slot->velocity);
                break;
            }
            }
        }
    }
    BuildCombinedBlendAnimation(self, sizeof(BlendSlot), EIGHT_BLEND_SLOTS, (u8*)slots, 0, NULL, NULL, out);
    SetBlendItemWeights(*out, sizeof(BlendSlot), EIGHT_BLEND_SLOTS, slots);
}
// The three weights of the slots slots[half], slots[half + 2] and slots[half + 4] that follow
// self->headingVelocity: each is its part along the slot's vector over the squared length, scaled
// by `scale` and at least zero. They are made to add up to at most one; what is left goes to
// slots[half + 6].
static inline void SetSlotWeights(Player* self, BlendSlot* slots, s32 half, f32 scale)
{
    f32 zero;
    // Each slot's weight: the heading velocity's part along its vector, at least 0
    u128 velocity0 = Vu0::Q(slots[half + 0].velocity);
    f32 scaledLength0 = scale * Vu0::ToFloatMoved(Vu0::Dot(velocity0, velocity0));
    f32 dot0 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->headingVelocity), velocity0));
    f32 along0 = dot0 / scaledLength0;
    zero = 0.0f;
    u128 velocity2 = Vu0::Q(slots[half + 2].velocity);
    f32 scaledLength2 = scale * Vu0::ToFloatMoved(Vu0::Dot(velocity2, velocity2));
    u128 velocity4 = Vu0::Q(slots[half + 4].velocity);
    f32 scaledLength4 = scale * Vu0::ToFloatMoved(Vu0::Dot(velocity4, velocity4));
    f32 weight0 = along0 >? zero;
    slots[half + 0].weight = weight0;
    f32 along2 = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), velocity2)) / scaledLength2;
    f32 weight2 = along2 >? zero;
    slots[half + 2].weight = weight2;
    f32 weight4 = (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), Vu0::Q(slots[half + 4].velocity))) / scaledLength4) >? zero;
    slots[half + 4].weight = weight4;
    // More than 1 in all: scaled down to 1; else the rest goes to slot half + 6
    f32 sum = weight0 + weight2 + weight4;
    if (sum < 1.0f) {
        slots[half + 6].weight = 1.0f - sum;
    } else {
        slots[half + 0].weight = weight0 / sum;
        slots[half + 2].weight = weight2 / sum;
        slots[half + 4].weight = weight4 / sum;
        slots[half + 6].weight = zero;
    }
}

// Sets the weights of the eight-entry blend (animations of the eight directions of the player's
// heading velocity): picks the half (forward or back) from the sign of the velocity against the
// first slot's direction, sets the weights for it, and sets the heading velocity to the blend of
// the slots' vectors scaled by the animation's rate.
void UpdateEightEntryBlendWeights(Player* self, BlendSlot* slots, BlendAnimation* blend)
{
    Vec4 acc;
    f32 scale = self->stateAnimPlayer->speed;
    s32 i;
    // The half (forward or back) is chosen once, by the heading velocity against the first slot's
    if (self->eightWayHalf == -1) {
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), Vu0::Q(slots[0].velocity))) < 0.0f)
            self->eightWayHalf = 1;
        else
            self->eightWayHalf = 0;
    }
    for (i = 0; i < EIGHT_BLEND_SLOTS; i++)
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
    for (i = 0; i < EIGHT_BLEND_SLOTS; i++) {
        Vu0::Q(acc) = Vu0::MulAddX(Vu0::Q(acc), Vu0::Q(slot->velocity), Vu0::ScalarAt(slot->weight));
        slot++;
    }
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(acc), Vu0::Scalar(scale));
    SetBlendItemWeights(blend, sizeof(BlendSlot), EIGHT_BLEND_SLOTS, slots);
}
// The smaller and the larger of two floats, by g++'s minimum and maximum operators.
static inline f32 MinF(f32 a, f32 b) { return b <? a; }
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// The velocity of a heading and speed, from six of the slots' velocities: forward (y) by the
// heading's length ahead, and right or left by its side (x), the set picked by the walk mode.
void SetPlayerVelocityFromHeading(Player* self, const BlendSlot* slots, BlendAnimation* blend, f32 heading, f32 speed)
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
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::ScalarAt(self->stateAnimPlayer->speed));
}
