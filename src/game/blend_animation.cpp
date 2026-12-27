// SPDX-License-Identifier: CC0-1.0
// Blends of animations: one animation whose tracks mix those of several clips by weight, as it plays
// (the player's leans and attacks, Clockwerk's flight).
#include "common.h"
#include "object_finder.h"
#include "list_iter.h"
#include "animation.h"
#include "anim_curve.h"
#include "pose_source.h"
#include "collider.h"
#include "class_id.h"
#include "functions/heap.h"
#include "functions/object_loading.h"
#include "functions/anim_curve.h"
#include "functions/animation.h"
#include "functions/math_helpers.h"

// Walks two lists of events side by side, as far as the shorter one goes, and does nothing with them.
void WalkAnimationEventPairs(s32 countA, const AnimEvent* eventsA, s32 countB, const AnimEvent* eventsB)
{
    for (s32 i = 0; i < (countA < countB ? countA : countB); i++) {
    }
}

// Sets up a new blend curve: its blend, the blend's first sequence, and a target for each item, all null.
template <class Target, class Curve>
static inline void InitBlendCurve(Curve* curve, BlendAnimation* blend, s32 count)
{
    curve->blend = blend;
    curve->sequence = blend->sequences;
    curve->targets = (Target**)AllocateZeroedFrontMemory(count * sizeof(Target*));
}

// The four functions below add a clip's curve (or its morph curves) to the combined track of its object, as target
// number item of a blend curve. The first clip to have such a curve creates the blend curve. A combined position or
// rotation curve is closed only when all its targets are.
static inline void MergePositionCurve(BlendAnimation* blend, AnimationTrack* combined, AnimationTrack* source, s32 item,
                                      s32 count)
{
    if (!combined->pos) {
        BlendedPositionCurve* curve = (BlendedPositionCurve*)CreatePositionCurve(POSITION_CURVE_KIND_BLEND);
        InitBlendCurve<PositionCurve>(curve, blend, count);
        curve->closed = 1;
        combined->pos = curve;
    }
    if (!source->pos->closed) {
        combined->pos->closed = 0;
    }
    ((BlendedPositionCurve*)combined->pos)->targets[item] = source->pos;
}

static inline void MergeRotationCurve(BlendAnimation* blend, AnimationTrack* combined, AnimationTrack* source, s32 item,
                                      s32 count)
{
    if (!combined->rot) {
        BlendedRotationCurve* curve = (BlendedRotationCurve*)CreateRotationCurve(ROTATION_CURVE_KIND_BLEND);
        InitBlendCurve<RotationCurve>(curve, blend, count);
        curve->closed = 1;
        combined->rot = curve;
    }
    if (!source->rot->closed) {
        combined->rot->closed = 0;
    }
    ((BlendedRotationCurve*)combined->rot)->targets[item] = source->rot;
}

static inline void MergeChainTwistCurve(BlendAnimation* blend, AnimationTrack* combined, AnimationTrack* source, s32 item,
                                        s32 count)
{
    if (!combined->chainTwist) {
        AngleBlendScalarCurve* curve = (AngleBlendScalarCurve*)CreateScalarCurve(SCALAR_CURVE_KIND_ANGLE_BLEND);
        InitBlendCurve<ScalarCurve>(curve, blend, count);
        combined->chainTwist = curve;
    }
    ((AngleBlendScalarCurve*)combined->chainTwist)->targets[item] = source->chainTwist;
}

static inline void MergeMorphCurves(BlendAnimation* blend, AnimationTrack* combined, AnimationTrack* source, s32 item,
                                    s32 count)
{
    if (!combined->morphs) {
        combined->morphCount = source->morphCount;
        combined->morphs = (ScalarCurve**)AllocateZeroedFrontMemory(source->morphCount * sizeof(ScalarCurve*));
    }
    for (s32 channel = 0; channel < source->morphCount; channel++) {
        ScalarCurve* sourceCurve = source->morphs[channel];
        if (!sourceCurve) {
            continue;
        }
        ScalarCurve* combinedCurve = combined->morphs[channel];
        if (!combinedCurve) {
            WeightBlendScalarCurve* curve = (WeightBlendScalarCurve*)CreateScalarCurve(SCALAR_CURVE_KIND_WEIGHT_BLEND);
            InitBlendCurve<ScalarCurve>(curve, blend, count);
            curve->channel = channel;
            combined->morphs[channel] = curve;
            combinedCurve = curve;
        }
        ((WeightBlendScalarCurve*)combinedCurve)->targets[item] = sourceCurve;
    }
}

