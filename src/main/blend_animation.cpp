// SPDX-License-Identifier: CC0-1.0
// The combined blend animations, 0x138FF0 to 0x139B70 (no .rodata, .data or .bss of its own):
// LoopOverMinCountNoOp, BuildCombinedBlendAnimation and the duration, weight and range helpers
// it uses, and SetBlendEntryRecordFlag. The edges are not proved by retail, only by the change
// of role: the world's contact pairs end before it (world_contacts.cpp) and the alpha state
// packets and world-listed objects begin after it (world_listed_object.cpp); none of these
// functions reads .rodata or .data of either side, so the cut before could lie from 0x138F28 to
// 0x139038 and the one after from 0x139B38 to 0x139B70. The name is ours, after its role.
#include "common.h"
#include "asm_func.h"
#include "list_iter.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "world_listed_object.h"
#include "effect_spawner.h"
#include "world.h"
#include "child_group_object.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "owned_record.h"
#include "object_message.h"
#include "globals.h"
#include "anim_curve.h"
#include "attachment.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "vu0.h"
#include "placed_object.h"
#include "collider.h"
#include "class_id.h"
#include "functions/blend_animation.h"
#include "functions/heap.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/warp_menu.h"

// An item of a blend (count of them, stride bytes apart; BlendEntry's layout): its weight, and
// its source animation.
struct BlendItem { f32 weight; Animation* src; };

// The curve kinds a blend's combined tracks use: kind 2 position and rotation curves, and the
// two blended weight curves (AngleBlendWeightCurve, ValueBlendWeightCurve).
#define CURVE_KIND_BLEND 2
#define WEIGHT_CURVE_KIND_ANGLE_BLEND 3
#define WEIGHT_CURVE_KIND_VALUE_BLEND 4

// Loops min(countA, countB) times doing nothing; probably what is left of a compiled-out loop
// over two event lists (BuildCombinedBlendAnimation's timed events).
void LoopOverMinCountNoOp(s32 countA, const void* listA, s32 countB, const void* listB)
{
    s32 i;
    for (i = 0; i < (countA < countB ? countA : countB); i++) {
    }
}

