// SPDX-License-Identifier: CC0-1.0
// The combined blend animations, 0x138FF0 to 0x139B70 (no .rodata, .data or .bss of its own):
// LoopOverMinCountNoOp, BuildCombinedBlendAnimation and the duration, weight and range helpers
// it uses, and SetBlendRotationsComposed. Its edges follow the change of role: the world's contact
// pairs end before it (world_contacts.cpp) and the alpha state packets and particle systems
// begin after it (particle_system.cpp).
#include "common.h"
#include "asm_func.h"
#include "list_iter.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "particle_system.h"
#include "effect_spawner.h"
#include "world.h"
#include "explosive.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "particle_chunk.h"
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
#include "functions/math_helpers.h"

// An item of a blend (count of them, stride bytes apart; BlendEntry's layout): its weight, and
// its clip. The owner's item records carry more after these two words: the key ranges, at the
// offset each key sequence gives (FillBlendItemKeyRanges fills them from the clip's markers).
struct BlendItem { f32 weight; Animation* src; };

// The curve kinds a blend's combined tracks use: kind 2 position and rotation curves, and the
// two blended scalar curves (AngleBlendScalarCurve, ValueBlendScalarCurve).
#define CURVE_KIND_BLEND 2
#define SCALAR_CURVE_KIND_ANGLE_BLEND 3
#define SCALAR_CURVE_KIND_VALUE_BLEND 4

// Loops min(countA, countB) times doing nothing. BuildCombinedBlendAnimation calls it, when it has no
// sequences, with the combined blend's timed list and the first source's, which it has just made the same list.
void LoopOverMinCountNoOp(s32 countA, const void* listA, s32 countB, const void* listB)
{
    s32 i;
    for (i = 0; i < (countA < countB ? countA : countB); i++) {
    }
}