// Makes a blend of count items, each of which begins with a weight and a clip (BlendEntry): an animation with one track
// for every object that any of the clips moves, whose curves mix the clips' curves as it is played. The
// owner then sets the weights with SetBlendItemWeights. With sequences, the clips are kept in step by
// the markers whose ranges FillBlendItemKeyRanges put in the items: sequence i has rangeCounts[i] of them,
// at rangeOffsets[i] of each item. *out is null when no item has a clip.
void BuildCombinedBlendAnimation(Collider* owner, s32 stride, s32 count, void* items, s32 sequenceCount, s32* rangeOffsets,
                                 s32* rangeCounts, BlendAnimation** out)
{
    s32 i;
    BlendEntry* entry;
    AnimationTrack* scratchTracks;
    // The first clip gives the blend its end mode, speed and events.
    for (i = 0; ; i++) {
        if (i >= count) {
            *out = NULL;
            return;
        }
        entry = GetBlendEntry(items, stride, i);
        if (entry->clip) {
            break;
        }
    }
    Animation* firstClip = entry->clip;
    PushBackMemoryMark();
    BlendAnimation* blend = (BlendAnimation*)CreateObject(CLASS_BLEND_ANIMATION, owner->world, owner, OBJECT_ID_NONE,
                                                          SCRIPT_ENTRY_NONE);
    blend->desc->removeFromParent(blend);
    blend->itemCount = count;
    blend->itemStride = stride;
    blend->items = (u8*)AllocateFrontMemory(count * stride);
    blend->sequenceCount = sequenceCount;
    blend->sequences = (BlendSequence*)AllocateFrontMemory(sequenceCount * sizeof(BlendSequence));
    for (s32 seq = 0; seq < sequenceCount; seq++) {
        BlendSequence* sequence = &blend->sequences[seq];
        sequence->rangeOffset = rangeOffsets[seq];
        sequence->rangeCount = rangeCounts[seq];
        sequence->ranges = (BlendKeyRange*)AllocateFrontMemory(sequence->rangeCount * sizeof(BlendKeyRange));
    }
    // The combined tracks are at most as many as the clips' together.
    s32 totalTracks = 0;
    for (i = 0; i < count; i++) {
        entry = GetBlendEntry(items, stride, i);
        if (entry->clip) {
            totalTracks += entry->clip->trackCount;
        }
    }
    scratchTracks = (AnimationTrack*)AllocateZeroedBackMemory(totalTracks * sizeof(AnimationTrack));
    s32 usedTracks = 0;
    // Put each clip's curves in the combined tracks of their objects, as item i's target of a blend curve.
    for (i = 0; i < count; i++) {
        entry = GetBlendEntry(items, stride, i);
        if (!entry->clip) {
            continue;
        }
        for (s32 j = 0; j < entry->clip->trackCount; j++) {
            AnimationTrack* source = &entry->clip->tracks[j];
            if (!source->pos && !source->rot && !source->chainTwist && !source->morphs) {
                continue;
            }
            // The combined track of the same object; the first clip that moves it adds one.
            AnimationTrack* combined;
            for (s32 m = 0; m < usedTracks; m++) {
                combined = &scratchTracks[m];
                if (source->targetId == combined->targetId) {
                    goto haveCombined;
                }
            }
            combined = &scratchTracks[usedTracks++];
            combined->targetId = source->targetId;
        haveCombined:
            if (source->pos) {
                MergePositionCurve(blend, combined, source, i, count);
            }
            if (source->rot) {
                MergeRotationCurve(blend, combined, source, i, count);
            }
            if (source->chainTwist) {
                MergeChainTwistCurve(blend, combined, source, i, count);
            }
            if (source->morphs) {
                MergeMorphCurves(blend, combined, source, i, count);
            }
        }
    }
    blend->trackCount = usedTracks;
    blend->tracks = (AnimationTrack*)CopyToFrontMemory(usedTracks * sizeof(AnimationTrack), scratchTracks);
    blend->endMode = firstClip->endMode;
    blend->sortKey = firstClip->sortKey;
    blend->speedScale = firstClip->speedScale;
    blend->startEventCount = firstClip->startEventCount;
    blend->startEvents = firstClip->startEvents;
    blend->endEventCount = firstClip->endEventCount;
    blend->endEvents = firstClip->endEvents;
    // A blend with sequences has no timed events.
    if (sequenceCount == 0) {
        blend->timedEventCount = firstClip->timedEventCount;
        blend->timedEvents = firstClip->timedEvents;
        WalkAnimationEventPairs(blend->timedEventCount, blend->timedEvents, firstClip->timedEventCount, firstClip->timedEvents);
    }
    *out = blend;
    PopBackMemoryMark();
}

// Puts in each item, at rangeOffset, the ranges its clip has between the given markers, for a sequence
// of BuildCombinedBlendAnimation.
void FillBlendItemKeyRanges(s32 stride, s32 count, void* items, s32 rangeOffset, s32 markerCount, s32* markers)
{
    for (s32 i = 0; i < count; i++) {
        BlendEntry* entry = GetBlendEntry(items, stride, i);
        if (!entry->clip) {
            continue;
        }
        BlendKeyRange* ranges = GetEntryRanges(entry, rangeOffset);
        BlendKeyRange* range = ranges;
        s32 j;
        for (j = 0; j < markerCount; j++, range++) {
            range->start = GetAnimationMarkerTime(entry->clip, markers[j]);
        }
        // Each range runs to the next marker, the last one's round the clip's end to the first.
        range = ranges;
        BlendKeyRange* previous = &ranges[markerCount - 1];
        for (j = 0; j < markerCount; j++, range++) {
            previous->length = range->start - previous->start;
            if (previous->length < 0.0f) {
                previous->length += entry->clip->length;
            }
            previous = range;
        }
    }
}

