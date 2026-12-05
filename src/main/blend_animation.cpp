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

// A curve BuildCombinedBlendAnimation makes or reads, as the two layouts it has after the kind:
// a position or rotation curve (kind 2, the blend: PositionCurveKind2, RotationCurveKind2 in
// anim_curve.h), or a blend weight curve (kinds 3 and 4: AngleBlendWeightCurve,
// ValueBlendWeightCurve).
struct BlendCurveView {
    s32 vt;                 // 0x00
    s32 kind;               // 0x04
    union {
        struct {
            s32 closed;     // 0x08
            s32 cfg;        // 0x0C: the blend animation whose items it mixes
            s32 seq;        // 0x10: its key sequences
            s32 targets;    // 0x14: one curve for each item
        };
        struct {
            s32 weightCfg;  // 0x08: as cfg, for a weight curve
            s32 weightSeq;  // 0x0C
            s32 weightTargets; // 0x10
            s32 index;      // 0x14: kind 4's index among the source's weight curves
        };
    };
};
struct BlendTrack {
    s32 key; BlendCurveView* a; BlendCurveView* b; s32 fC; BlendCurveView* c; s32 n; BlendCurveView** d;
};
// The source animation (Animation, animation.h) whose tracks an item lends: the fields copied are
// Animation's endMode (0x44), its three event lists (0x54 to 0x68), key (0x78) and speedScale (0x7C).
struct BlendSourceAnim {
    u8 pad0[0x38]; s32 count; BlendTrack* grps; u8 pad40[4]; s32 endMode;
    u8 pad48[0x54 - 0x48]; s32 startCount; s32 startList; s32 timedCount; s32 timedList; s32 endCount; s32 endList;
    u8 pad6C[0x78 - 0x6C]; s32 key; f32 speedScale;
};
struct BlendItem { s32 f0; BlendSourceAnim* src; };
struct BlendAnimation;
typedef void (*BlendAnimationFn)(BlendAnimation*);
// The blend animation made, a RuntimeAnimation (0x84, animation.h): Animation's fields as in
// BlendSourceAnim, then its items and key sequences at 0xB0.
struct BlendAnimation {
    BlendAnimationFn* vtbl; u8 pad4[0x34]; s32 count; BlendTrack* grps; u8 pad40[4]; s32 endMode;
    u8 pad48[0x54 - 0x48]; s32 startCount; s32 startList; s32 timedCount; s32 timedList; s32 endCount; s32 endList;
    u8 pad6C[0x78 - 0x6C]; s32 key; f32 speedScale;
    u8 pad80[0xB0 - 0x80]; s32 stride; s32 nitems; void* data; s32 nkeys; BlendSequence* keys;
};

// Loops min(a, c) times doing nothing; probably what is left of a compiled-out loop.
void LoopOverMinCountNoOp(s32 a, s32 b, s32 c, s32 d)
{
    s32 i;
    for (i = 0; i < (a < c ? a : c); i++) {
    }
}