// Builds one blend animation (a record of class CLASS_SKIP_ANIMATION_PLAYER) from count items a stride
// apart, each holding a weight and a source animation: it makes the key sequences (sequenceCount
// of them, each with pairCounts[i] time pairs found at pairOffsets[i] in each item) and, for each
// track target of any source, a combined position, rotation and weight curve whose slot i is item
// i's curve, copying the first source's other fields. *out is null when no item has a source.
// Runs once when an object sets up its blended moves (the player's attacks, Clockwerk's flight).
void BuildCombinedBlendAnimation(Collider* owner, s32 stride, s32 count, u8* items, s32 sequenceCount, s32* pairOffsets, s32* pairCounts, RuntimeAnimation** out)
{
    s32 i;
    BlendItem* item;
    AnimationTrack* scratchTracks;
    // The first item with a source; its fields are the blend's own.
    for (i = 0; ; i++) {
        if (i >= count) {
            *out = 0;
            return;
        }
        item = (BlendItem*)(items + i * stride);
        if (item->src != 0) break;
    }
    Animation* firstSource = item->src;
    PushBackMemoryMark();
    // The blend record, its copy of the items and its key sequences.
    RuntimeAnimation* blend = (RuntimeAnimation*)CreateTypedRecord(CLASS_SKIP_ANIMATION_PLAYER, owner->world, owner, -1, -1);
    blend->desc->removeFromParent(blend);
    blend->itemCount = count;
    blend->itemStride = stride;
    blend->itemWeights = AllocateFrontMemory(count * stride);
    blend->sequenceCount = sequenceCount;
    blend->sequences = (BlendSequence*)AllocateFrontMemory(sequenceCount * sizeof(BlendSequence));
    for (s32 seq = 0; seq < sequenceCount; seq++) {
        BlendSequence* sequence = &blend->sequences[seq];
        sequence->stride = pairOffsets[seq];
        sequence->count = pairCounts[seq];
        sequence->pairs = (BlendTimeScale*)AllocateFrontMemory(sequence->count * sizeof(BlendTimeScale));
    }
    // A scratch table of combined tracks, room for every source's tracks.
    s32 totalTracks = 0;
    for (i = 0; i < count; i++) {
        item = (BlendItem*)(items + i * stride);
        if (item->src != 0) totalTracks += item->src->trackCount;
    }
    scratchTracks = (AnimationTrack*)AllocateZeroedBackMemory(totalTracks * sizeof(AnimationTrack));
    s32 usedTracks = 0;
    // Merge the sources' tracks by target: each target gets one combined curve of each kind
    // (position, rotation, weight, and each morph channel's weight) whose slot i is item i's
    // curve. A combined curve is closed only when every source's curve is.
    for (i = 0; i < count; i++) {
        item = (BlendItem*)(items + i * stride);
        if (item->src == 0) continue;
        for (s32 j = 0; j < item->src->trackCount; j++) {
            AnimationTrack* source = &item->src->tracks[j];
            if (source->pos == 0 && source->rot == 0 && source->weight == 0 && source->morph == 0) continue;
            // The combined track of the same target, or a new one. (A break with a test after
            // the loop, and an inline find-or-add helper, both change the loop's code.)
            AnimationTrack* combined;
            for (s32 m = 0; m < usedTracks; m++) {
                combined = &scratchTracks[m];
                if (source->target == combined->target) goto haveCombined;
            }
            combined = &scratchTracks[usedTracks++];
            combined->target = source->target;
        haveCombined:
            if (source->pos != 0) {
                if (combined->pos == 0) {
                    PositionCurveKind2* curve = (PositionCurveKind2*)CreatePositionCurve(CURVE_KIND_BLEND);
                    curve->cfg = (BlendConfig*)blend;
                    curve->seq = blend->sequences;
                    curve->targets = (PositionCurve**)AllocateZeroedFrontMemory(count * sizeof(PositionCurve*));
                    curve->closed = 1;
                    combined->pos = curve;
                }
                if (source->pos->closed == 0) combined->pos->closed = 0;
                ((PositionCurveKind2*)combined->pos)->targets[i] = source->pos;
            }
            if (source->rot != 0) {
                if (combined->rot == 0) {
                    RotationCurveKind2* curve = (RotationCurveKind2*)CreateRotationCurve(CURVE_KIND_BLEND);
                    curve->cfg = (BlendConfig*)blend;
                    curve->seq = blend->sequences;
                    curve->targets = (RotationCurve**)AllocateZeroedFrontMemory(count * sizeof(RotationCurve*));
                    curve->closed = 1;
                    combined->rot = curve;
                }
                if (source->rot->closed == 0) combined->rot->closed = 0;
                ((RotationCurveKind2*)combined->rot)->targets[i] = source->rot;
            }
            if (source->weight != 0) {
                if (combined->weight == 0) {
                    AngleBlendWeightCurve* curve = (AngleBlendWeightCurve*)CreateWeightCurve(WEIGHT_CURVE_KIND_ANGLE_BLEND);
                    curve->cfg = (BlendConfig*)blend;
                    curve->seq = blend->sequences;
                    curve->targets = (WeightCurve**)AllocateZeroedFrontMemory(count * sizeof(WeightCurve*));
                    combined->weight = curve;
                }
                ((AngleBlendWeightCurve*)combined->weight)->targets[i] = source->weight;
            }
            if (source->morph != 0) {
                if (combined->morph == 0) {
                    combined->morphCount = source->morphCount;
                    combined->morph = (WeightCurve**)AllocateZeroedFrontMemory(source->morphCount * sizeof(WeightCurve*));
                }
                for (s32 channel = 0; channel < source->morphCount; channel++) {
                    WeightCurve* sourceCurve = source->morph[channel];
                    if (sourceCurve != 0) {
                        WeightCurve* combinedCurve = combined->morph[channel];
                        if (combinedCurve == 0) {
                            ValueBlendWeightCurve* curve = (ValueBlendWeightCurve*)CreateWeightCurve(WEIGHT_CURVE_KIND_VALUE_BLEND);
                            curve->cfg = (BlendConfig*)blend;
                            curve->seq = blend->sequences;
                            curve->targets = (WeightCurve**)AllocateZeroedFrontMemory(count * sizeof(WeightCurve*));
                            curve->index = channel;
                            combined->morph[channel] = curve;
                            combinedCurve = curve;
                        }
                        ((AngleBlendWeightCurve*)combinedCurve)->targets[i] = sourceCurve;
                    }
                }
            }
        }
    }
    // Keep the combined tracks and take the first source's end mode, speed and event lists.
    blend->trackCount = usedTracks;
    blend->tracks = (AnimationTrack*)CopyToFrontMemory(usedTracks * sizeof(AnimationTrack), scratchTracks);
    blend->endMode = firstSource->endMode;
    blend->key = firstSource->key;
    blend->speedScale = firstSource->speedScale;
    blend->startCount = firstSource->startCount;
    blend->startList = firstSource->startList;
    blend->endCount = firstSource->endCount;
    blend->endList = firstSource->endList;
    if (sequenceCount == 0) {
        blend->timedCount = firstSource->timedCount;
        blend->timedList = firstSource->timedList;
        LoopOverMinCountNoOp(blend->timedCount, blend->timedList, firstSource->timedCount, firstSource->timedList);
    }
    *out = blend;
    PopBackMemoryMark();
}