// Works out how long a blend with these weights is, and for a sequence its ranges. Each length
// is the mean of the clips' by weight. So is the first range's start, as a fraction of the cycle, with each
// clip's taken within half a cycle of the first one's.
void ComputeBlendedDuration(s32 stride, s32 count, void* items, s32 rangeOffset, s32 rangeCount, BlendKeyRange* ranges,
                            f32* outDuration)
{
    f32 total = 0.0f;
    s32 itemIndex;
    s32 rangeIndex;
    BlendEntry* entry;

    // Without a sequence only the length is wanted.
    if (rangeCount == 0) {
        if (outDuration) {
            for (itemIndex = 0; itemIndex < count; itemIndex++) {
                entry = GetBlendEntry(items, stride, itemIndex);
                if (entry->weight != 0.0f) {
                    total += entry->clip->length * entry->weight;
                }
            }
            *outDuration = total;
        }
        return;
    }
    for (rangeIndex = 0; rangeIndex < rangeCount; rangeIndex++) {
        ranges[rangeIndex].length = 0.0f;
        for (itemIndex = 0; itemIndex < count; itemIndex++) {
            entry = GetBlendEntry(items, stride, itemIndex);
            if (entry->clip) {
                ranges[rangeIndex].length += GetEntryRanges(entry, rangeOffset)[rangeIndex].length * entry->weight;
            }
        }
        total += ranges[rangeIndex].length;
    }
    f32 phase;
    f32 firstPhase;
    s32 isFirst = 1;
    for (itemIndex = 0; itemIndex < count; itemIndex++) {
        entry = GetBlendEntry(items, stride, itemIndex);
        if (entry->weight != 0.0f) {
            BlendKeyRange* firstRange = GetEntryRanges(entry, rangeOffset);
            if (isFirst) {
                isFirst = 0;
                phase = firstRange->start / entry->clip->length;
                firstPhase = phase;
            } else {
                f32 phaseOffset = firstRange->start / entry->clip->length - firstPhase;
                if (phaseOffset <= -0.5f) {
                    phaseOffset += 1.0f;
                } else if (phaseOffset > 0.5f) {
                    phaseOffset -= 1.0f;
                }
                phase += phaseOffset * entry->weight;
            }
        }
    }
    ranges[0].start = WrapModulo(phase, 1.0f) * total;
    for (rangeIndex = 1; rangeIndex < rangeCount; rangeIndex++) {
        ranges[rangeIndex].start = ranges[rangeIndex - 1].start + ranges[rangeIndex - 1].length;
        if (total <= ranges[rangeIndex].start) {
            ranges[rangeIndex].start -= total;
        }
    }
    if (outDuration) {
        *outDuration = total;
    }
}

// Returns the index of the range that a time is in, of a cycle period seconds long, or count when it is in
// none. *outRangeTime receives the time into that range. The small tolerance covers rounding at a range's end.
s32 FindCyclicRangeIndex(f32 time, f32 period, s32 count, BlendKeyRange* ranges, f32* outRangeTime)
{
    s32 i;
    for (i = 0; i < count; i++) {
        if (ranges[i].length != 0.0f) {
            f32 offset = time - ranges[i].start;
            if (offset < 0.0f) {
                offset += period;
            }
            if (offset < ranges[i].length + 0.0001f) {
                if (outRangeTime) {
                    *outRangeTime = offset;
                }
                break;
            }
        }
    }
    return i;
}

// Sets a blend's weights: copies the owner's items, and works out the length again. A blend that is
// playing stays at the same fraction of its length.
void SetBlendItemWeights(BlendAnimation* self, s32 stride, s32 itemCount, void* items)
{
    AnimationPlayer* player;
    ListFrame frame;

    for (player = (AnimationPlayer*)self->players.head; player; player = player->animNext) {
        player->time /= self->length;
    }
    CopyMemory(self->items, items, itemCount * stride);
    s32 sequenceCount = self->sequenceCount;
    if (sequenceCount == 0) {
        ComputeBlendedDuration(stride, itemCount, items, 0, 0, NULL, &self->length);
    } else {
        for (s32 i = 0; i < sequenceCount; i++) {
            BlendSequence* sequence = &self->sequences[i];
            ComputeBlendedDuration(stride, itemCount, items, sequence->rangeOffset, sequence->rangeCount, sequence->ranges,
                                   &self->length);
        }
    }
    for (player = (AnimationPlayer*)self->players.head; player; player = player->animNext) {
        player->time *= self->length;
        UnsettleAnimationPlayerPoseSources(player);
    }
}

// Makes an object's combined rotation curve mix the clips' rotations instead of their Euler angles
// (BlendedRotationCurve::composeRotations).
void SetBlendRotationsComposed(BlendAnimation* blend, BaseObject* object)
{
    AnimationTrack* track = FindAnimationTrackForObject(blend, object);
    if (track && track->rot) {
        ((BlendedRotationCurve*)track->rot)->composeRotations = 1;
    }
}
