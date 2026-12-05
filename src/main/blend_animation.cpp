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
#include "functions/blend_animation.h"
#include "functions/heap.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/warp_menu.h"

// An item of a blend (count of them, stride bytes apart): its source animation at +4.
struct BlendItem { s32 f0; Animation* src; };

// Loops min(a, c) times doing nothing; probably what is left of a compiled-out loop.
void LoopOverMinCountNoOp(s32 a, const void* b, s32 c, const void* d)
{
    s32 i;
    for (i = 0; i < (a < c ? a : c); i++) {
    }
}

// Builds one blend animation (a record of class 0x84) from count items a stride apart, each holding
// a source animation: it makes the key table (nkeys sequences of keyA and keyB entries) and, for
// each track key of any source, a combined position, rotation and weight curve whose slot i is item
// i's curve, copying the first source's other fields. *out is null when no item has a source.
void BuildCombinedBlendAnimation(Collider* ctx, s32 stride, s32 count, u8* items, s32 nkeys, s32* keyA, s32* keyB, RuntimeAnimation** out)
{
    s32 i;
    BlendItem* item;
    AnimationTrack* buf;
    // The first item with a source; its fields are the blend's own.
    for (i = 0; ; i++) {
        if (i >= count) {
            *out = 0;
            return;
        }
        item = (BlendItem*)(items + i * stride);
        if (item->src != 0) break;
    }
    Animation* src = item->src;
    PushBackMemoryMark();
    // The blend record, its copy of the items and its key sequences.
    RuntimeAnimation* anim = (RuntimeAnimation*)CreateTypedRecord(0x84, ctx->world, ctx, -1, -1);
    anim->desc->removeFromParent(anim);
    anim->itemCount = count;
    anim->itemStride = stride;
    anim->itemWeights = AllocateFrontMemory(count * stride);
    anim->sequenceCount = nkeys;
    anim->sequences = (BlendSequence*)AllocateFrontMemory(nkeys * 12);
    for (s32 k = 0; k < nkeys; k++) {
        BlendSequence* key = &anim->sequences[k];
        key->stride = keyA[k];
        key->count = keyB[k];
        key->pairs = (BlendTimeScale*)AllocateFrontMemory(key->count << 3);
    }
    // A scratch table of combined tracks, room for every source's tracks.
    s32 total = 0;
    for (i = 0; i < count; i++) {
        item = (BlendItem*)(items + i * stride);
        if (item->src != 0) total += item->src->trackCount;
    }
    buf = (AnimationTrack*)AllocateZeroedBackMemory(total * 0x1C);
    s32 used = 0;
    // Merge the sources' tracks by target: each target gets one combined curve of each kind
    // (position, rotation, weight, and each morph channel's weight) whose slot i is item i's
    // curve. A combined curve is closed only when every source's curve is.
    for (i = 0; i < count; i++) {
        item = (BlendItem*)(items + i * stride);
        if (item->src == 0) continue;
        for (s32 j = 0; j < item->src->trackCount; j++) {
            AnimationTrack* g = &item->src->tracks[j];
            if (g->pos == 0 && g->rot == 0 && g->weight == 0 && g->morph == 0) continue;
            AnimationTrack* e;
            for (s32 m = 0; m < used; m++) {
                e = &buf[m];
                if (g->target == e->target) goto have;
            }
            e = &buf[used++];
            e->target = g->target;
        have:
            if (g->pos != 0) {
                if (e->pos == 0) {
                    PositionCurveKind2* t = (PositionCurveKind2*)CreatePositionCurve(2);
                    t->cfg = (BlendConfig*)anim;
                    t->seq = anim->sequences;
                    t->targets = (PositionCurve**)AllocateZeroedFrontMemory(count << 2);
                    t->closed = 1;
                    e->pos = t;
                }
                if (g->pos->closed == 0) e->pos->closed = 0;
                ((PositionCurveKind2*)e->pos)->targets[i] = g->pos;
            }
            if (g->rot != 0) {
                if (e->rot == 0) {
                    RotationCurveKind2* t = (RotationCurveKind2*)CreateRotationCurve(2);
                    t->cfg = (BlendConfig*)anim;
                    t->seq = anim->sequences;
                    t->targets = (RotationCurve**)AllocateZeroedFrontMemory(count << 2);
                    t->closed = 1;
                    e->rot = t;
                }
                if (g->rot->closed == 0) e->rot->closed = 0;
                ((RotationCurveKind2*)e->rot)->targets[i] = g->rot;
            }
            if (g->weight != 0) {
                if (e->weight == 0) {
                    AngleBlendWeightCurve* t = (AngleBlendWeightCurve*)CreateWeightCurve(3);
                    t->cfg = (BlendConfig*)anim;
                    t->seq = anim->sequences;
                    t->targets = (WeightCurve**)AllocateZeroedFrontMemory(count << 2);
                    e->weight = t;
                }
                ((AngleBlendWeightCurve*)e->weight)->targets[i] = g->weight;
            }
            if (g->morph != 0) {
                if (e->morph == 0) {
                    e->morphCount = g->morphCount;
                    e->morph = (WeightCurve**)AllocateZeroedFrontMemory(g->morphCount << 2);
                }
                for (s32 q = 0; q < g->morphCount; q++) {
                    WeightCurve* v = g->morph[q];
                    if (v != 0) {
                        WeightCurve* t = e->morph[q];
                        if (t == 0) {
                            ValueBlendWeightCurve* nt = (ValueBlendWeightCurve*)CreateWeightCurve(4);
                            nt->cfg = (BlendConfig*)anim;
                            nt->seq = anim->sequences;
                            nt->targets = (WeightCurve**)AllocateZeroedFrontMemory(count << 2);
                            nt->index = q;
                            e->morph[q] = nt;
                            t = nt;
                        }
                        ((AngleBlendWeightCurve*)t)->targets[i] = v;
                    }
                }
            }
        }
    }
    // Keep the combined tracks and take the first source's end mode, speed and event lists.
    anim->trackCount = used;
    anim->tracks = (AnimationTrack*)CopyToFrontMemory(used * 0x1C, buf);
    anim->endMode = src->endMode;
    anim->key = src->key;
    anim->speedScale = src->speedScale;
    anim->startCount = src->startCount;
    anim->startList = src->startList;
    anim->endCount = src->endCount;
    anim->endList = src->endList;
    if (nkeys == 0) {
        anim->timedCount = src->timedCount;
        anim->timedList = src->timedList;
        LoopOverMinCountNoOp(anim->timedCount, anim->timedList, src->timedCount, src->timedList);
    }
    *out = anim;
    PopBackMemoryMark();
}