// For each blend item that has a clip, reads the times of the markers in markers (markerCount of
// them) into the item's time pairs at pairOffset and sets each pair's length to the time to the
// next marker, wrapping round the end of the clip (adding its length) for the last one. Runs before
// BuildCombinedBlendAnimation, so that the blend's key sequences line the clips up by marker.
void ComputeWrappedDeltas(s32 stride, s32 count, u8* items, s32 pairOffset, s32 markerCount, s32* markers)
{
    s32 i;
    for (i = 0; i < count; i++) {
        BlendEntry* item = (BlendEntry*)(items + i * stride);
        if (item->sub == 0) {
            continue;
        }
        BlendTimeScale* pair = (BlendTimeScale*)((u8*)item + pairOffset);
        BlendTimeScale* firstPair = pair;
        s32 remaining;
        s32 pairBytes = markerCount * sizeof(BlendTimeScale);
        // Each marker's time in the item's clip. (Both loops are counted down inside a guard:
        // an indexed for loop and a counted-down for loop each change their code.)
        if (markerCount > 0) {
            s32* marker = markers;
            remaining = markerCount;
            do {
                remaining--;
                pair->a = GetAnimationMarkerTime((Animation*)item->sub, *marker);
                marker++;
                pair++;
            } while (remaining != 0);
        }
        // Each pair's length runs to the next marker's time, the last one's round the clip's end.
        pair = firstPair;
        BlendTimeScale* previous = (BlendTimeScale*)((u8*)pair + (pairBytes - sizeof(BlendTimeScale)));
        if (markerCount > 0) {
            remaining = markerCount;
            do {
                f32 gap = pair->a - previous->a;
                previous->b = gap;
                if (gap < 0.0f) {
                    previous->b = gap + item->sub->length;
                }
                previous = pair;
                remaining--;
                pair++;
            } while (remaining != 0);
        }
    }
}

