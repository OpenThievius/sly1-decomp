// SPDX-License-Identifier: CC0-1.0
// From 0x1D36F0 to 0x1D62E0 (its .rodata from 0x24DBD0, its .data from 0x274FA0, its .bss from
// 0x605550): the player's locomotion blends (the six-entry run blend, whose two first items the
// stick's level weighs, and the eight-entry walk blend), PLAYER_STATE_HURT's step and update, the
// hits the player takes (ApplyHitToPlayer) and the callbacks that end them in a recovery or a
// death, and the rings drawn around a shocked, burned or electric-rolling Sly. Its name is ours.
#include "common.h"
#include "class_id.h"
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
#include "functions/player_contact.h"
#include "functions/player.h"
#include "functions/target_arc.h"
#include "functions/player_request.h"
#include "functions/player_target.h"
#include "functions/packet_writer.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "math_constants.h"

typedef void (*SlotMoveFn)(PoseSource* source, void* body, f32 time, f32 scale, s32 flags, Vec4* out, Vec4* out2);
typedef void (*PlayerRequestFn)(void* data, Player* self);

extern "C" f32 ConvertDoubleToFloat(double x);
extern "C" double ConvertFloatToDouble(f32 x);
void InterpolateBlendEntryPosition(void* collider, void* items, f32 a, f32 b, s32 i, s32 j, void* out);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

s32 g_playerBlendMarkerIdsA[2] = {286, 287};
s32 g_playerBlendMarkerIdsB[2] = {288, 289};
s32 g_sixBlendKeyCounts[2] = {2, 2};
s32 g_sixBlendKeyOffsets[2] = {offsetof(PlayerBlendItem, timeAtFirstKey), offsetof(PlayerBlendItem, timeAtSecondKey)};

// The player's ring anchors, by object id, each reaching 30 (60 for 0x50), and an unused zero
// entry: ResolvePlayerRingAnchors copies the first PLAYER_RING_ANCHOR_COUNT and finds each object.
#define PLAYER_RING_ANCHOR_COUNT 7
RingAnchor g_playerRingAnchors[8] = {
    { 0x35, 30.0f, 0 }, { 0x36, 30.0f, 0 }, { 0x37, 30.0f, 0 }, { 0x3A, 30.0f, 0 },
    { 0x50, 60.0f, 0 }, { 0x58, 30.0f, 0 }, { 0x170, 30.0f, 0 }, { 0, 0.0f, 0 }
};
float g_hurtHoldVelocityGain[4] = {0.0f, 10.0f, 0.00999999978f, 0.0f};
f32 g_knockbackTurnAwayRamp[4] = { 3.5f, 0.0f, 0.5f, 0.0f };
f32 g_sinkVelocity[4] = { 0.0f, 0.0f, -1000.0f, 0.0f };
f32 g_knockbackLandingVolumeCurve[4] = { -0.5f, -0.0025f, 0.0f, 0.0f };
f32 g_knockbackLandingVolumeRange[2] = { 0.0f, 0.7f };
f32 g_hurtLandingSoundPitch = 0.0f;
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

// The six-entry blend's grid: three rows of two items (FillOuterProductTable).
// The sounds of the hurt states [inference: named from when they play].
enum HurtSound {
    HURT_SOUND_LAND = 0x49,     // landing after a knockback, louder the faster the fall
    HURT_SOUND_HIT = 0xA3,      // knocked back, or knocked down and thrown up fast
    HURT_SOUND_KNOCKED_DOWN = 0xA6,
};