// For each blend item that has a clip, reads the times of the markers in keys (keyCount of them) into
// the item's key pairs at off and sets each pair's length to the time to the next marker, wrapping
// round the end of the clip (adding its length) for the last one.
void ComputeWrappedDeltas(s32 stride, s32 count, u8* base, s32 off, s32 keyCount, s32* keys)
{
    s32 i;
    for (i = 0; i < count; i++) {
        BlendEntry* e = (BlendEntry*)(base + i * stride);
        if (e->sub == 0) {
            continue;
        }
        BlendTimeScale* cursor = (BlendTimeScale*)((u8*)e + off);
        BlendTimeScale* first = cursor;
        s32 n;
        s32 bytes = keyCount * 8;
        // Each marker's time in the item's clip.
        if (keyCount > 0) {
            s32* v = keys;
            n = keyCount;
            do {
                n--;
                cursor->a = GetAnimationMarkerTime((Animation*)e->sub, *v);
                v++;
                cursor++;
            } while (n != 0);
        }
        // Each pair's length runs to the next marker's time, the last one's round the clip's end.
        cursor = first;
        BlendTimeScale* prev = (BlendTimeScale*)((u8*)cursor + (bytes - 8));
        if (keyCount > 0) {
            n = keyCount;
            do {
                f32 d = cursor->a - prev->a;
                prev->b = d;
                if (d < 0.0f) {
                    prev->b = d + e->sub->length;
                }
                prev = cursor;
                n--;
                cursor++;
            } while (n != 0);
        }
    }
}