// Builds one blend animation (a record of class CLASS_BLEND_ANIMATION, the combined blend)
// from count items a stride apart, each holding a weight and a clip: it makes the key sequences
// (sequenceCount of them, each with rangeCounts[i] key ranges found at rangeOffsets[i] in each item)
// and, for each object any clip has a track for, one combined track whose position, rotation,
// chain-twist and morph curves are blend curves (kind 2 position and rotation curves, kind 3 and 4
// scalar curves) with slot i holding item i's curve, so the blend is evaluated per object at play
// time rather than baked. It copies the first clip's end mode, key, speed scale and start and end
// events (and its timed events when there are no key sequences). *out is null when no item has a
// clip. Runs once when an object sets up its blended moves (the player's attacks, Clockwerk's
// flight); the weights are then changed with SetBlendItemWeights.
void BuildCombinedBlendAnimation(Collider* owner, s32 stride, s32 count, u8* items, s32 sequenceCount, s32* rangeOffsets, s32* rangeCounts, BlendAnimation** out)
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
    BlendAnimation* blend = (BlendAnimation*)CreateTypedRecord(CLASS_BLEND_ANIMATION, owner->world, owner, -1, -1);
    blend->desc->removeFromParent(blend);
    blend->itemCount = count;
    blend->itemStride = stride;
    blend->itemWeights = (u8*)AllocateFrontMemory(count * stride);
    blend->sequenceCount = sequenceCount;
    blend->sequences = (BlendSequence*)AllocateFrontMemory(sequenceCount * sizeof(BlendSequence));
    for (s32 seq = 0; seq < sequenceCount; seq++) {
        BlendSequence* sequence = &blend->sequences[seq];
        sequence->rangeOffset = rangeOffsets[seq];
        sequence->rangeCount = rangeCounts[seq];
        sequence->ranges = (BlendKeyRange*)AllocateFrontMemory(sequence->rangeCount * sizeof(BlendKeyRange));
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
            if (source->pos == 0 && source->rot == 0 && source->chainTwist == 0 && source->morph == 0) continue;
            // The combined track of the same target, or a new one.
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
                    BlendedPositionCurve* curve = (BlendedPositionCurve*)CreatePositionCurve(CURVE_KIND_BLEND);
                    curve->blend = (BlendConfig*)blend;
                    curve->sequence = blend->sequences;
                    curve->targets = (PositionCurve**)AllocateZeroedFrontMemory(count * sizeof(PositionCurve*));
                    curve->closed = 1;
                    combined->pos = curve;
                }
                if (source->pos->closed == 0) combined->pos->closed = 0;
                ((BlendedPositionCurve*)combined->pos)->targets[i] = source->pos;
            }
            if (source->rot != 0) {
                if (combined->rot == 0) {
                    BlendedRotationCurve* curve = (BlendedRotationCurve*)CreateRotationCurve(CURVE_KIND_BLEND);
                    curve->blend = (BlendConfig*)blend;
                    curve->sequence = blend->sequences;
                    curve->targets = (RotationCurve**)AllocateZeroedFrontMemory(count * sizeof(RotationCurve*));
                    curve->closed = 1;
                    combined->rot = curve;
                }
                if (source->rot->closed == 0) combined->rot->closed = 0;
                ((BlendedRotationCurve*)combined->rot)->targets[i] = source->rot;
            }
            if (source->chainTwist != 0) {
                if (combined->chainTwist == 0) {
                    AngleBlendScalarCurve* curve = (AngleBlendScalarCurve*)CreateScalarCurve(SCALAR_CURVE_KIND_ANGLE_BLEND);
                    curve->blend = (BlendConfig*)blend;
                    curve->sequence = blend->sequences;
                    curve->targets = (ScalarCurve**)AllocateZeroedFrontMemory(count * sizeof(ScalarCurve*));
                    combined->chainTwist = curve;
                }
                ((AngleBlendScalarCurve*)combined->chainTwist)->targets[i] = source->chainTwist;
            }
            if (source->morph != 0) {
                if (combined->morph == 0) {
                    combined->morphCount = source->morphCount;
                    combined->morph = (ScalarCurve**)AllocateZeroedFrontMemory(source->morphCount * sizeof(ScalarCurve*));
                }
                for (s32 channel = 0; channel < source->morphCount; channel++) {
                    ScalarCurve* sourceCurve = source->morph[channel];
                    if (sourceCurve != 0) {
                        ScalarCurve* combinedCurve = combined->morph[channel];
                        if (combinedCurve == 0) {
                            ValueBlendScalarCurve* curve = (ValueBlendScalarCurve*)CreateScalarCurve(SCALAR_CURVE_KIND_VALUE_BLEND);
                            curve->blend = (BlendConfig*)blend;
                            curve->sequence = blend->sequences;
                            curve->targets = (ScalarCurve**)AllocateZeroedFrontMemory(count * sizeof(ScalarCurve*));
                            curve->index = channel;
                            combined->morph[channel] = curve;
                            combinedCurve = curve;
                        }
                        ((AngleBlendScalarCurve*)combinedCurve)->targets[i] = sourceCurve;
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
// them) into the item's key ranges at rangeOffset and sets each range's length to the time to the
// next marker, wrapping round the end of the clip (adding its length) for the last one. Runs before
// BuildCombinedBlendAnimation, so that the blend's key sequences line the clips up by marker.
void FillBlendItemKeyRanges(s32 stride, s32 count, u8* items, s32 rangeOffset, s32 markerCount, s32* markers)
{
    s32 i;
    for (i = 0; i < count; i++) {
        BlendEntry* item = (BlendEntry*)(items + i * stride);
        if (item->clip == 0) {
            continue;
        }
        BlendKeyRange* range = (BlendKeyRange*)((u8*)item + rangeOffset);
        BlendKeyRange* firstRange = range;
        s32 remaining;
        // Each marker's time in the item's clip.
        if (markerCount > 0) {
            s32* marker = markers;
            remaining = markerCount;
            do {
                remaining--;
                range->start = GetAnimationMarkerTime((Animation*)item->clip, *marker);
                marker++;
                range++;
            } while (remaining != 0);
        }
        // Each range's length runs to the next marker's time, the last one's round the clip's end.
        range = firstRange;
        BlendKeyRange* previous = range + (markerCount - 1);
        if (markerCount > 0) {
            remaining = markerCount;
            do {
                f32 gap = range->start - previous->start;
                previous->length = gap;
                if (gap < 0.0f) {
                    previous->length = gap + item->clip->length;
                }
                previous = range;
                remaining--;
                range++;
            } while (remaining != 0);
        }
    }
}

// Works out the timing of a blend from its items' weights. Without key ranges, *out gets the sum
// of each weighted item's clip length. With rangeCount ranges each range's length is the weighted sum
// of the items' lengths for it, and the starts are chained from a phase that is the weighted
// average of the clips' own phases (each taken within half a cycle of the first); *out gets the
// total. SetBlendItemWeights runs it for each key sequence when the weights change.
void ComputeBlendedDuration(s32 stride, s32 count, void* items, s32 rangeOffset, s32 rangeCount, BlendKeyRange* ranges, void* out)
{
    f32* duration = (f32*)out;
    f32 total = 0.0f;
    s32 itemIndex;
    s32 keyIndex;
    BlendEntry* item;

    if (rangeCount == 0) {
        if (duration == 0) {
            return;
        }
        for (itemIndex = 0; itemIndex < count; itemIndex++) {
            item = (BlendEntry*)((u8*)items + itemIndex * stride);
            if (item->weight != 0.0f) {
                total += item->clip->length * item->weight;
            }
        }
        *duration = total;
        return;
    }
    // Each key's length: the items' lengths for it, by weight.
    for (keyIndex = 0; keyIndex < rangeCount; keyIndex++) {
        ranges[keyIndex].length = 0.0f;
        for (itemIndex = 0; itemIndex < count; itemIndex++) {
            item = (BlendEntry*)((u8*)items + itemIndex * stride);
            if (item->clip != 0) {
                ranges[keyIndex].length += ((BlendKeyRange*)((u8*)item + rangeOffset))[keyIndex].length * item->weight;
            }
        }
        total += ranges[keyIndex].length;
    }
    // The blend's phase (a fraction of a cycle): the weighted clips' phases at the first key
    // averaged, each taken within half a cycle of the first.
    f32 phase;
    f32 firstPhase;
    s32 isFirst = 1;
    for (itemIndex = 0; itemIndex < count; itemIndex++) {
        item = (BlendEntry*)((u8*)items + itemIndex * stride);
        if (item->weight != 0.0f) {
            BlendKeyRange* key = (BlendKeyRange*)((u8*)item + rangeOffset);
            if (isFirst) {
                isFirst = 0;
                phase = key->start / item->clip->length;
                firstPhase = phase;
            } else {
                f32 phaseOffset = key->start / item->clip->length - firstPhase;
                if (phaseOffset <= -0.5f) {
                    phaseOffset += 1.0f;
                } else if (0.5f < phaseOffset) {
                    phaseOffset -= 1.0f;
                }
                phase += phaseOffset * item->weight;
            }
        }
    }
    // The ranges' starts follow on from that phase, round the total.
    ranges[0].start = WrapModulo(phase, 1.0f) * total;
    for (keyIndex = 1; keyIndex < rangeCount; keyIndex++) {
        f32 start = ranges[keyIndex - 1].start + ranges[keyIndex - 1].length;
        ranges[keyIndex].start = start;
        if (total <= start) {
            ranges[keyIndex].start = start - total;
        }
    }
    if (duration != 0) {
        *duration = total;
    }
}

// Gives the index of the first range (start, length) that contains time on a cycle of the
// given period (and through out the offset of time into it), or count when none does; ranges with
// length 0 are skipped. The ranges are a blend's key ranges (a small tolerance lets a time at a
// range's very end still fall in it).
s32 FindCyclicRangeIndex(f32 time, f32 period, s32 count, BlendKeyRange* ranges, f32* out)
{
    s32 i;
    for (i = 0; i < count; ranges++, i++) {
        if (ranges->length != 0.0f) {
            f32 offset = time - ranges->start;
            if (offset < 0.0f) {
                offset += period;
            }
            if (offset < ranges->length + 0.0001f) {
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
void SetBlendItemWeights(BlendAnimation* self, s32 stride, s32 itemCount, void* items)
{
    AnimationPlayer* player = (AnimationPlayer*)self->players.head;
    s32 i;
    BlendSequence* sequence;
    ListFrame frame;

    // The players' times as phases of the old duration, then back to times of the new one.
    while (player != 0) {
        player->time = player->time / self->length;
        player = player->animNext;
    }
    CopyMemory(self->itemWeights, items, itemCount * stride);
    s32 count = self->sequenceCount;
    if (count == 0) {
        ComputeBlendedDuration(stride, itemCount, items, 0, 0, 0, &self->length);
    } else {
        for (i = 0; i < count; i++) {
            sequence = &self->sequences[i];
            ComputeBlendedDuration(stride, itemCount, items, sequence->rangeOffset, sequence->rangeCount, sequence->ranges, &self->length);
        }
    }
    for (player = (AnimationPlayer*)self->players.head; player != 0; player = player->animNext) {
        player->time = player->time * self->length;
        SettleListedPoseSources(player);
    }
}

// Makes the blend's rotation curve for this object compose the items' rotations instead of
// averaging their Euler angles (BlendedRotationCurve::multiplyRotations, the rotation curve of the
// object's combined track), if the blend has a track with a rotation for it. StartAimBlendGrid
// (object_gatherer.cpp) does this for the object with id 0x36 under the grid's root object.
void SetBlendRotationsComposed(Animation* blend, void* object)
{
    BlendSourceEntry* entry = (BlendSourceEntry*)FindEntryByObjectId(blend, (BaseObject*)object);
    if (entry != 0 && entry->sub != 0) {
        entry->sub->flag = 1;
    }
}