// Builds one blend animation (a record of class 0x84) from count items a stride apart, each holding
// a source animation: it makes the key table (nkeys sequences of keyA and keyB entries) and, for
// each track key of any source, a combined position, rotation and weight curve whose slot i is item
// i's curve, copying the first source's other fields. *out is null when no item has a source.
void BuildCombinedBlendAnimation(Collider* ctx, s32 stride, s32 count, u8* items, s32 nkeys, s32* keyA, s32* keyB, BlendAnimation** out)
{
    s32 i;
    BlendItem* item;
    BlendTrack* buf;
    // The first item with a source; its fields are the blend's own.
    for (i = 0; ; i++) {
        if (i >= count) {
            *out = 0;
            return;
        }
        item = (BlendItem*)(items + i * stride);
        if (item->src != 0) break;
    }
    BlendSourceAnim* src = item->src;
    PushBackMemoryMark();
    // The blend record, its copy of the items and its key sequences.
    BlendAnimation* anim = (BlendAnimation*)CreateTypedRecord(0x84, ctx->world, ctx, -1, -1);
    anim->vtbl[7](anim);
    anim->nitems = count;
    anim->stride = stride;
    anim->data = AllocateFrontMemory(count * stride);
    anim->nkeys = nkeys;
    anim->keys = (BlendSequence*)AllocateFrontMemory(nkeys * 12);
    for (s32 k = 0; k < nkeys; k++) {
        BlendSequence* key = &anim->keys[k];
        key->stride = keyA[k];
        key->count = keyB[k];
        key->pairs = (BlendTimeScale*)AllocateFrontMemory(key->count << 3);
    }
    // A scratch table of combined tracks, room for every source's tracks.
    s32 total = 0;
    for (i = 0; i < count; i++) {
        item = (BlendItem*)(items + i * stride);
        if (item->src != 0) total += item->src->count;
    }
    buf = (BlendTrack*)AllocateZeroedBackMemory(total * 0x1C);
    s32 used = 0;
    // Merge the sources' tracks by key: each track key gets one combined curve of each kind
    // (position, rotation, weight, and each indexed weight) whose slot i is item i's curve. A
    // combined curve is closed only when every source's curve is.
    for (i = 0; i < count; i++) {
        item = (BlendItem*)(items + i * stride);
        if (item->src == 0) continue;
        for (s32 j = 0; j < item->src->count; j++) {
            BlendTrack* g = &item->src->grps[j];
            if (g->a == 0 && g->b == 0 && g->c == 0 && g->d == 0) continue;
            BlendTrack* e;
            for (s32 m = 0; m < used; m++) {
                e = &buf[m];
                if (g->key == e->key) goto have;
            }
            e = &buf[used++];
            e->key = g->key;
        have:
            if (g->a != 0) {
                if (e->a == 0) {
                    BlendCurveView* t = (BlendCurveView*)CreatePositionCurve(2);
                    t->cfg = (s32)anim;
                    t->seq = (s32)anim->keys;
                    t->targets = (s32)AllocateZeroedFrontMemory(count << 2);
                    t->closed = 1;
                    e->a = t;
                }
                if (g->a->closed == 0) e->a->closed = 0;
                ((BlendCurveView**)e->a->targets)[i] = g->a;
            }
            if (g->b != 0) {
                if (e->b == 0) {
                    BlendCurveView* t = (BlendCurveView*)CreateRotationCurve(2);
                    t->cfg = (s32)anim;
                    t->seq = (s32)anim->keys;
                    t->targets = (s32)AllocateZeroedFrontMemory(count << 2);
                    t->closed = 1;
                    e->b = t;
                }
                if (g->b->closed == 0) e->b->closed = 0;
                ((BlendCurveView**)e->b->targets)[i] = g->b;
            }
            if (g->c != 0) {
                if (e->c == 0) {
                    BlendCurveView* t = (BlendCurveView*)CreateWeightCurve(3);
                    t->weightCfg = (s32)anim;
                    t->weightSeq = (s32)anim->keys;
                    t->weightTargets = (s32)AllocateZeroedFrontMemory(count << 2);
                    e->c = t;
                }
                ((BlendCurveView**)e->c->weightTargets)[i] = g->c;
            }
            if (g->d != 0) {
                if (e->d == 0) {
                    e->n = g->n;
                    e->d = (BlendCurveView**)AllocateZeroedFrontMemory(g->n << 2);
                }
                for (s32 q = 0; q < g->n; q++) {
                    BlendCurveView* v = g->d[q];
                    if (v != 0) {
                        BlendCurveView* t = e->d[q];
                        if (t == 0) {
                            BlendCurveView* nt = (BlendCurveView*)CreateWeightCurve(4);
                            nt->weightCfg = (s32)anim;
                            nt->weightSeq = (s32)anim->keys;
                            nt->weightTargets = (s32)AllocateZeroedFrontMemory(count << 2);
                            nt->index = q;
                            e->d[q] = nt;
                            t = nt;
                        }
                        ((BlendCurveView**)t->weightTargets)[i] = v;
                    }
                }
            }
        }
    }
    // Keep the combined tracks and take the first source's end mode, speed and event lists.
    anim->count = used;
    anim->grps = (BlendTrack*)CopyToFrontMemory(used * 0x1C, buf);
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
void SetBlendItemWeights(BlendAnimationView* self, s32 stride, s32 itemCount, void* items)
{
    AnimationPlayer* node = (AnimationPlayer*)self->playerList;
    s32 i;
    s32 count;
    BlendSequence* ent;
    ListFrame frame;

    // The players' times as phases of the old duration, then back to times of the new one.
    if (node != 0) {
        do {
            node->time = node->time / self->blendedDuration;
            node = node->animNext;
        } while (node != 0);
    }
    CopyMemory(self->itemWeights, items, itemCount * stride);
    count = self->sequenceCount;
    if (count == 0) {
        ComputeBlendedDuration(stride, itemCount, items, 0, 0, 0, &self->blendedDuration);
    } else {
        for (i = 0; i < count; i++) {
            ent = (BlendSequence*)((u8*)self->sequences + i * 12);
            ComputeBlendedDuration(stride, itemCount, items, ent->stride, ent->count, ent->pairs, &self->blendedDuration);
        }
    }
    node = (AnimationPlayer*)self->playerList;
    if (node != 0) {
        do {
            node->time = node->time * self->blendedDuration;
            SettleListedPoseSources(node);
            node = node->animNext;
        } while (node != 0);
    }
}

// Sets flag 1 of the sub-record of the blend entry for this object id, if it has one.
void SetBlendEntryRecordFlag(BlendAnimationView* blend, void* key)
{
    BlendSourceEntry* entry = (BlendSourceEntry*)FindEntryByObjectId(blend, (BaseObject*)key);
    if (entry) {
        if (entry->sub) {
            entry->sub->flag = 1;
        }
    }
}