// Works out the timing of a blend from its items' weights. Without time pairs, *out gets the sum
// of each weighted item's clip length. With pairCount pairs each pair's length is the weighted sum
// of the items' lengths for it, and the starts are chained from a phase that is the weighted
// average of the clips' own phases (each taken within half a cycle of the first); *out gets the
// total. SetBlendItemWeights runs it for each key sequence when the weights change.
void ComputeBlendedDuration(s32 stride, s32 count, void* items, s32 pairOffset, s32 pairCount, BlendTimeScale* pairs, void* out)
{
    BlendTimeScale* keys = pairs;
    f32* duration = (f32*)out;
    f32 total = 0.0f;
    s32 itemIndex;
    s32 keyIndex;
    BlendEntry* item;

    if (pairCount == 0) {
        if (duration == 0) {
            return;
        }
        for (itemIndex = 0; itemIndex < count; itemIndex++) {
            item = (BlendEntry*)((u8*)items + itemIndex * stride);
            if (item->weight != 0.0f) {
                total += item->sub->length * item->weight;
            }
        }
        *duration = total;
        return;
    }
    // Each key's length: the items' lengths for it, by weight.
    for (keyIndex = 0; keyIndex < pairCount; keyIndex++) {
        keys[keyIndex].b = 0.0f;
        for (itemIndex = 0; itemIndex < count; itemIndex++) {
            item = (BlendEntry*)((u8*)items + itemIndex * stride);
            if (item->sub != 0) {
                keys[keyIndex].b += ((BlendTimeScale*)((u8*)item + pairOffset))[keyIndex].b * item->weight;
            }
        }
        total += keys[keyIndex].b;
    }
    // The blend's phase (a fraction of a cycle): the weighted clips' phases at the first key
    // averaged, each taken within half a cycle of the first.
    f32 phase;
    f32 firstPhase;
    s32 isFirst = 1;
    for (itemIndex = 0; itemIndex < count; itemIndex++) {
        item = (BlendEntry*)((u8*)items + itemIndex * stride);
        if (item->weight != 0.0f) {
            BlendTimeScale* key = (BlendTimeScale*)((u8*)item + pairOffset);
            if (isFirst) {
                isFirst = 0;
                phase = key->a / item->sub->length;
                firstPhase = phase;
            } else {
                f32 phaseOffset = key->a / item->sub->length - firstPhase;
                if (phaseOffset <= -0.5f) {
                    phaseOffset += 1.0f;
                } else if (0.5f < phaseOffset) {
                    phaseOffset -= 1.0f;
                }
                phase += phaseOffset * item->weight;
            }
        }
    }
    // The keys' starts follow on from that phase, round the total.
    keys[0].a = WrapModulo(phase, 1.0f) * total;
    for (keyIndex = 1; keyIndex < pairCount; keyIndex++) {
        f32 start = keys[keyIndex - 1].a + keys[keyIndex - 1].b;
        keys[keyIndex].a = start;
        if (total <= start) {
            keys[keyIndex].a = start - total;
        }
    }
    if (duration != 0) {
        *duration = total;
    }
}

// Gives the index of the first range (start a, length b) that contains time on a cycle of the
// given period (and through out the offset of time into it), or count when none does; ranges with
// length 0 are skipped. The ranges are a blend's key pairs (a small tolerance lets a time at a
// range's very end still fall in it).
s32 FindCyclicRangeIndex(f32 time, f32 period, s32 count, BlendTimeScale* ranges, f32* out)
{
    s32 i;
    for (i = 0; i < count; ranges++, i++) {
        if (ranges->b != 0.0f) {
            f32 offset = time - ranges->a;
            if (offset < 0.0f) {
                offset += period;
            }
            if (offset < ranges->b + 0.0001f) {
                if (out != 0) {
                    *out = offset;
                }
                break;
            }
        }
    }
    return i;
}

LINKER_REMNANT(func_001399F0);

// Sets the weights of a blend animation's items (itemCount items stride bytes apart at items):
// copies them into the blend, recomputes its duration for each key sequence
// (ComputeBlendedDuration) and rescales the playing animation players' times so they stay at the
// same phase of the new duration. The blend's owner calls it each frame it changes the mix (the
// player's attack, Clockwerk's lean and look).
void SetBlendItemWeights(RuntimeAnimation* self, s32 stride, s32 itemCount, void* items)
{
    AnimationPlayer* player = *(AnimationPlayer**)self->players;
    s32 i;
    s32 count;
    BlendSequence* sequence;
    ListFrame frame; // unused: retail's frame has room for one (0x80 bytes, not 0x70)

    // The players' times as phases of the old duration, then back to times of the new one.
    while (player != 0) {
        player->time = player->time / self->length;
        player = player->animNext;
    }
    CopyMemory(self->itemWeights, items, itemCount * stride);
    count = self->sequenceCount;
    if (count == 0) {
        ComputeBlendedDuration(stride, itemCount, items, 0, 0, 0, &self->length);
    } else {
        for (i = 0; i < count; i++) {
            sequence = &self->sequences[i];
            ComputeBlendedDuration(stride, itemCount, items, sequence->stride, sequence->count, sequence->pairs, &self->length);
        }
    }
    for (player = *(AnimationPlayer**)self->players; player != 0; player = player->animNext) {
        player->time = player->time * self->length;
        SettleListedPoseSources(player);
    }
}

// Sets flag 1 of the sub-record of the blend's entry for this object, if it has one; the aim
// blend's set-up (object_gatherer.cpp) marks its flagged object's entry this way.
void SetBlendEntryRecordFlag(Animation* blend, void* object)
{
    BlendSourceEntry* entry = (BlendSourceEntry*)FindEntryByObjectId(blend, (BaseObject*)object);
    if (entry != 0 && entry->sub != 0) {
        entry->sub->flag = 1;
    }
}