// Works out the timing of a blend from its items' weights. Without key pairs, *out gets the sum of
// each weighted item's clip length. With nKeys pairs each key's length is the weighted sum of the
// items' lengths, and the starts are chained from a phase that is the weighted average of the
// clips' own phases (wrapped about a half turn); *out gets the total.
void ComputeBlendedDuration(s32 stride, s32 count, void* items, s32 offset, s32 nKeys, BlendTimeScale* pairs, void* out)
{
    BlendTimeScale* keys = pairs;
    f32* duration = (f32*)out;
    f32 total = 0.0f;
    s32 j;
    s32 k;
    BlendEntry* item;

    if (nKeys == 0) {
        if (duration == 0) {
            return;
        }
        for (j = 0; j < count; j++) {
            item = (BlendEntry*)((u8*)items + j * stride);
            if (item->weight != 0.0f) {
                total += item->sub->length * item->weight;
            }
        }
        *duration = total;
        return;
    }
    // Each key's length: the items' lengths for it, by weight.
    for (k = 0; k < nKeys; k++) {
        keys[k].b = 0.0f;
        for (j = 0; j < count; j++) {
            item = (BlendEntry*)((u8*)items + j * stride);
            if (item->sub != 0) {
                keys[k].b += ((BlendTimeScale*)((u8*)item + offset))[k].b * item->weight;
            }
        }
        total += keys[k].b;
    }
    // The blend's phase: the weighted clips' phases at the first key averaged, each taken within
    // half a turn of the first.
    f32 sum;
    f32 ref;
    s32 first = 1;
    for (j = 0; j < count; j++) {
        item = (BlendEntry*)((u8*)items + j * stride);
        if (item->weight != 0.0f) {
            BlendTimeScale* key = (BlendTimeScale*)((u8*)item + offset);
            if (first) {
                first = 0;
                sum = key->a / item->sub->length;
                ref = sum;
            } else {
                f32 d = key->a / item->sub->length - ref;
                if (d <= -0.5f) {
                    d += 1.0f;
                } else if (0.5f < d) {
                    d -= 1.0f;
                }
                sum += d * item->weight;
            }
        }
    }
    // The keys' starts follow on from that phase, round the total.
    keys[0].a = WrapModulo(sum, 1.0f) * total;
    for (k = 1; k < nKeys; k++) {
        f32 s = keys[k - 1].a + keys[k - 1].b;
        keys[k].a = s;
        if (total <= s) {
            keys[k].a = s - total;
        }
    }
    if (duration != 0) {
        *duration = total;
    }
}

// Gives the index of the first range (start a, length b) that contains x on a cycle of the
// given period (and through out the offset of x into it), or count when none does; ranges with
// length 0 are skipped.
s32 FindCyclicRangeIndex(f32 x, f32 period, s32 count, BlendTimeScale* p, f32* out)
{
    s32 i;
    for (i = 0; i < count; p++, i++) {
        if (p->b != 0.0f) {
            f32 d = x - p->a;
            if (d < 0.0f) {
                d += period;
            }
            if (d < p->b + 0.0001f) {
                if (out != 0) {
                    *out = d;
                }
                break;
            }
        }
    }
    return i;
}

LINKER_REMNANT(func_001399F0);

// Sets the weights of a blend animation's items (itemCount items stride bytes apart at items): copies them into
// the blend, recomputes its duration for each key sequence (ComputeBlendedDuration) and rescales
// the playing animation players' times so they stay at the same phase of the new duration.
void SetBlendItemWeights(RuntimeAnimation* self, s32 stride, s32 itemCount, void* items)
{
    AnimationPlayer* node = *(AnimationPlayer**)self->players;
    s32 i;
    s32 count;
    BlendSequence* ent;
    ListFrame frame;

    // The players' times as phases of the old duration, then back to times of the new one.
    if (node != 0) {
        do {
            node->time = node->time / self->length;
            node = node->animNext;
        } while (node != 0);
    }
    CopyMemory(self->itemWeights, items, itemCount * stride);
    count = self->sequenceCount;
    if (count == 0) {
        ComputeBlendedDuration(stride, itemCount, items, 0, 0, 0, &self->length);
    } else {
        for (i = 0; i < count; i++) {
            ent = (BlendSequence*)((u8*)self->sequences + i * 12);
            ComputeBlendedDuration(stride, itemCount, items, ent->stride, ent->count, ent->pairs, &self->length);
        }
    }
    node = *(AnimationPlayer**)self->players;
    if (node != 0) {
        do {
            node->time = node->time * self->length;
            SettleListedPoseSources(node);
            node = node->animNext;
        } while (node != 0);
    }
}

// Sets flag 1 of the sub-record of the blend entry for this object id, if it has one.
void SetBlendEntryRecordFlag(Animation* blend, void* key)
{
    BlendSourceEntry* entry = (BlendSourceEntry*)FindEntryByObjectId(blend, (BaseObject*)key);
    if (entry) {
        if (entry->sub) {
            entry->sub->flag = 1;
        }
    }
}