// The rings' outlines (g_ringSevenPoints, g_ringSeventeenPoints: unit circle points) and their
// textures (animation records) [inference: the shock and burn effects].
#define RING_SEVEN_POINT_COUNT 7
#define RING_SEVENTEEN_POINT_COUNT 17
#define RING_TEXTURE_ELECTRIC 0x15C
#define RING_TEXTURE_FIRE 0x15D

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

    if (items[0].anim == 0) {
        *out = 0;
        return;
    }
    items[0].weight = 1.0f;
    FillBlendItemKeyRanges(sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, (u8*)items, offsetof(PlayerBlendItem, timeAtFirstKey), 2, g_playerBlendMarkerIdsA);
    FillBlendItemKeyRanges(sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, (u8*)items, offsetof(PlayerBlendItem, timeAtSecondKey), 2, g_playerBlendMarkerIdsB);
    // Each item's motion over its animation, as a velocity, and the midpoint of its two link
    // parts' key positions
    for (i = 0; i < SIX_BLEND_ITEMS; i++) {
        PlayerBlendItem* item = &items[i];
        BlendSlotObject* slotObject = item->anim;
        if (slotObject != 0) {
            SlotMover* mover = slotObject->holder->mover;
            (*mover->vtbl)((PoseSource*)mover, self, 0.0f, 1.0f, 0, &startPos, 0);
            mover = slotObject->holder->mover;
            (*mover->vtbl)((PoseSource*)mover, self, slotObject->duration, 1.0f, 0, &endPos, 0);
            Vu0::Q(item->velocity) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(startPos), Vu0::Vec::Of(endPos)), Vu0::Vec::ScalarAt(slotObject->duration)).q;
            Vec4 firstKeyPos;
            mover = (SlotMover*)FindEntryByObjectId((Animation*)item->anim, self->footA)->mover;
            (*mover->vtbl)((PoseSource*)mover, self->footA, item->timeAtFirstKey, 1.0f, 0, &firstKeyPos, 0);
            Vec4 secondKeyPos;
            mover = (SlotMover*)FindEntryByObjectId((Animation*)item->anim, self->footB)->mover;
            (*mover->vtbl)((PoseSource*)mover, self->footB, item->timeAtSecondKey, 1.0f, 0, &secondKeyPos, 0);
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
    SetBlendItemWeights(blend, sizeof(PlayerBlendItem), SIX_BLEND_ITEMS, items);
    if (out != 0) {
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
    GatherCollidersInBox(self->world, (Collider*)self, &start, &end, 0, 0, &count, &list);
    Collider* found = FindNearestSpanObject(0, &start, &end, count, list, &hit);
    *ratio = found != 0 ? Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.q[0]), Vu0::Q(start)))) / Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(start), Vu0::Q(end)))) : 1.0f;
    PopBackMemoryMark();
    return found != 0;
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

struct BlendSpan { f32 time; u8 pad4[8]; f32 length; };
struct BlendSpans { u8 pad0[8]; BlendSpan* first; u8 padC[8]; BlendSpan* second; };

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
    if (items[1].anim == 0) {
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
    if (items[2].anim == 0) {
        lastRowWeight = 0.0f;
        middleRowWeight = lastRowWeight;
    } else {
        BlendSpans* spans = (BlendSpans*)blend->sequences;
        f32 now = ((AnimationPlayer*)player)->time;
        f32 untilFirst = spans->first->time - now;
        if (untilFirst <= 0.0f) {
            untilFirst += blend->length;
        }
        f32 firstFraction = untilFirst / spans->first->length;
        f32 untilSecond = spans->second->time - now;
        if (untilSecond <= 0.0f) {
            untilSecond += blend->length;
        }
        f32 secondFraction = untilSecond / spans->first->length;
        middleRowWeight = firstFraction;
        lastRowWeight = (secondFraction <? firstFraction);
        InterpolateBlendEntryPosition(self, items, lastRowWeight, columnWeight, 2, 3, &middleRowPos);
        InterpolateBlendEntryPosition(self, items, lastRowWeight, columnWeight, 0, 1, &firstRowPos);
        if (FindObjectAlongSegment(self, &middleRowPos, &firstRowPos, &hitRatio)) {
            lastRowWeight = 0.0f;
            middleRowWeight = 1.0f - hitRatio;
        } else if (items[4].anim != 0) {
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
    if (items[1].anim == 0) {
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
            // The even slots follow footA, the odd ones footB
            switch (i) {
            case 0:
            case 2:
            case 4:
            case 6: {
                SlotMover* mover = (SlotMover*)FindEntryByObjectId((Animation*)slot->anim, self->footA)->mover;
                (*mover->vtbl)((PoseSource*)mover, self->footA, 0.0f, 1.0f, 0, 0, &slot->velocity);
                break;
            }
            case 1:
            case 3:
            case 5:
            case 7: {
                SlotMover* mover = (SlotMover*)FindEntryByObjectId((Animation*)slot->anim, self->footB)->mover;
                (*mover->vtbl)((PoseSource*)mover, self->footB, 0.0f, 1.0f, 0, 0, &slot->velocity);
                break;
            }
            }
        }
    }
    BuildCombinedBlendAnimation(self, sizeof(BlendSlot), EIGHT_BLEND_SLOTS, (u8*)slots, 0, 0, 0, out);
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
    f32 scale = ((AnimationPlayer*)self->stateAnimPlayer)->speed;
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
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::ScalarAt(((AnimationPlayer*)self->stateAnimPlayer)->speed));
}

// Copies the player's ring anchors to the front heap and fills each anchor's object with the first
// object of its id in the player's group.
void ResolvePlayerRingAnchors(Player* self)
{
    self->ringCount = PLAYER_RING_ANCHOR_COUNT;
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(PLAYER_RING_ANCHOR_COUNT * sizeof(RingAnchor), g_playerRingAnchors);
    for (s32 i = 0; i < self->ringCount; i++) {
        RingAnchor* anchor = self->ringAnchors + i;
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

// Per-frame forces of the hurt sub-states (PLAYER_STATE_HURT's step): shocked or burned, gravity
// is canceled and the player eased to rest; in a pit, the same but for the fall the heading
// velocity asks; always turns toward the heading matrix.
void StepPlayerHurt(Player* self)
{
    Vec4 force;
    switch (self->subState) {
    // Shocked or burned: gravity canceled, eased to rest
    case PLAYER_SUBSTATE_HURT_SHOCKED:
    case PLAYER_SUBSTATE_HURT_BURNED: {
        Vec4 negate;
        Vu0::Q(negate) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(negate));
        AddColliderForce(self, &force);
        SteerColliderTowardPosition(self, 0, 0, &g_zeroVector, g_hurtHoldVelocityGain, g_gameClock.dt);
        break;
    }
    // In a pit: gravity canceled, eased to rest but for the fall the heading velocity asks
    case PLAYER_SUBSTATE_PIT_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_PIT: {
        Vec4 aim;
        Vec4 negate;
        Vu0::Q(negate) = Vu0::FromFloat(-1.0f);
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(negate));
        AddColliderForce(self, &force);
        aim = g_zeroVector;
        if (self->headingVelocity.z != 0.0f)
            aim.z = self->velocity.z;
        SteerColliderTowardPosition(self, 0, 0, &aim, g_hurtHoldVelocityGain, g_gameClock.dt);
        if (self->headingVelocity.z != 0.0f) {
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

// Per-frame update of the hurt sub-states: knocked back, the player turns away from his motion
// and continues (RunPlayerCallback) a quarter second after landing; tossed to safety, he continues
// when the arc's time is up, takes a landing target touched just before, or else keeps the arc
// aimed at the target.
void UpdatePlayerHurt(Player* self)
{
    switch (self->subState) {
    // Turn away from the motion; once on the ground for a quarter second, continue
    case PLAYER_SUBSTATE_KNOCKED_BACK: {
        f32 moving = ArctangentOfRatio(self->velocity.y, self->velocity.x);
        self->heading = ApproachAngleWithRamp(self->heading, moving + PI, g_gameClock.dt, g_knockbackTurnAwayRamp, 0);
        if (0.25f < g_gameClock.time - self->subStateStartTime && self->groundContact != 0) {
            RunPlayerCallback(self);
        }
        break;
    }
    // Continue when the arc's time is up; just before it, a landing target touched takes Sly;
    // otherwise keep the arc aimed at the target
    case PLAYER_SUBSTATE_TOSSED_TO_SAFETY: {
        if (self->selfPoseSource->time < g_gameClock.time) {
            RunPlayerCallback(self);
        } else if (self->touchedObject != 0 && ((OwnerSnapshotAttachment*)self->selfPoseSource)->time < g_gameClock.time + 0.25f &&
                   (IsObjectOfKind(self->touchedObject, CLASS_HOOK_SPOT) || IsObjectOfKind(self->touchedObject, CLASS_CLIMBABLE) ||
                    IsObjectOfKind(self->touchedObject, CLASS_RAIL) || IsObjectOfKind(self->touchedObject, CLASS_SPIRE_POINT) ||
                    IsObjectOfKind(self->touchedObject, CLASS_TARGET_CURVE) || IsObjectOfKind(self->touchedObject, CLASS_TARGET_POINT))) {
            if (self->pendingCallback != 0) {
                RunPlayerCallback(self);
            } else {
                void* touched = self->touchedObject;
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                s32 target = ChoosePlayerTargetByCost(self, (BaseObject*)touched);
                SetPlayerState(self, PLAYER_STATE_AIR, target);
            }
        } else {
            ComputeTargetArc(self, (TargetArcSource*)&self->touchedObject, ((OwnerSnapshotAttachment*)self->selfPoseSource)->time - g_gameClock.time, 0, &self->selfPoseSource->pos, 0);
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

// Clears the pending callback flag (PLAYER_PENDING_CALLBACK), takes and clears the
// stored callback and runs it; with none, finishes a death sub-state, or else drops the player
// into a fall.
void RunPlayerCallback(Player* self)
{
    s32 flags = self->pendingFlags;
    void (*fn)(Player* self) = self->pendingCallback;

    flags &= ~PLAYER_PENDING_CALLBACK;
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
        TriggerScriptEvent(self->heldObject, SCRIPT_EVENT_HIT, 1, &held);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_BARREL_EXIT);
        return 0;
    }
    // Whether the hit counts: water and pits do not when the Water Safety or Defy Gravity page
    // saves Sly; a counted hit with a Lucky Charm starts the charm's protection pulse. None counts
    // while he is already hurt or scripted, during the pulse, under BUTTON_CODE_FLAG_BLOCK_REQUESTS
    // or while the pad select is held. Only water and pits get past IsPlayerImmuneToHit then (while
    // hurt, during the pulse or under the flag), and hitCounted is left as it is: once
    // RecoverPlayerFromHit has cleared it, they cost nothing
    self->lastHit = *msg;
    if (self->state != PLAYER_STATE_HURT && self->state != PLAYER_STATE_SCRIPTED && self->pulseActive == 0 && (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) == 0 &&
        IsPadSelectFlagHeld(self->world) == 0) {
        switch (self->lastHit.kind) {
        case HIT_KIND_WATER:
            if ((GetUsableVaultRewards() & VAULT_REWARD_WATER_SAFETY) == 0) {
                self->hitCounted = 1;
            }
            break;
        case HIT_KIND_PIT:
            if ((GetUsableVaultRewards() & VAULT_REWARD_DEFY_GRAVITY) == 0) {
                self->hitCounted = 1;
            }
            break;
        default:
            self->hitCounted = 1;
            break;
        }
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
        StartSoundEffect(HURT_SOUND_HIT, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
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
            StartSoundEffect(HURT_SOUND_HIT, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        SetPlayerCallback(self, ContinueAfterPlayerKnockdown);
        break;
    // Held still while shocked or burned; RestorePlayerMotionAfterHold gives the motion back
    case HIT_KIND_SHOCK:
    case HIT_KIND_BURN: {
        s32 id;
        if (self->state == PLAYER_STATE_ROLL) {
            self->savedVelocity = self->savedSpin = g_zeroVector;
        } else {
            self->savedVelocity = self->velocity;
            self->savedSpin = self->angularVelocity;
        }
        self->desc02()->setVelocity(self, &g_zeroVector);
        self->desc02()->setSpin(self, &g_zeroVector);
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
        self->desc02()->setVelocity(self, (Vec4*)g_sinkVelocity);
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
        HitNotice notice;
        notice.receiver = self;
        notice.source = msg->source;
        self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
    }
    return self->hitCounted;
}

// The callback after a knockback (HIT_KIND_KNOCKBACK): tossed onto a landing target, Sly takes
// it when a Lucky Charm saves him; otherwise he recovers with a charm; without one he dies. A
// landing sound follows, its volume from the vertical speed.
void ContinueAfterPlayerKnockback(Player* self)
{
    // Tossed toward a landing target: with a Lucky Charm, Sly lands on it, else he dies
    if (self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY && self->touchedObject != 0 &&
        (IsObjectOfKind(self->touchedObject, CLASS_CLIMBABLE) || IsObjectOfKind(self->touchedObject, CLASS_RAIL) ||
         IsObjectOfKind(self->touchedObject, CLASS_SPIRE_POINT) || IsObjectOfKind(self->touchedObject, CLASS_TARGET_CURVE) ||
         IsObjectOfKind(self->touchedObject, CLASS_TARGET_POINT) || IsObjectOfKind(self->touchedObject, CLASS_HOOK_SPOT))) {
        if (HasLuckyCharm()) {
            FinishSwitchedCollider(self);
            void* touched = self->touchedObject;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            SetPlayerState(self, PLAYER_STATE_AIR, ChoosePlayerTargetByCost(self, (BaseObject*)touched));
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
        f32 volume = g_knockbackLandingVolumeCurve[0] + verticalSpeed * (g_knockbackLandingVolumeCurve[1] + verticalSpeed * g_knockbackLandingVolumeCurve[2]);
        f32 quietest = g_knockbackLandingVolumeRange[0];
        f32 loudest = g_knockbackLandingVolumeRange[1];
        if (volume < quietest) {
            volume = quietest;
        } else if (loudest < volume) {
            volume = loudest;
        }
        StartSoundEffect(HURT_SOUND_LAND, 0, 0, 0, 0.0f, 0.0f, volume, g_hurtLandingSoundPitch, 0.0f, 0, 0);
    }
}

// After a knockdown's knockback: plays the knocked-down sound, puts the player down on the ground
// (PLAYER_SUBSTATE_KNOCKED_DOWN) and sets RecoverPlayerOrDie as the callback for when that ends.
void ContinueAfterPlayerKnockdown(Player* self)
{
    StartSoundEffect(HURT_SOUND_KNOCKED_DOWN, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_DOWN);
    SetPlayerCallback(self, RecoverPlayerOrDie);
}

// The callback of PLAYER_SUBSTATE_KNOCKED_DOWN: Sly recovers (slot 0x50, RecoverPlayerFromHit) when a Lucky Charm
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

// Whether a hit of the given kind cannot touch the player now (the isImmuneToHit slot that
// ApplyHitToPlayer asks): for water and pits by his state and sub-state, for the others while
// hurt or scripted, during a Lucky Charm's pulse, under the button flag or while the pad select
// is held.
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
            if (mode != PLAYER_CONTEXT_MODE_INVISIBLE && mode != PLAYER_CONTEXT_MODE_REACH) {
                return 1;
            }
            return 0;
        case PLAYER_STATE_AIR:
            // The automatic leaps (PLAYER_SUBSTATE_LEAP_TO_TARGET up to the context sub-states);
            // the other air sub-states as below
            if (self->subState < PLAYER_SUBSTATE_CONTEXT_IDLE) {
                if (!(self->subState < PLAYER_SUBSTATE_LEAP_TO_TARGET)) return 1;
            }
        case PLAYER_STATE_WALK_EIGHT_WAY:
        default: {
            return self->state == PLAYER_STATE_SCRIPTED || IsPadSelectFlagHeld((World*)self->world) != 0;
        }
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
        case PLAYER_STATE_LEDGE_HANG:
            return 1;
        }
    }
    // Any other hit: not while hurt or scripted, during the charm's pulse, under the button flag
    // or while the pad select is held
    state = self->state;
    if (state == PLAYER_STATE_HURT || state == PLAYER_STATE_SCRIPTED || self->pulseActive != 0 ||
        (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) != 0 || IsPadSelectFlagHeld((World*)self->world) != 0) {
        return 1;
    }
    return 0;
}

// Ends a death sub-state: sets the object's crossfade ratio to 1 through its tree and loses a life
// (LoseLife).
void FinishPlayerDeath(void* self)
{
    SetCrossfadeRatioDeep((PlacedObject*)self, 1.0f);
    LoseLife();
}

// A point of the ring in camera space and its angle about the center.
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
// hull crosses the center's x, the angles about the center, the gaps filled every g_hullAngleStep
// radians, then the strip drawn once per texture with two rows of the three.
void DrawAngleSortedRing(Vec4* at, s32 nOffsets, Point2* offsets, s32 nAnchors, RingAnchor* anchors, RingParams* params, DeferredRequest* request)
{
    RingEntry entries[256];
    Vec4 point;
    Vec4 center;
    f32 lowest = F32_MAX;
    RingEntry* lowestEntry = 0;
    s32 count = 0;
    s32 i;
    s32 next;
    RingEntry* entry;
    Vu0::Vec base;
    // Project each anchor's offsets into camera space, at the center's depth, keeping the lowest
    ProjectPointToCamera(g_camera, at, (f32*)&center);
    for (s32 j = 0; j < nAnchors; j++) {
        RingAnchor* anchor = &anchors[j];
        for (s32 k = 0; k < nOffsets; k++) {
            Point2* offset = &offsets[k];
            f32 reach = anchor->scale;
            Camera* camera = g_camera;
            base = Vu0::Vec::Of(anchor->obj->worldPos);
            Vu0::Vec alongX = Vu0::Vec::Scalar(offset->x * reach);
            Vu0::Vec cameraX = Vu0::Vec::Of(camera->rotationMatrix.r[1]);
            Vu0::Vec alongY = Vu0::Vec::Scalar(offset->y * reach);
            Vu0::Vec cameraY = Vu0::Vec::Of(camera->rotationMatrix.r[2]);
            *(Vu0::Vec*)&point = Vu0::MulAddX2(base, cameraX, alongX, cameraY, alongY);
            entry = &entries[count];
            ProjectPointToCamera(g_camera, &point, (f32*)entry);
            count++;
            entry->pos.z = center.z;
            if (entry->pos.y < lowest) {
                lowest = entry->pos.y;
                lowestEntry = entry;
            }
        }
    }
    // The lowest point first, the rest sorted by their angle about it
    {
        RingEntry swap = *lowestEntry;
        *lowestEntry = entries[0];
        entries[0] = swap;
    }
    for (s32 j = 1; j < count; j++) {
        Vec4 fromCenter;
        entry = &entries[j];
        *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(entries[0].pos));
        entry->angle = ArctangentOfRatio(fromCenter.y, fromCenter.x);
    }
    SortElements(&entries[1], count - 1, sizeof(RingEntry), (s32 (*)(const void*, const void*))CompareSortedTargets);
    // The convex hull (Graham scan), closed by its first point
    RingEntry* top = entries;
    for (i = 0; i < count;) {
        next = i + 1;
        entry = &entries[i];
        while (top >= &entries[2]) {
            Vu0::Vec edgeNormal = Vu0::Cross(Vu0::Sub(Vu0::Vec::Of(top[-1].pos), Vu0::Vec::Of(top[-2].pos)), Vu0::Vec::Of(g_unitZVector));
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(top[-2].pos)), edgeNormal)) < 0.0f) {
                break;
            }
            top--;
        }
        *top = *entry;
        top++;
        i = next;
    }
    count = top - entries;
    entries[count] = entries[0];
    // The hull's center, from its bounds
    Vec4 boundsMin;
    Vec4 boundsMax;
    boundsMin = boundsMax = center;
    for (i = count - 1; i >= 0; i--) {
        entry = &entries[i];
        *(Vu0::Vec*)&boundsMin = Vu0::Min(Vu0::Vec::Of(boundsMin), Vu0::Vec::Of(entry->pos));
        *(Vu0::Vec*)&boundsMax = Vu0::Max(Vu0::Vec::Of(boundsMax), Vu0::Vec::Of(entry->pos));
    }
    *(Vu0::Vec*)&center = Vu0::MulXSum(Vu0::Vec::Of(boundsMin), Vu0::Vec::Scalar(0.5f), Vu0::Vec::Of(boundsMax), Vu0::Vec::Scalar(0.5f));
    // Add the points where the hull crosses the center's x
    for (i = count - 1; i >= 0; i--) {
        entry = &entries[i];
        f32 x0 = entry[0].pos.x;
        f32 x1 = entry[1].pos.x;
        if ((x0 - center.x) * (x1 - center.x) < 0.0f) {
            f32 fraction = (center.x - x0) / (x1 - x0);
            Vu0::Vec s0 = Vu0::Vec::Scalar(1.0f - fraction);
            Vu0::Vec p0 = Vu0::Vec::Of(entry[0].pos);
            Vu0::Vec s1 = Vu0::Vec::Scalar(fraction);
            Vu0::Vec p1 = Vu0::Vec::Of(entry[1].pos);
            *(Vu0::Vec*)&entries[count++].pos = Vu0::MulXSum(p0, s0, p1, s1);
        }
    }
    // Sort the points by their angle about the center
    for (i = count - 1; i >= 0; i--) {
        Vec4 fromCenter;
        entry = &entries[i];
        *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
        entry->angle = WrapAngle(ArctangentOfRatio(fromCenter.y, fromCenter.x));
    }
    SortElements(entries, count, sizeof(RingEntry), (s32 (*)(const void*, const void*))CompareSortedTargets);
    entries[count] = entries[0];
    // Fill each gap wider than g_hullAngleStep with points along its edge, and sort again
    {
        Vu0::Vec prev = Vu0::Vec::Of(entry[count].pos);
        f32 prevAngle = entry[count].angle;
        for (i = count - 1; i >= 0;) {
            s32 down = i - 1;
            Vu0::Vec from;
            Vu0::Vec to;
            from = prev;
            to = Vu0::Vec::Of(entries[i].pos);
            prev = to;
            f32 angle = prevAngle;
            prevAngle = entries[i].angle;
            s32 steps = (s32)(__builtin_fabsf(WrapAngle(angle - prevAngle)) / g_hullAngleStep);
            if (steps > 0) {
                for (i = 0; i < steps;) {
                    i++;
                    f32 fraction = (f32)i / (f32)(steps + 1);
                    Vec4 fromCenter;
                    entry = &entries[count++];
                    *(Vu0::Vec*)&entry->pos = Vu0::MulXSum(to, Vu0::Vec::Scalar(1.0f - fraction), from, Vu0::Vec::Scalar(fraction));
                    *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
                    entry->angle = ArctangentOfRatio(fromCenter.y, fromCenter.x);
                }
            }
            i = down;
        }
    }
    SortElements(entries, count, sizeof(RingEntry), (s32 (*)(const void*, const void*))CompareSortedTargets);
    entries[count] = entries[0];
    // Draw: each row's shape scaled by the depth
    VertexBatch batch;
    InitVertexBatch(&batch);
    BeginDmaTag(&g_vifPacketWriter);
    SetVertexBatchTransform(&batch, (u8*)&g_zeroVector, (u8*)&g_identityMatrix);
    Vec4 rows[3];
    s32 row;
    for (row = 0; row < 3; row++) {
        rows[row] = *(Vec4*)&params->rows[row].shape;
        rows[row].x = rows[row].x / center.z;
        rows[row].z = rows[row].z * center.z;
    }
    // For each texture, a strip between two of the three rows: u runs round the ring (in mode 1
    // by the angle from straight up) and scrolls with time
    for (s32 strip = 0; strip < 2; strip++) {
        AnimRecord* texture = params->textures[strip];
        if (texture == 0) {
            continue;
        }
        f32 prev = -PI;
        SetVertexBatchMode(&batch, (u8*)texture);
        f32 scroll = WrapModulo(g_gameClock.time * params->rate, 1.0f);
        for (i = 0; i <= count;) {
            Vec4 fromCenter;
            f32 texCoord[2];
            next = i + 1;
            entry = &entries[i];
            *(Vu0::Vec*)&fromCenter = Vu0::Sub(Vu0::Vec::Of(entry->pos), Vu0::Vec::Of(center));
            f32 angle = entry->angle;
            while (angle < prev) {
                angle += 2.0f * PI;
            }
            prev = angle;
            switch (params->mode) {
            case 0:
            default:
                texCoord[0] = scroll + params->uScale * angle * (1.0f / (2.0f * PI));
                break;
            case 1:
                texCoord[0] = scroll + params->uScale * __builtin_fabsf(WrapAngle(angle - PI / 2.0f)) * (1.0f / (2.0f * PI));
                break;
            }
            for (row = strip; row <= strip + 1; row++) {
                texCoord[1] = params->rows[row].v;
                f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(fromCenter)));
                Vu0::Vec radiusScale = Vu0::Vec::Scalar(((rows + row)->x + distance * ((rows + row)->y + distance * (rows + row)->z)) / distance);
                *(Vu0::Vec*)&point = Vu0::MulAddX2(Vu0::Vec::Of(center), Vu0::Vec::Of(fromCenter), radiusScale, Vu0::Vec::Of(g_unitZVector), Vu0::Vec::ScalarAtValue(params->rows[row].lift));
                UnprojectCameraPoint(g_camera, (f32*)&point, &point);
                SetVertexTexCoord(&batch, (U64P*)texCoord);
                Rgba4 color = *(Rgba4*)&params->rows[row].color;
                SetVertexColor(&batch, &color);
                SetVertexPosition(&batch, (Vec3*)&point);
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
// initializer (include/ring_params.h); the textures are looked up at every call. Each is a
// deferred request's callback (QueuePlayerEffectRingDraw), the player the request's argument.
// The shock ring: the electric texture in the second strip only, around the player's ring anchors.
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
    params.textures[1] = FindAnimRecord(RING_TEXTURE_ELECTRIC);
    DrawAngleSortedRing(&player->worldPos, RING_SEVEN_POINT_COUNT, (Point2*)g_ringSevenPoints, player->ringCount, player->ringAnchors, &params, request);
}

// The burn ring: the fire texture in both strips, its u from the angle's distance to upright,
// around the player's ring anchors.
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
    AnimRecord* texture = FindAnimRecord(RING_TEXTURE_FIRE);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawAngleSortedRing(&player->worldPos, RING_SEVEN_POINT_COUNT, (Point2*)g_ringSevenPoints, player->ringCount, player->ringAnchors, &params, request);
}

// The electric ring of a Roll: the electric texture around the player alone (one anchor reaching
// 60, outlined by 17 points).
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
    params.textures[1] = FindAnimRecord(RING_TEXTURE_ELECTRIC);
    anchor.scale = 60.0f;
    anchor.obj = (PlacedObject*)player;
    DrawAngleSortedRing(&player->worldPos, RING_SEVENTEEN_POINT_COUNT, (Point2*)g_ringSeventeenPoints, 1, &anchor, &params, request);
}
