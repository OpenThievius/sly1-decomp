// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1F2758 to 0x1F59C4, built whole (config/us/files.tsv): it starts where
// warp_menu.cpp's _GLOBAL_$I$ ends and ends where the libraries begin (config/us/layout.tsv).
// Its .rodata is the two jump tables of its assembly at 0x24E840 and 0x24E860; it has no .data
// or .bss. Its .rodata range runs to 0x24E980, where src/lib/library_state.c's begins, and holds
// after the jump tables the character class table (0x24E878 to 0x24E979, from the disassembly),
// which could be this file's, library_state.c's or a library file's of its own. Its name is ours,
// after its first and largest family, the oscillator; the transform objects, arrival points,
// object sub-groups and contact trackers after it are smaller.
#include "transform_object.h"
#include "asm_functions.h"
#include "warp_page.h"
#include "oscillator.h"
#include "camera.h"
#include "game_clock.h"
#include "list_iter.h"
#include "screen_element.h"
#include "shapes.h"
#include "globals.h"
#include "game_progress.h"
#include "screen_fade.h"
#include "pad_record.h"
#include "object_link.h"
#include "contact_tracker.h"
#include "lookup_object.h"
#include "object_sub_group.h"
#include "switched_collider.h"
#include "animation.h"
#include "object_gatherer.h"
#include "asm_func.h"
#include "vu0.h"
#include "fpu.h"
#include "hit_target.h"
#include "value_range.h"
#include "common.h"
#include "hit_kind.h"
#include "player_state.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/command_channel.h"
#include "functions/commentary_best_time.h"
#include "functions/on_off_object.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/screen_element.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
struct PlacedObject;
struct World;

struct VectorList4;


// Types other files define, named by the parameters of their functions declared here.
struct TargetArcSource;
struct TargetHit;
struct NodeQuery;

struct NoiseOctave { f32 w; f32 x; f32 y; f32 z; };
struct NoiseBlend { f32 lo; f32 hi; f32 scale; s32 count; NoiseOctave items[1]; };

f32 SampleSmoothNoise(f32 a, f32 b, f32 c);
f32 ApplyBiasCurve(f32 a, f32 b);

struct VectorListItem { f32 a; f32 b; f32 c; f32 d; };
struct VectorList4 { u8 pad[0xC]; u32 count; VectorListItem items[4]; };

void* GetOscillatorCurrentEntry(Oscillator* obj, s32 value, s32 flag);

// The scale (the reciprocal of the period) of an oscillator entry.
struct OscillatorEntryScale { u8 pad[0x64]; f32 scale; };

void* GetOscillatorEntryForPeriod(Oscillator* self, s32 mode);


void* GetOscillatorEntryForPeriod(Oscillator* self, s32 mode);

void* GetOscillatorEntryForVectors(void* self, s32 mode);
void AppendVector4ToBuffer(VectorList4* buf, f32 x, f32 y, f32 z, f32 w);

void* GetOscillatorEntryForVectors(void* self, s32 mode);
void AppendVector4ToBuffer(VectorList4* buf, f32 x, f32 y, f32 z, f32 w);

struct BufferedStream;
void ReadPropertyRecords(void* a, void* b);

void ReparentObject(BaseObject* self, BaseObject* parent);



void InitObject(void* self);

struct OwnedNode { u8 pad0[0xC]; void* owner0C; u8 pad1[0x84 - 0x10]; OwnedNode* next84; };
struct OwnerSlot { s32 link; u8 pad0[0x3C]; };
struct SlotPointers { u8 pad0[4]; void* listA[4]; void* listB[1]; };
struct AttachmentElement { u8 pad0[0x20]; SlotPointers* sub20; u8 pad1[0x2C]; };
struct NodeAttachment { u8 pad0[0x54]; OwnedNode* node54; s32 count58; AttachmentElement* elems5C; };
struct NodeOwner { u8 pad0[0x3C]; s32 count3C; u8 pad1[0x6E0 - 0x40]; OwnerSlot items6E0[4]; OwnerSlot items7E0[1]; u8 pad2[0x8E0 - 0x820]; OwnedNode* head8E0; };


void ReadPropertyRecords(void* a, void* b);
void* AllocateFrontMemory(int size);
void* CreateTypedRecord(s32 index, void* a1, BaseObject* a2, s32 a3, s32 a4);
struct BufferedStream;


void StartObject(BaseObject* self);
void ResolveAndStartObject(BaseObject* self);

void* GetOscillatorCurrentEntry(Oscillator* obj, s32 value, s32 flag);


struct OscillatorAxisEntry {
    s32 kind;
    s32 frame;
    u8 pad8[0x8];
    Quad16 q10;
    u8 pad20[0x40];
    s32 row;
};

void InitObject(BaseObject* self);

// NEAR: the two counter increments (0x38 and 0x6D0) are computed in the reverse
// order of retail (addiu v0 before addiu v1); no statement order tried changed it.

struct OscillatorPlaneEntry {
    s32 a;
    u8 pad0[0x0C];
    Quad16 q10;
    Quad16 q20;
    u8 pad1[0x08];
    f32 secondBlendScale;
    u8 pad2[0x4C];
    f32 firstBlendScale;
};

void CopyObjectData(BaseObject* self, BaseObject* src);
BaseObject* CreateObjectCopy(BaseObject* self, World* world, BaseObject* parent);

extern f32 g_gameTime;

f32 HashToUnitFloat(s32 i);



#include "min_of.h"

extern s32 (*g_warpCursorTables[6])[4];



#include "common.h"
struct LevelInfo;
struct HitRequest;
struct ScaledTransform;
struct Mat3;
struct Vec4;


struct ContactTrackerRecord;
void PrepareTrackedNodeHit(ContactTrackerRecord* self, void* a1, HitRequest* out);
struct TimedValue { u8 pad[0x98]; s32 state; f32 value; };





struct ZoneTargetEntry;
void FillTrackedNodes(ContactTrackerRecord* self);



HoldingMember* FindArrivalPoint(s32 id, s32 parent);
void PlaceAtArrivalPoint(TransformSet* self);

// NEAR: only the vtbl[19] load differs: retail loads it into $v1 (lw v1,76(v1)), we use $v0 for the test and the call.



extern f32 g_gameTime;

s32 GetLevelIdByKey(LevelInfo* key);
s32 GetLevelRecordFlags(s32 a0);









void TriggerScriptEvent(BaseObject* self, s32 idx, s32 flag, void* out);

void CopyMemory(void* dst, void* src, u32 size);

extern u8 g_hideoutLevelKey[];

// What StartLevelFade (func_001F0428) fades: the entry LookupLevelInfo gives for a level.
struct LevelFadeEntry { s32 unused; };
LevelFadeEntry* LookupLevelInfo(s32 k);
void StartObjectSubGroupFinish(ObjectSubGroup* self);

struct TrackedTargetChoice {
    u8 pad00[0x0C];
    s32 cnt;            // 0x0C
    u8 pad10[0x84];
    s32 s94;            // 0x94
    BaseObject* bestTarget; // 0x98: the best candidate ChooseBestTargetCandidate finds
};
struct TargetLaunchFrame {
    s32 a[4];           // 0x00
    u8 pad10[0x10];
    s32 b[4];           // 0x20
    s32 c[4];           // 0x30
    u8 pad40[0x20];
    f32 distance;       // 0x60: the distance of the best target candidate
};


void ChooseBestTargetCandidate(Player* self, s32 n, BaseObject** items, TargetHit* out, f32* outf);
void ComputeTargetArc(Player* self, TargetArcSource* src, f32 dt, Vec4* vel, Vec4* pos, Vec4* acc);
void BuildAxisAngleMatrix(const Vec4* v, f32 angle, Mat3* out);
void SetPlayerState(Player* self, s32 a, s32 b);
void TossPlayerAtTarget(Player* self, TargetHit* s2, f32 f);

struct BufferedStream;
void ReadPropertyRecords(void* a, void* b);
void* AllocateFrontMemory(s32 size);
void* CreateTypedRecord(s32 index, void* a1, BaseObject* a2, s32 a3, s32 a4);


struct NextListed {
    static BaseObject* Of(ListFrame* it)
    {
        BaseObject* obj = *(BaseObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};


void AddTrackedNode(ContactTrackerRecord* self, BaseObject* n);


s32 IsObjectDescendantOf(BaseObject* node, BaseObject* target);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
PlacedObject* FindNodeForQuery(NodeQuery* q, s32 n, PlacedObject** list);

struct GathererQuery {
    ContactTracker* self;
    ObjectGatherer* obj;
    u8 pad[0x18];
    Vec4 q20;
    Vec4 q30;
};

struct AddGathererContact {
    static void Of(ContactTracker* self, ObjectGatherer* p, Vec4* a, Vec4* b)
    {
        s32 c = self->count;
        if ((u32)c < 10) {
            if (p->state != 3) {
                HeldContact* s = &self->slots[c];
                self->count = c + 1;
                s->obj = (Collider*)p;
                s->point = *a;
                s->normal = *b;
            }
        }
    }
};



s32 GetLevelIdByKey(LevelInfo* key);
void SetObjectSubGroupState(ObjectSubGroup* self, s32 state);
void BeginLevelExit(s32 flag, s32 fadeStyle);
void TriggerScriptEvent(BaseObject* self, s32 idx, s32 flag, void* out);

// Initialiser of the oscillator: no pending id, no entry current and no last time.
void InitOscillator(Oscillator* self)
{
    InitObject(self);
    self->pendingId = -1;
    self->lastTime = -1.0f;
    self->currentEntry = -1;
}

// Links a node into the owner's node list and points each element's slot pointers (two lists) at
// the owner's matching item arrays.
void AttachNodeToOwner(NodeOwner* self, void* unused, NodeAttachment* ctx)
{
    OwnedNode* node = ctx->node54;
    node->next84 = self->head8E0;
    self->head8E0 = node;
    node->owner0C = self;
    for (s32 i = 0; i < ctx->count58; i++) {
        AttachmentElement* elem = ctx->elems5C + i;
        SlotPointers* sub = elem->sub20;
        for (s32 j = 0; j < self->count3C; j++) {
            if (sub->listA[j]) {
                *(void**)sub->listA[j] = &self->items6E0[j];
            }
            if (sub->listB[j]) {
                *(void**)sub->listB[j] = &self->items7E0[j];
            }
        }
    }
}

// A part an oscillator moves (the list at +0x8E0, AttachNodeToOwner): the object, its mesh, how
// the vertices' weights are taken (f20: -1 all 1, 0 to 3 the distance from the part's frame with
// an axis left out, 4 to 6 one axis), the distances between which the weight goes from f30 to f28
// (f2C and f24), and the frame (m40).
struct OscPart {
    PlacedObject* obj;      // 0x00
    struct OscMesh* mesh;   // 0x04
    u8 pad08[0x20 - 0x08];
    s32 mode;               // 0x20
    f32 endDistance;        // 0x24: the distance at which the vertex weight is endWeight
    f32 endWeight;          // 0x28: the weight at endDistance
    f32 startDistance;      // 0x2C: the distance at which the vertex weight is startWeight
    f32 startWeight;        // 0x30: the weight at startDistance
    u8 pad34[0x40 - 0x34];
    Vec4 m40[4];           // 0x40
    u8 pad80[0x84 - 0x80];
    OscPart* next;          // 0x84
};
// A block of a mesh's vertices: the range of the vertex data and its stride (u16s).
struct OscVertexRange { u16 start; u16 end; u8 pad04[0x10 - 0x04]; u16 stride; };
// The vertex data and, for each oscillator entry's output, a pointer to the four floats a vertex.
// A vertex's output: four floats, the entries' cosine and sine weights at their index.
struct OscOut { f32 f[4]; };
struct OscVertexData { Vec4* verts; u8 pad04[0x24 - 0x04]; OscOut* outs[1]; };
struct OscBlock { u8 pad00[0x1C]; OscVertexRange* range; OscVertexData* data; u8 pad24[0x50 - 0x24]; };
struct OscMesh { u8 pad00[0x58]; s32 blockCount; OscBlock* blocks; u8 pad60[0x68 - 0x60]; void* matrix; };
// An oscillator entry as func_001F2840 reads it (0xD0 bytes from +0x50).
struct OscEntry { s32 mode; s32 out; u8 pad08[0x10 - 0x08]; Vec4 axis; u8 pad20[0x60 - 0x20]; s32 index; f32 rate; u8 pad68[0xD0 - 0x68]; };
struct Mat4R { Vec4 r[4]; };

static inline f32 MinA(f32 a, f32 b) { return a <? b; }
static inline f32 MinB(f32 a, f32 b) { return b <? a; }
static inline f32 MaxA(f32 a, f32 b) { return a >? b; }
static inline f32 MaxB(f32 a, f32 b) { return b >? a; }
void InitIdentityMatrix(Mat4* self);
s32 InvertMatrix4x4(void* a0, void* a1);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
void BuildMatrixFromRotationAndTranslation(const Vec4* pos, const Mat3* rot, Mat4A* out);

// Rebuilds the oscillator's per-vertex tables after its parts or entries changed (framesDirty):
// each vertex of a part's mesh blocks gets a weight (1, or a ramp of its distance along the
// part's axis), and each entry stores its weighted phase terms (cos and sin) or weighted offset
// from a pivot for EvaluateOscillator.
void RefreshOscillatorFrames(Oscillator* self)
{
    for (OscPart* part = (OscPart*)self->partList; part != 0; part = part->next) {
        PlacedObject* obj = part->obj;
        OscMesh* mesh = part->mesh;
        Mat4R m;
        TimePolynomial poly;
        ValueRange range;
        u128 dir;
        if (part->mode == -1) {
            InitIdentityMatrix((Mat4*)&m);
            dir = Vu0::Q(g_zeroVector);
        } else {
            m = *(Mat4R*)part->m40;
            range.lo = MinB(part->endWeight, part->startWeight);
            range.hi = MaxB(part->endWeight, part->startWeight);
            poly.y = (part->endWeight - part->startWeight) / (part->endDistance - part->startDistance);
            poly.x = part->endWeight - poly.y * part->endDistance;
            poly.z = 0.0f;
            switch (part->mode) {
            case 4:
                dir = Vu0::MulX(Vu0::Q(g_unitXVector), Vu0::Scalar((part->endDistance + part->startDistance) * 0.5f));
                break;
            case 5:
                dir = Vu0::MulX(Vu0::Q(g_unitYVector), Vu0::Scalar((part->endDistance + part->startDistance) * 0.5f));
                break;
            case 6:
                dir = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar((part->endDistance + part->startDistance) * 0.5f));
                break;
            default:
                dir = Vu0::Q(g_zeroVector);
                break;
            }
            Mat4R inv;
            InvertMatrix4x4(&m, &inv);
            dir = Vu0::TransformRows(Vu0::Q(inv.r[0]), Vu0::Q(inv.r[1]), Vu0::Q(inv.r[2]), Vu0::Q(inv.r[3]), dir, 1.0f);
            if (mesh->matrix != 0) {
                *(Mat4A*)&m = MultiplyMatrices(*(Mat4A*)part->m40, *(Mat4A*)mesh->matrix);
            }
        }
        for (s32 i = 0; i < mesh->blockCount; i++) {
            OscBlock* block = &mesh->blocks[i];
            OscVertexData* data = block->data;
            OscVertexRange* r = block->range;
            Vec4 verts[0x100];
            f32 weights[0x100];
            s32 n = (r->end - r->start) / r->stride;
            Vec4* end = verts + n;
            CopyMemory(verts, data->verts, n * sizeof(Vec4));
            Vec4* v;
            f32* w = weights;
            for (v = verts; v < end; v++, w++) {
                Vec4 p;
                f32 weight;
                f32 d;
                Vu0::Q(p) = Vu0::Transform(m, Vu0::Q(*v), 1.0f);
                switch (part->mode) {
                case -1:
                default:
                    weight = 1.0f;
                    break;
                case 0:
                    d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(p)));
                    goto curve;
                case 1:
                    p.z = 0.0f;
                    d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(p)));
                    goto curve;
                case 2:
                    p.y = 0.0f;
                    d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(p)));
                    goto curve;
                case 3:
                    p.x = 0.0f;
                    d = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(p)));
                    goto curve;
                case 4:
                    d = p.x;
                    goto curve;
                case 5:
                    d = p.y;
                    goto curve;
                case 6:
                    d = p.z;
                curve:
                    weight = range.Clamp(poly.Eval(d));
                    break;
                }
                *w = weight;
            }
            Mat4R mat;
            BuildMatrixFromRotationAndTranslation(&obj->v140, &obj->m110, (Mat4A*)&mat);
            if (mesh->matrix != 0) {
                *(Mat4A*)&mat = MultiplyMatrices(*(Mat4A*)&mat, *(Mat4A*)mesh->matrix);
            }
            u128 pivot = Vu0::Add(Vu0::Q(obj->v140), Vu0::RotateUntied(obj->m110, dir));
            for (s32 j = 0; j < self->entryCount; j++) {
                OscEntry* ent = &((OscEntry*)self->entries)[j];
                OscOut* out = data->outs[ent->out];
                w = weights;
                for (v = verts; v < end; v++, out++, w++) {
                    u128 q = Vu0::TransformRows(Vu0::Q(mat.r[0]), Vu0::Q(mat.r[1]), Vu0::Q(mat.r[2]), Vu0::Q(mat.r[3]), Vu0::Q(*v), 1.0f);
                    u128 qc = Vu0::Copy(q);
                    switch (ent->mode) {
                    case 0: {
                        f32 sn, cs;
                        s32 k;
                        Vu0::Vec qv; qv.q = qc;
                        f32 a = Vu0::ToFloatMoved(Vu0::Dot(qv, Vu0::Vec::Of(ent->axis))) * (ent->rate * 6.2831855f);
                        k = ent->index;
                        ComputeSinCos(a, &sn, &cs);
                        out->f[k++] = cs * *w;
                        out->f[k] = sn * *w;
                        break;
                    }
                    case 1: {
                        Vec4 d;
                        Vu0::Vec qv, pv; qv.q = q; pv.q = pivot;
                        Vu0::Q(d) = Vu0::Sub(qv, pv).q;
                        out->f[0] = *w * d.x;
                        out->f[1] = *w * d.y;
                        out->f[2] = *w * d.z;
                        out->f[3] = 1.0f;
                        break;
                    }
                    }
                }
            }
        }
    }
    self->framesDirty = 0;
}

struct OscillatorSweepEntry {
    s32 kind;               // 0x00: 0 for an axis entry
    u8 pad04[0x10 - 0x04];
    Vec4 v10;              // 0x10: the axis
    Vec4 v20;              // 0x20
    u8 pad30[0x40 - 0x30];
    Vec4 v40;              // 0x40
    u8 pad50[0x64 - 0x50];
    f32 scale;              // 0x64
    f32 frequency;          // 0x68: how fast the phase advances with the game clock
    f32 phaseOffset;        // 0x6C: the phase added to the clock term
    u8 pad70[0xD0 - 0x70];
};


// A weight already in a VU0 register, stored to a slot of its own as Scalar's is.
static inline Vu0::Vec WeightOf(u128 w)
{
    Vu0::Slot t;
    Vu0::Q(t) = w;
    Vu0::Vec r;
    r.q = Vu0::Q(t);
    return r;
}

// Gives where the oscillator's wave entries (kind 0) move a point at the current game time: outA
// gets the moved point, outB the matching second vector (the derivative), and outDeltas the
// displaced copies of three offset vectors relative to it. Entries whose period is shorter than
// time are skipped.
void ComputeOscillatorDisplacement(Oscillator* self, f32 time, Vec4* in, Vec4* deltas, Vec4* outA, Vec4* outDeltas, Vec4* outB)
{
    Vu0::Vec pos = Vu0::Vec::Of(*in);
    Vu0::Vec other = Vu0::Vec::Of(g_zeroVector);
    Vu0::Vec base = pos;
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorSweepEntry* e = (OscillatorSweepEntry*)self->entries + i;
        if (e->kind != 0) {
            continue;
        }
        f32 period = e->scale == 0.0f ? 0.0f : 1.0f / e->scale;
        f32 scale = e->scale;
        if (period < time) {
            continue;
        }
        f32 phase = Vu0::ToFloatMoved(Vu0::Dot(base, Vu0::Vec::Of(e->v10))) * scale + g_gameClock.time * e->frequency + e->phaseOffset;
        f32 sn, cs;
        ComputeSinCos(phase * 6.2831855f, &sn, &cs);
        u128 c = Vu0::FromFloatAt(cs);
        pos = Vu0::MulAddX2(pos, Vu0::Vec::Of(e->v20), WeightOf(c), Vu0::Vec::Of(e->v40), Vu0::Vec::Scalar(sn));
        if (outB != 0) {
            other = Vu0::MulAddX2(other, Vu0::Vec::Of(e->v20), Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(e->v40), WeightOf(c));
        }
    }
    if (outA != 0) {
        Vu0::Q(*outA) = pos.q;
    }
    if (outB != 0) {
        Vu0::Q(*outB) = other.q;
    }
    if (deltas != 0 && outDeltas != 0) {
        for (s32 k = 0; k < 3; k++) {
            Vec4 t;
            Vu0::Set(t, Vu0::Add(Vu0::Q(*in), Vu0::Q(deltas[k])));
            ComputeOscillatorDisplacement(self, time, &t, 0, &t, 0, 0);
            Vu0::Q(outDeltas[k]) = Vu0::Sub(Vu0::Q(t), pos.q);
        }
    }
}

// The kind-0 (sine) entries' amplitudes, per axis: a noise blend (kind 1) adds no fixed bound.
void ComputeOscillatorMaxDisplacement(Oscillator* self, Vec4* out)
{
    Vec4 sum;
    Vec4 span;
    sum = g_zeroVector;
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorSweepEntry* e = (OscillatorSweepEntry*)self->entries + i;
        switch (e->kind) {
        case 0: {
            f32* d = &span.x;
            f32* a = &e->v20.x;
            f32* b = &e->v40.x;
            for (s32 k = 0; k < 3; k++) {
                d[k] = Fpu::Sqrt(a[k] * a[k] + b[k] * b[k]);
            }
            Vu0::Q(sum) = Vu0::Add(Vu0::Q(sum), Vu0::Q(span));
            break;
        }
        case 1:
            break;
        }
    }
    *out = sum;
}

// A pseudo-random float in [0, 1) from an integer, by a fixed integer hash.
f32 HashToUnitFloat(s32 a0)
{
    s32 n = a0;
    n ^= n << 13;
    n = n * (n * n * 0x3D73 + 0xC0AE5) + 0x5208DD0D & 0x7FFFFFFF;
    return (f32)n * 4.656612873077393e-10f;
}

// One-dimensional smooth noise of the game time: hashes the integers on each side of t = 2x *
// time + y and blends them with a smoothstep; z (0 to 1) scales the amplitude, alternating which
// of the two neighbours is damped.
f32 SampleSmoothNoise(f32 x, f32 y, f32 z)
{
    f32 t = (x + x) * g_gameTime + y;
    s32 i = (s32)t;
    f32 a = HashToUnitFloat(i);
    f32 b = HashToUnitFloat(i + 1);
    if (i & 1) {
        a = a * z;
        b = z * (b - 1.0f) + 1.0f;
    } else {
        b = b * z;
        a = z * (a - 1.0f) + 1.0f;
    }
    f32 u = t - (f32)i;
    u = (u * u) * (3.0f - (u + u));
    return a + u * (b - a);
}

// Bends a 0..1 value by a bias curve: value / (1 + (1/b - 2) * (1 - value)), which maps 0 to 0
// and 1 to 1, and 0.5 to b.
f32 ApplyBiasCurve(f32 value, f32 denominator)
{
    return value / (1.0f + (1.0f / denominator - 2.0f) * (1.0f - value));
}

// A weighted blend of smooth-noise samples (one per octave record), shaped by the bias curve and
// mapped into the object's lo..hi range.
f32 EvaluateNoiseBlend(NoiseBlend* obj)
{
    f32 num = 0.0f;
    f32 den = 0.0f;
    for (s32 i = 0; i < obj->count; i++) {
        NoiseOctave* e = &obj->items[i];
        f32 r = SampleSmoothNoise(e->x, e->y, e->z);
        num += e->w * r;
        den += e->w;
    }
    f32 t = ApplyBiasCurve(num / den, obj->scale);
    return obj->lo + t * (obj->hi - obj->lo);
}

// An entry of the oscillator (0xD0 bytes at +0x50): a sine (kind 0) turns the frame rows it owns
// by the sine and cosine of the clock times f68 plus f6C; a noise blend (kind 1) sets its frame
// to an axis-angle matrix of two noise values, less the identity.
struct OscillatorEntry {
    s32 kind;               // 0x00: 0 a sine, 1 a noise blend
    s32 frame;              // 0x04: the frames it writes (Oscillator's framesA and framesB)
    u8 pad08[0x10 - 0x08];
    Vec4 v10;              // 0x10: kind 1: the axis turned by the first matrix
    Vec4 v20;              // 0x20: kind 1: the first matrix's axis
    Vec4 v30;              // 0x30: kind 1: a NoiseBlend (the second angle)
    Vec4 v40;              // 0x40
    Vec4 v50;              // 0x50
    s32 row;                // 0x60: kind 0: the first of the two rows it writes
    f32 scale;              // 0x64
    f32 frequency;          // 0x68: how fast the phase advances with the game clock
    f32 phaseOffset;        // 0x6C: the phase added to the clock term
    u8 pad70[0x80 - 0x70];
    u8 blend80[0xD0 - 0x80]; // 0x80: kind 1: a NoiseBlend (the first angle)
};

void RefreshOscillatorFrames(Oscillator* self);

// Per-frame evaluation of the oscillator (once per game time): for each entry fills its frame
// rows, either from a sine/cosine of the phase (frequency times the game time plus an offset)
// along two vectors, or from a rotation matrix built from two noise-blended angles; the rows are
// stored as the difference from identity.
void EvaluateOscillator(Oscillator* self)
{
    if (g_gameClock.time == self->lastTime) {
        return;
    }
    if (self->framesDirty != 0) {
        RefreshOscillatorFrames(self);
    }
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorEntry* e = (OscillatorEntry*)self->entries + i;
        OscillatorFrame* fa = &self->framesA[e->frame];
        OscillatorFrame* fb = &self->framesB[e->frame];
        switch (e->kind) {
        case 0: {
            f32 phase = g_gameClock.time * e->frequency + e->phaseOffset;
            f32 sn, cs;
            ComputeSinCos(phase * 6.2831855f, &sn, &cs);
            u128 c = Vu0::FromFloatAt(cs);
            Vec4 a;
            Vec4 b;
            s32 row = e->row;
            Vu0::Set(a, Vu0::MulXSum(Vu0::Vec::Of(e->v20), WeightOf(c), Vu0::Vec::Of(e->v40), Vu0::Vec::Scalar(sn)).q);
            fa->r[row].x = a.x;
            fa->r[row].y = a.y;
            fa->r[row].z = a.z;
            Vu0::Set(a, Vu0::MulXSum(Vu0::Vec::Of(e->v20), Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(e->v40), WeightOf(c)).q);
            fa->r[row + 1].x = a.x;
            fa->r[row + 1].y = a.y;
            fa->r[row + 1].z = a.z;
            Vu0::Set(b, Vu0::MulXSum(Vu0::Vec::Of(e->v30), WeightOf(c), Vu0::Vec::Of(e->v50), Vu0::Vec::Scalar(sn)).q);
            fb->r[row].x = b.x;
            fb->r[row].y = b.y;
            Vu0::Vec p = Vu0::Vec::Of(e->v30);
            Vu0::Vec w = WeightOf(c);
            Vu0::Set(b, Vu0::MulXSum(p, Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(e->v50), w).q);
            fb->r[row + 1].x = b.x;
            fb->r[row + 1].y = b.y;
            break;
        }
        case 1: {
            f32 angle = EvaluateNoiseBlend((NoiseBlend*)&e->v30);
            Mat3 m;
            Mat3 turn;
            Vec4 axis;
            f32 tilt = EvaluateNoiseBlend((NoiseBlend*)e->blend80);
            BuildAxisAngleMatrix(&e->v20, tilt, &turn);
            Vu0::Set(axis, Vu0::Rotate(turn, Vu0::Vec::Of(e->v10)).q);
            BuildAxisAngleMatrix(&axis, angle, &m);
            fa->r[0].x = m.r[0].x - 1.0f;
            fa->r[0].y = m.r[0].y;
            fa->r[0].z = m.r[0].z;
            fa->r[1].x = m.r[1].x;
            fa->r[1].y = m.r[1].y - 1.0f;
            fa->r[1].z = m.r[1].z;
            fa->r[2].x = m.r[2].x;
            fa->r[2].y = m.r[2].y;
            fa->r[2].z = m.r[2].z - 1.0f;
            break;
        }
        }
    }
    self->lastTime = g_gameClock.time;
}

// Appends an entry (0xD0 bytes) with the X axis to the oscillator, taking an id (pending ids
// first) for its frame, and makes it current.
void AddOscillatorXEntry(Oscillator* o)
{
    s32 n = o->entryCount;
    s32 off;
    OscillatorAxisEntry* node;

    o->entryCount = n + 1;
    o->currentEntry = o->currentEntry + 1;
    off = n * 0xD0;
    off += 0x50;
    // address arithmetic over a variable index
    node = (OscillatorAxisEntry*)((u8*)o + off);
    node->kind = 0;
    node->q10 = *(Quad16*)&g_unitXVector;
    if (o->pendingId >= 0) {
        node->frame = o->pendingId;
        o->pendingId = -1;
        node->row = 2;
    } else {
        s32 v = o->nextId;
        node->frame = v;
        v++;
        o->nextId = v;
        o->pendingId = node->frame;
        node->row = 0;
    }
}

// Appends an entry with the Y and Z axes and blend scales of 0.5, and makes it current.
void AddOscillatorYZEntry(Oscillator* self)
{
    s32 n6 = self->currentEntry;
    s32 idx = self->entryCount;
    // address arithmetic over a variable index
    OscillatorPlaneEntry* e = (OscillatorPlaneEntry*)(self->entries + 0xD0 * idx);
    n6 = n6 + 1;
    idx = idx + 1;
    self->entryCount = idx;
    self->currentEntry = n6;
    e->a = 1;
    e->q10 = *(Quad16*)&g_unitYVector;
    e->q20 = *(Quad16*)&g_unitZVector;
    e->secondBlendScale = 0.5f;
    e->firstBlendScale = 0.5f;
    self->nextId = self->nextId + 1;
}

// The oscillator's current entry (0 when it has none); a value of 1 also marks its frames dirty.
void* GetOscillatorCurrentEntry(Oscillator* obj, s32 value, s32 flag)
{
    if (obj->entryCount == 0) {
        return 0;
    }
    if (value == 1) {
        obj->framesDirty = value;
    }
    // address arithmetic over a variable index
    return (u8*)obj + (obj->currentEntry * 0xD0 + 0x50);
}

// The entry that the period functions work on (the current one, in mode 1).
void* GetOscillatorEntryForPeriod(Oscillator* self, s32 mode)
{
    return GetOscillatorCurrentEntry(self, mode, 0);
}

// The entry that the vector list functions work on (the current one, in mode 1).
void* GetOscillatorEntryForVectors(void* self, s32 mode)
{
    return GetOscillatorCurrentEntry((Oscillator*)self, mode, 1);
}

// Sets the current entry's rate to the reciprocal of period x (0 when x is 0).
void SetOscillatorEntryPeriod(void* self, f32 x)
{
    OscillatorEntryScale* s = (OscillatorEntryScale*)GetOscillatorEntryForPeriod((Oscillator*)self, 1);
    if (x == 0.0f) s->scale = 0.0f;
    else s->scale = 1.0f / x;
}

// The period of the oscillator's current entry (the reciprocal of its stored rate; 0 when the
// rate is 0).
void GetOscillatorEntryPeriod(void* self, f32* out)
{
    OscillatorEntryScale* s = (OscillatorEntryScale*)GetOscillatorEntryForPeriod((Oscillator*)self, 1);
    f32 v = s->scale;
    if (v == 0.0f) *out = 0.0f;
    else *out = 1.0f / v;
}

// Appends (x, y, z, w) to a list of at most four vectors.
void AppendVector4ToBuffer(VectorList4* buf, f32 x, f32 y, f32 z, f32 w)
{
    u32 n = buf->count;
    if (n < 4) {
        VectorListItem* e = &buf->items[n];
        buf->count = n + 1;
        e->a = x;
        e->b = y;
        e->c = z;
        e->d = w;
    }
}

// The entry of a kind that keeps two lists of vectors (0xD0 bytes, from +0x50 of the oscillator).
struct OscillatorListEntry {
    u8 pad00[0x30];
    VectorList4 listA;      // 0x30
    VectorList4 listB;      // 0x80
};

// Appends the vector (a, b, c, d) to the first vector list (at +0x30) of the current entry.
void AddOscillatorEntryVectorA(void* self, f32 a, f32 b, f32 c, f32 d)
{
    OscillatorListEntry* p = (OscillatorListEntry*)GetOscillatorEntryForVectors(self, 1);
    AppendVector4ToBuffer(&p->listA, a, b, c, d);
}

// Appends the vector (a, b, c, d) to the second vector list (at +0x80) of the current entry.
void AddOscillatorEntryVectorB(void* self, f32 a, f32 b, f32 c, f32 d)
{
    OscillatorListEntry* p = (OscillatorListEntry*)GetOscillatorEntryForVectors(self, 1);
    AppendVector4ToBuffer(&p->listB, a, b, c, d);
}

// Initialiser of the transform object: the identity rotation.
void InitTransformObject(TransformObject* self)
{
    InitObject(self);
    Mat3_73* dst = &self->rot;
    *dst = *(Mat3_73*)&g_identityMatrix;
}

// Reads a transform object from the level data: a rotation, a position, then the property
// records.
void ReadTransformObject(TransformObject* self, void* stream)
{
    ReadBufferedRotation3((BufferedStream*)stream, &self->rot);
    ReadBufferedVector3((BufferedStream*)stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Moves the object under another parent, converting its position and rotation from the old
// parent's frame to the new one's so it stays where it is.
void ReparentObjectKeepingTransform(TransformObject* self, BaseObject* other)
{
    TransformPointBetweenFrames((PlacedObject*)self->parent, (PlacedObject*)other, (Vec4*)&self->pos, (Vec4*)&self->pos);
    TransformRotationBetweenFrames((PlacedObject*)self->parent, (PlacedObject*)other, (Mat3*)&self->rot, (Mat3*)&self->rot);
    ReparentObject(self, other);
}

// Converts the object's position and rotation from other's frame to world coordinates (in
// place).
void TransformObjectIntoFrame(TransformObject* self, BaseObject* other)
{
    TransformPointBetweenFrames((PlacedObject*)other, 0, (Vec4*)&self->pos, (Vec4*)&self->pos);
    TransformRotationBetweenFrames((PlacedObject*)other, 0, (Mat3*)&self->rot, (Mat3*)&self->rot);
}

// The world point p in the object's own frame: into its parent's frame, less the position,
// through the transpose of the rotation.
void ConvertPointIntoObjectFrame(TransformObject* self, Vec4* p, Vec4* out)
{
    Vec4 t;
    TransformPointBetweenFrames(0, (PlacedObject*)self->parent, p, &t);
    Vu0::Q(t) = Vu0::Sub(Vu0::Q(t), Vu0::Q(self->pos));
    Vu0::Q(*out) = Vu0::RotateTransposed(self->rot, Vu0::Q(t));
}

// The object's position (at +0x40) converted from its parent's frame to world coordinates.
void GetObjectWorldPosition(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames((PlacedObject*)self->parent, 0, (Vec4*)&((TransformObject*)self)->pos, out);
}

// The object's rotation (at +0x50) converted from its parent's frame to world coordinates.
void GetObjectWorldRotation(BaseObject* self, Mat3* out)
{
    TransformRotationBetweenFrames((PlacedObject*)self->parent, 0, (Mat3*)&((TransformObject*)self)->rot, out);
}

// Looks up the arrival point for an id: first the object of class 0x101 with that id under the
// given parent, otherwise among the objects of kind 0x74 the one with the same id, or else one
// picked while a screen fade of style 2 is running, or any that has a record.
HoldingMember* FindArrivalPoint(s32 id, s32 parent)
{
    HoldingMember* found = 0;
    HoldingMember* buf[64];
    HoldingMember* other;
    HoldingMember* any;
    s32 n;
    s32 i;

    if (id != -1) {
        found = (HoldingMember*)FindFirstObjectById(g_currentWorld, 0x101, id, FindFirstObjectById(g_currentWorld, 0x101, parent, 0));
    }
    if (found == 0) {
        any = 0;
        other = 0;
        n = GatherObjectsById(g_currentWorld, 0x205, 0x74, 0, 0x100, buf);
        n = MinOf::Of(n, 0x40);
        for (i = 0; i < n; i++) {
            HoldingMember* e = buf[i];
            if (id != -1 && id == e->idB0) {
                found = e;
                break;
            }
            if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE && g_screenFade.style == SCREEN_FADE_STYLE_MAP && e->id94 != 0) {
                other = e;
            }
            if (e->rec != 0) {
                any = e;
            }
        }
        if (found == 0) {
            found = other;
        }
        if (found == 0) {
            found = any;
        }
    }
    return found;
}

// Reads an arrival point from a stream: rotation, position, its property records, the objects to
// create (a type and two ids each, loaded with slot 10) and the list of ids of objects to start
// on arrival.
void LoadArrivalPoint(TransformSet* self, void* other)
{
    ReadBufferedRotation3((BufferedStream*)other, &self->rot);
    ReadBufferedVector3((BufferedStream*)other, &self->pos);
    ReadPropertyRecords(self, other);
    self->count = ReadBufferedS16((BufferedStream*)other);
    self->objects = (BaseObject**)AllocateFrontMemory(self->count << 2);
    for (s32 i = 0; i < self->count; i++) {
        s32 a = ReadBufferedS16((BufferedStream*)other);
        s32 b = ReadBufferedS16((BufferedStream*)other);
        s32 c = ReadBufferedS16((BufferedStream*)other);
        BaseObject* it = (BaseObject*)CreateTypedRecord(a, self->world, 0, b, c);
        self->objects[i] = it;
        it->desc->m0A(it, other);
    }
    SkipBufferedBlock((BufferedStream*)other);
    self->idCount = ReadBufferedS16((BufferedStream*)other);
    self->ids = (s32*)AllocateFrontMemory(self->idCount << 2);
    for (s32 i = 0; i < self->idCount; i++) {
        self->ids[i] = ReadBufferedS16((BufferedStream*)other);
    }
}

// Copy for an arrival point: copies the object data, then makes its own copy of each object it
// holds.
void CopyArrivalPoint(TransformSet* self, TransformSet* other)
{
    CopyObjectData(self, other);
    self->objects = (BaseObject**)AllocateFrontMemory(self->count << 2);
    for (s32 i = 0; i < self->count; i++) {
        self->objects[i] = CreateObjectCopy(other->objects[i], self->world, 0);
    }
}

// Start of an arrival point: starts the object itself and then each object it holds (after
// giving it the arrival point's parent).
void StartArrivalPoint(TransformSet* self)
{
    StartObject(self);
    for (s32 i = 0; i < self->count; i++) {
        BaseObject* item = self->objects[i];
        item->desc->m15(item, self->parent);
        ResolveAndStartObject(item);
    }
}

// The player-like object func_001F4008 hands the arrival point's pose to (class 0x16's slots 34
// to 37 take a direction, a velocity, a position and a spin).
struct ArrivingObject {
    struct Vt {
        u8 pad0[0x88];
        void (*getDir)(ArrivingObject* self, void* out);        // 0x88
        u8 pad8C[4];
        void (*setVel)(ArrivingObject* self, void* in);         // 0x90
        void (*setSpin)(ArrivingObject* self, void* in);        // 0x94
    };
    const Vt* vt;
    u8 pad04[0x538 - 4];
    u64 flags538;
};
struct ArrivalWatcher {
    struct Vt { u8 pad0[0x1C]; void (*start)(ArrivalWatcher* self); };
    const Vt* vt;
};

void SetObjectSubGroupState(ObjectSubGroup* self, s32 state);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Moves the player (or just the camera, when there is no player) to the arrival point: places it
// clear of contacts with the point's direction, zero spin and its velocity, starts the animations
// and watchers of the point, resets sub groups, snaps the camera behind it and sends script event
// 2.
void PlaceAtArrivalPoint(TransformSet* self)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 look;
    Vec4 k;
    ArrivalWatcher* found[0x40];
    f32 angle;
    ArrivingObject* who = (ArrivingObject*)GetCurrentSwitchedCollider();
    GetObjectWorldPosition(self, &pos);
    GetObjectWorldRotation(self, &rot);
    if (who == 0) {
        Vu0::Q(k) = Vu0::FromFloat(-300.0f);
        Vu0::Q(look) = Vu0::MulAddX(Vu0::Q(pos), Vu0::Q(rot.r[0]), Vu0::Q(k));
        PlaceCameraLookingAt(g_camera, &look, &pos);
        RequestCameraSnap(g_camera, 0);
        return;
    }
    who->vt->getDir(who, &rot);
    PlaceColliderClearOfContacts((Collider*)who, &pos, (Vec4*)&g_unitZVector);
    who->vt->setVel(who, &self->arrivalVelocity);
    who->vt->setSpin(who, (void*)&g_zeroVector);
    ActivateSwitchedCollider(who);
    for (s32 i = 0; i < self->count; i++) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)self->objects[i], 0, 0.0f, 1.0f, 0, 0);
    }
    SetGatheredWalkerTargets(self->world, self->keyedCount, (ZoneTargetEntry*)self->keyed, self, 1);
    for (s32 i = 0; i < self->idCount; i++) {
        ArrivalWatcher* w = (ArrivalWatcher*)FindFirstObjectById(self->world, 0x104, self->ids[i], self);
        if (w != 0) {
            w->vt->start(w);
        }
    }
    s32 n = GatherObjectsById(self->world, 0x205, 0x7D, 0, 0x40, found);
    n = MinOf::Of(n, 0x40);
    for (n = n - 1; n >= 0; n--) {
        if (((ObjectSubGroup*)found[n])->state != 2) {
            SetObjectSubGroupState((ObjectSubGroup*)found[n], 0);
        }
    }
    if (who->flags538 & (0x8000ULL << 30)) {
        if (self->hasHeading != 0) {
            angle = WrapAngle(ArctangentOfRatio(rot.r[0].y, rot.r[0].x) + self->headingOffset);
            RequestCameraSnap(g_camera, &angle);
        } else {
            RequestCameraSnap(g_camera, 0);
        }
    }
    TriggerScriptEvent(self, 2, 0, 0);
}

// Adds or updates one of the object's four keyed values (UpsertKeyedEntry).
s32 SetTransformObjectKeyedValue(TransformObject* self, s32 flag, s32 k1, s32 k2, s32 val) { return UpsertKeyedEntry((ZoneTargetEntry*)((TransformSet*)self)->keyed, 4, &((TransformSet*)self)->keyedCount, flag, k1, k2, val); }

// Stores value and marks it as set (state 1).
void StoreValueAndMarkSet(TimedValue* self, f32 value) { self->value = value; self->state = 1; }

// Places the player at the arrival point (a, b) if there is one; otherwise, when no switched
// collider is active, activates the current one.
void FindOrActivateSwitchedCollider(World* unused, s32 a, s32 b)
{
    void* r = FindArrivalPoint(a, b);
    if (r != 0) {
        PlaceAtArrivalPoint((TransformSet*)r);
    } else if (GetActiveSwitchedCollider() == 0) {
        r = GetCurrentSwitchedCollider();
        if (r != 0) {
            ActivateSwitchedCollider(r);
        }
    }
}

// The first object sub-group (class 0x7D, up to 64 gathered) whose selected field is set, or
// null.
ObjectSubGroup* FindActiveObjectSubGroup(void)
{
    void* arr[64];
    ObjectSubGroup* found = 0;
    s32 n = GatherObjectsById(g_currentWorld, 0x205, 0x7D, 0, 0x100, arr);
    s32 cap = 0x40;
    s32 lim = 0x3F;
    n = (lim < n) ? cap : n;
    for (s32 i = 0; i < n; i++) {
        ObjectSubGroup* o = (ObjectSubGroup*)arr[i];
        if (o->selected != 0) {
            found = o;
            break;
        }
    }
    return found;
}

// Starts leaving the level: depending on the current level and entry it starts a fade-out to the
// entry (StartLevelFade), finishes the active sub group (clearing its object count when flag is
// set) or starts the screen fade with a reload of the level. The fade is in fadeStyle.
void BeginLevelExit(s32 flag, s32 fadeStyle)
{
    GameProgress* ctx = g_saveData;
    LevelRecord* hub;
    ObjectSubGroup* v;
    LevelFadeEntry* k;
    FadeRequest args;
    if (ctx->episodeIndex == 5) {
        goto lm1;
    }
    if (ctx->levelIndex != 0) {
        goto l4490;
    }
    hub = &g_currentEpisode->levels[1];
    if ((hub->flags & LEVEL_FLAG_VISITED) != 0) {
        goto l4470;
    }
lm1:
    StartLevelFade((IdentityKey*)g_hideoutLevelKey, -1, fadeStyle);
    return;
l4470:
    k = LookupLevelInfo((ctx->episodeIndex << 8) | 1);
    StartLevelFade((IdentityKey*)k, 0x1BD, fadeStyle);
    return;
l4490:
    v = (ObjectSubGroup*)FindActiveObjectSubGroup();
    if (v == 0) {
        goto larg;
    }
    if (flag != 0) {
        v->count = 0;
    }
    StartObjectSubGroupFinish(v);
    return;
larg:
    args.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    args.key = &g_loadedLevelKey;
    args.arrivalKeyA = -1;
    args.arrivalKeyB = -1;
    args.flags = 0;
    StartScreenFade(&g_screenFade, &args, fadeStyle);
}

// Reads an object sub group from a stream: its entries and keys, rotation, position, mesh tables
// and property records, then creates and loads each of its child objects (with slot 3 called on
// each).
void LoadObjectSubGroup(ObjectSubGroup* self, void* s3)
{
    ReadOptionalBufferedBlock((BufferedStream*)s3, (u8**)&self->levelEntry);
    ReadOptionalBufferedBlock((BufferedStream*)s3, (u8**)&self->flaggedFadeText);
    ReadBufferedRotation3((BufferedStream*)s3, &self->rot);
    ReadBufferedVector3((BufferedStream*)s3, &self->pos);
    void (*f)(BaseObject* self) = self->desc->m12;
    if (f != 0) {
        f(self);
    }
    self->state = 0;
    ReadMeshTables(s3, &self->f2EC, &self->f2F0, &self->f2F4, &self->faceTree);
    s32 i = 0;
    ReadPropertyRecords(self, s3);
    s32 n = ReadBufferedS16((BufferedStream*)s3);
    self->count = n;
    self->items = (BaseObject**)AllocateFrontMemory(n * 4);
    while (i < self->count) {
        s32 a = ReadBufferedS16((BufferedStream*)s3);
        s32 b = ReadBufferedS16((BufferedStream*)s3);
        s32 c = ReadBufferedS16((BufferedStream*)s3);
        BaseObject* o = (BaseObject*)CreateTypedRecord(a, self->world, self->parent, b, c);
        self->items[i++] = o;
        o->desc->m0A(o, s3);
        o->desc->m03(o);
    }
}

// Starts an object sub group: starts each of its items (slots 15 and 16) and, when f2D4 is set
// and the current entry's flag 2 is clear, calls slot 3 on the top object of its tree.
void StartObjectSubGroup(ObjectSubGroup* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->count; i++) {
        BaseObject* e = self->items[i];
        const BaseObjectDescriptor* vt = e->desc;
        if (vt->m0F != 0) {
            vt->m0F(e);
        }
        BaseObject* e2 = self->items[i];
        e2->desc->m10(e2);
    }
    if (self->f2D4 != 0) {
        s32* g = (s32*)(void*)g_currentLevel;
        if ((g[0] & 2) == 0) {
            BaseObject* a = self;
            while (a->parent != 0) {
                a = a->parent;
            }
            a->desc->m03(a);
        }
    }
}

// Changes the sub-group's state (and stamps the time): leaving state 4 for anything but 5 runs the
// copied caption's slot 0x15; entering state 5 sets a flag bit and acquires the pad select flag.
void SetObjectSubGroupState(ObjectSubGroup* self, s32 state)
{
    if (state != self->state) {
        if (self->state == 4 && state != 5)
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
        if (state == 5) {
            self->flags = (self->flags & ~0x30000000000ULL) | 0x10000000000ULL;
            AcquirePadSelectFlag(self->world);
            self->state = state;
        } else {
            self->state = state;
        }
        self->stateStartTime = g_gameTime;
    }
}

// Finishes a sub group when the player reaches it: ends a best-time run if the timer is running,
// or exits the level (BeginLevelExit) when it is an exit, otherwise removes the camera
// controllers, starts its objects' animations and sets the fade time for state 5; sends script
// event 2.
void StartObjectSubGroupFinish(ObjectSubGroup* self)
{
    BaseObject* key;
    s32 i;
    s32 found = 0;
    s32 next;
    Animation* it;

    key = (BaseObject*)GetActiveSwitchedCollider();
    if (g_timerCaption.state == 2
        && (self->finishesTimedRun != 0 || self->f2D4 != 0
            || (g_saveData->levelIndex == 0 && (u8)GetLevelIdByKey(self->levelEntry) == 1))) {
        FinishBestTimeRun(&g_timerCaption);
        SetObjectSubGroupState(self, 2);
        goto tail;
    }
    if (g_timerCaption.state >= SPRINT_CAPTION_STATE_RUNNING) {
        SetBestTimeState(&g_timerCaption, SPRINT_CAPTION_STATE_LEFT_LEVEL);
    }
    if (self->exitsLevel != 0) {
        BeginLevelExit(1, self->exitFadeStyle);
        SetObjectSubGroupState(self, 0);
        return;
    }
    if (key == 0 || IsObjectOfKind(key, 0x16) == 0) {
        RemoveCameraControllers(g_camera, 2, 0, &g_camera->ctl460, 0, 0);
    }
    SetObjectSubGroupState(self, 5);
    for (i = 0; i < self->count; i++) {
        it = (Animation*)self->items[i];
        CreateAnimationPlayerWithoutPresetTargets(it, 0, 0.0f, 1.0f, 0, 0);
        next = 0;
        if (found != 0 || HasAnimationEventKind19(it) != 0) {
            next = 1;
        }
        found = next;
    }
    if (found == 0) {
        if (self->fadeDelay > 0.0f) {
            self->fadeTime = ((f32*)&g_gameTime)[0] + self->fadeDelay;
        } else if (self->count > 0) {
            self->fadeTime = ((f32*)&g_gameTime)[0] + ((Animation*)self->items[0])->length;
        } else {
            self->fadeTime = ((f32*)&g_gameTime)[0];
        }
    }
tail:
    TriggerScriptEvent(self, 2, 0, 0);
}

// Starts the screen fade of an object sub-group (to its exit target): the text and value pair
// used is chosen by whether a level entry flag (bit 1 of the entry word, by f304) is set.
void StartObjectSubGroupFade(ObjectSubGroup* self)
{
    FadeRequest m;
    s32 ok = 0;
    m.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    switch (self->flagSource) {
    case 0: ok = GetLevelRecordFlags(GetLevelIdByKey(self->levelEntry)) >> 1; goto fin;
    case 1: ok = g_currentLevel->flags >> 1;
    fin: ok &= 1;
    }
    if (ok) {
        m.text = (u8*)self->flaggedFadeText;
        m.arrivalKeyA = self->flaggedFadeValue;
    } else {
        m.text = (u8*)self->levelEntry;
        m.arrivalKeyA = self->defaultFadeValue;
    }
    m.arrivalKeyB = -1;
    m.flags = 0;
    StartScreenFade(&g_screenFade, &m, self->exitFadeStyle);
}

extern s32 D_0026FA64;
extern s32 D_002701C4;
extern s32 D_0026F388;
extern CopiedTextCaption g_copiedTextCaption;
extern CaptionBox g_typedTextCaptionBox;
s32 GetLevelIdByKey(LevelInfo* key);
struct TreeNode03;
struct FacePoint;
void StartObjectSubGroupFinish(ObjectSubGroup* self);

// Per-frame update of a sub group, a state machine on where the player is relative to its face
// tree: state 5 waits for fadeTime and starts the fade, state 4 shows the entry's caption, 3
// finishes when the player is inside, 1 times out toward 3, 0 goes to 1 once the player is
// outside.
void UpdateObjectSubGroup(ObjectSubGroup* self, f32 dt)
{
    Vec4 local;
    Vec4 radius;
    UpdatePlacedObject(self, dt);
    switch (self->state) {
    case 5: {
        f32 t = self->fadeTime;
        f32 zero = 0.0f;
        if (zero < t) {
            if (t < g_gameClock.time) {
                StartObjectSubGroupFade(self);
                self->fadeTime = zero;
            }
        }
        return;
    }
    case 4:
        if (D_0026FA64 == 0) {
            if (D_002701C4 != 0 || g_typedTextCaptionBox.state == 1 || g_typedTextCaptionBox.state == 2
                || (g_typedTextCaptionBox.state == 3 && g_typedTextCaptionBox.text[0] != 0)) {
                g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            } else {
                SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
                SetElementTextFromPackedEntry(&g_copiedTextCaption, GetLevelIdByKey(self->levelEntry));
                g_copiedTextCaption.announce = 0;
                g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            }
        }
    case 0:
    case 1:
    case 3:
        break;
    default:
        return;
    }
    Collider* player = (Collider*)GetActiveSwitchedCollider();
    if (player == 0) {
        return;
    }
    TransformPointBetweenFrames(0, self, &player->v140, &local);
    s32 inside = IsPointInsideFaceTree((TreeNode03*)self->faceTree, (FacePoint*)&local);
    s32 near = 0;
    if (inside == 0 && self->nearCheck != 0 && __builtin_fabsf(local.z) < 300.0f) {
        if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(local), Vu0::Q(local)))) <= 1000.0f) {
            near = 1;
        }
    }
    switch (self->state) {
    case 3:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near != 0) {
            if (D_0026F388 == 0) {
                Camera* c = g_camera;
                u128 d = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(c->position));
                u128 ones = Vu0::Ones();
                Vu0::Q(radius) = Vu0::FromFloat(100.0f);
                if ((Vu0::PlaneSigns(Vu0::Q(c->planes[0]), Vu0::Q(c->planes[1]), Vu0::Q(c->planes[2]), d, ones, Vu0::Q(radius)) ^ 0xF0) == 0) {
                    SetObjectSubGroupState(self, 4);
                }
            }
        }
        break;
    case 4:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near == 0) {
            SetObjectSubGroupState(self, 3);
        }
        break;
    case 1:
        if (inside != 0) {
            SetObjectSubGroupState(self, 0);
        } else if (self->nearWaitTime < g_gameClock.time - self->stateStartTime) {
            SetObjectSubGroupState(self, 3);
        }
        break;
    case 0:
        if (inside == 0) {
            SetObjectSubGroupState(self, 1);
        }
        break;
    }
}

// Initialiser of the lookup object: no id yet.
void InitLookupObject(LookupObject* self) { InitPlacedObject(self); self->id = -1; }

// Start of the lookup object: finds the object it names by id and keeps it in one of two fields
// according to what it is (found2D8 when the descriptor's flag bit 0 is set, found2D4 for class
// 0x7E).
void StartLookupObject(LookupObject* self)
{
    StartPlacedObject(self);
    if (self->id != -1) {
        BaseObject* c = FindFirstObjectById(self->world, 0x104, self->id, self);
        if (c) {
            if (c->desc->flags & 1) {
                self->found2D8 = c;
            } else if (IsObjectOfKind(c, 0x7E)) {
                self->found2D4 = c;
            }
        }
    }
}

// Pushes camera controller 7 for the object if it has not pushed one yet (flag at +0x310).
// the object's class is not known
void PushObjectCameraController(void* self) { if (!*(s32*)((u8*)self + 0x310)) { PushCameraController(g_camera, 7, &g_camera->ctl510, 0, self); *(s32*)((u8*)self + 0x310) = 1; } }

// Removes the camera controller that PushObjectCameraController pushed, if it did.
// the object's class is not known
void RemoveObjectCameraController(void* self) { if (*(s32*)((u8*)self + 0x310)) { RemoveCameraControllers(g_camera, 0xB, 7, &g_camera->ctl510, 0, self); *(s32*)((u8*)self + 0x310) = 0; } }

void InitTrackedNodes(ContactTrackerRecord* a, ContactTracker* b);

// Initialiser of the contact tracker: a collider whose tracked-node record points back to it,
// with part mode 1 and a set of flag bits.
void InitContactTracker(ContactTracker* self)
{
    InitCollider(self);
    InitTrackedNodes(&self->rec, self);
    self->partMode = 1;
    self->flags538 = (self->flags538 & ~0xF000000000ULL) | 0x2000000000ULL;
}

// Fills the tracker's list of nodes (at most 32): the owner's children of class 0x7E or 0x6E,
// then the objects found by the tracker's list of keys.
void StartContactTracker(ContactTracker* self) { StartPlacedObject(self); FillTrackedNodes(&self->rec); }

// Per-frame update of a contact tracker: collects the objects of kind 0x41 that touch it or its
// children (with the contact point and normal), then queries a node for each.
void CollectTouchingObjects(ContactTracker* self, f32 dt) {
    GathererQuery tmp;
    ObjectGatherer* p;
    UpdateCollider(self, dt);
    self->count = 0;
    Collider* owner = self->root03();
    for (ContactRow03* g = owner->contacts->head; g; g = g->next) {
        for (BodyContact* it = g->head; it; it = it->next) {
            s32 side = (owner != it->end[0].body);
            Collider* near = it->end[side].part;
            if (IsObjectDescendantOf(near, self)) {
                ContactEnd03* far = &it->end[1 - side];
                Collider* o = far->part;
                if (IsObjectOfKind(o, 0x41)) {
                    p = (ObjectGatherer*)o; AddGathererContact::Of(self, p, &far->point, &it->normal);
                }
            }
        }
    }
    FillMemory(&tmp, 0, 0x40);
    for (s32 i = 0; i < self->count; i++) {
        HeldContact* s = &self->slots[i];
        p = (ObjectGatherer*)s->obj;
        tmp.self = self;
        tmp.obj = p;
        tmp.q20 = p->v140;
        tmp.q30 = p->v150;
        FindNodeForQuery((NodeQuery*)&tmp, 0, 0);
    }
}

// Copy of a contact tracker: copies the collider and points the tracked-node record at the
// copy.
void CopyContactTracker(ContactTracker* self, ContactTracker* src) { CopyCollider(self, src); self->rec.owner = self; }

void ApplyContactTrackerTransform(ContactTracker* self, Camera* cam, ScaledTransform* xf) { ApplyPlacedObjectTransform(self, cam, xf); }

// Slot 71 of the tracker: its hit is its tracked nodes' (PrepareTrackedNodeHit), giving 1.
int PrepareContactTrackerHit(ContactTracker* self, void* source, HitRequest* offer) { PrepareTrackedNodeHit(&self->rec, source, offer); return 1; }

void* GetContactTrackerRecord(void* self) { return &((ContactTracker*)self)->rec; }

// Forgets all the tracker's found nodes.
void ClearTrackedNodes(ContactTracker* self) { self->rec.found = 0; }

// Initialiser of class 0x37: the contact tracker's, one more flag bit and collider anchors
// (3, 0, 3, 0).
void InitOverlapTracker(OverlapTracker* o) {
    InitContactTracker(o);
    o->flags538 |= ((u64)0x8000 << 28);
    SetColliderAnchors(o, 3, 0, 3, 0);
}

struct TrackerHit {
    u8 pad00[0x30];
    u8 span[0x50];
    s32 f80;
    s32 f84;
    u8 pad88[0x18];
};

typedef s32 (*TargetHitFn)(Collider* self, s32 kind);
typedef void (*TargetNotifyFn)(Collider* self, TrackerHit* hit);
struct FaceRef;
struct CollisionMesh;
struct MeshHitEntry;
struct PooledContact;
struct HitRequest;
void PrepareTrackedNodeHit(ContactTrackerRecord* self, void* a1, HitRequest* out);
struct TreeNode03;

// Per-frame update of a collider that reacts to the active switched collider overlapping it (part
// mode 1 or 4): checks that the bounding spheres overlap, then tests the other's mesh or point
// against its own tree and builds the contacts (sphere-sphere, mesh, or mesh pair). Returns early
// when nothing touches.
void UpdateOverlapTracker(OverlapTracker* self, f32 dt)
{
    TrackerHit hit;
    PooledContact* result;
    UpdateCollider(self, dt);
    Collider* target = (Collider*)GetActiveSwitchedCollider();
    if (target == 0) {
        return;
    }
    if (self->partMode != 1 && self->partMode != 4) {
        return;
    }
    if (((SwitchedCollider*)target)->desc05()->m4B((SwitchedCollider*)target, self->rec.f04) != 0) {
        return;
    }
    s32 far = 1;
    f32 r = self->radius3CC;
    f32 sum = r + target->radius3CC;
    Vec4* pos = &target->v140;
    u128 mine = Vu0::Q(self->v140);
    u128 gap = Vu0::Sub(mine, Vu0::Q(target->v140));
    if (!(sum * sum < Vu0::ToFloatMoved(Vu0::Dot(gap, gap)))) {
        far = 0;
    }
    if (far != 0) {
        return;
    }
    result = 0;
    if (self->rec.f04 == HIT_KIND_PIT) {
        if (0.0f < target->v150.z) {
            return;
        }
        if (FindPlaneTreeNodeForPoint((Vec4*)pos, self->tree.nodes) == 0) {
            return;
        }
        if ((target->flags538 & ((u64)0x8000 << 25)) != 0) {
            if (CollectMeshHits(pos, target->radius3CC, (s32)self->tree.count2, (FaceRef*)self->tree.nodes, 0, &self->meshCopy, 1, (MeshHitEntry*)&hit) > 0) {
                return;
            }
        } else {
            for (s32 i = 0; i < target->meshCopy.edgeCount; i++) {
                // address arithmetic over a variable index
                s16* edge = (s16*)((u8*)target->meshCopy.edges + i * 16);
                Quad16* verts = (Quad16*)target->meshCopy.verts;
                if (CollectTreeNodeSpans(self->tree.nodes, (Vec4*)&verts[edge[0]], (Vec4*)&verts[edge[1]], 0, 1, (ColliderSpan*)hit.span) == 0) {
                    return;
                }
                if (hit.f80 != 0) {
                    return;
                }
                if (hit.f84 != 0) {
                    return;
                }
            }
        }
    } else {
        s32 inside;
        if ((self->flags538 & ((u64)0x8000 << 25)) != 0) {
            u128 d = Vu0::Sub(Vu0::Q(target->v140), mine);
            inside = 1;
            if (!(Vu0::ToFloat(Vu0::Length(d)) < r)) {
                inside = 0;
            }
        } else {
            inside = FindPlaneTreeNodeForPoint((Vec4*)pos, self->tree.nodes);
        }
        if (inside == 0) {
            if ((target->flags538 & ((u64)0x8000 << 25)) != 0) {
                if ((self->flags538 & ((u64)0x8000 << 25)) != 0) {
                    AddSphereSphereContact(target, self, &result);
                } else {
                    AddMeshContacts(target, target->radius3CC, pos, self, self->tree.count2, (FaceRef*)self->tree.nodes, 0, &result);
                }
            } else if ((self->flags538 & ((u64)0x8000 << 25)) != 0) {
                AddMeshContacts(self, self->radius3CC, &self->v140, target, target->tree.count2, (FaceRef*)target->tree.nodes, 0, &result);
            } else {
                FaceRef* nodes = (FaceRef*)self->tree.nodes;
                if (nodes != 0) {
                    CreateMeshPairContacts(target, self, self->tree.count2, nodes, (u8*)nodes, &result);
                }
            }
            if (result == 0) {
                return;
            }
        }
    }
    InitHitRequest((HitRequest*)&hit, self->rec.f04, self);
    PrepareTrackedNodeHit(&self->rec, (void*)result, (HitRequest*)&hit);
    ((SwitchedCollider*)target)->desc05()->m4C((SwitchedCollider*)target, &hit);
    FreePooledContactChain((World*)self->world, (BodyContact*)result);
}

// Initialises the tracked-node record: its owner, f04 = 0 and f08 = 150.
void InitTrackedNodes(ContactTrackerRecord* a, ContactTracker* b) { a->owner = b; a->f04 = HIT_KIND_KNOCKBACK; a->f08 = 150.0f; }

// Fills the tracker's node list: the owner's children of class 0x7E or 0x6E, then the objects
// found by each stored key (AddTrackedNode filters those). Called when the tracker starts.
void FillTrackedNodes(ContactTrackerRecord* self)
{
    ListFrame it;
    BaseObject* n;
    s32 i;

    BeginListWalk::Of(&it, &self->owner->children);
    while ((n = NextListed::Of(&it)) != 0) {
        s32 t = n->desc->id;
        if (t == 0x7E || t == 0x6E) {
            if (self->found < 0x20) {
                self->nodes[self->found++] = n;
            }
        }
    }
    for (i = 0; i < self->count; i++) {
        n = FindFirstObjectById(self->owner->world, 0x104, self->keys[i], self->owner);
        if (n != 0) {
            AddTrackedNode(self, n);
        }
    }
    g_activeListFrames = it.prev;
}

// The callback of a hit a tracker or a water body prepared (PrepareTrackedNodeHit): puts the player
// back at the best of its tracked nodes. When the choice has candidates it computes the arc
// (ComputeTargetArc), places the player there with zero velocity and spin and the heading, and lets
// him fall (PLAYER_SUBSTATE_FALL); otherwise it tosses him to the target (TossPlayerAtTarget).
void ReturnPlayerToTrackedNode(TrackedTargetChoice* ctx, Player* self)
{
    TargetLaunchFrame f;
    ChooseBestTargetCandidate(self, ctx->s94, &ctx->bestTarget, (TargetHit*)f.a, &f.distance);
    if (ctx->cnt != 0) {
        ComputeTargetArc(self, (TargetArcSource*)f.a, 0.0f, 0, (Vec4*)f.b, 0);
        self->desc02()->m1D(self, (Vec4*)f.b);
        self->desc02()->m20(self, (Vec4*)&g_zeroVector);
        self->desc02()->m21(self, (Vec4*)&g_zeroVector);
        BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, self->heading, (Mat3*)f.c);
        self->desc02()->m1E(self, (Mat3*)f.c);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    } else {
        TossPlayerAtTarget(self, (TargetHit*)f.a, f.distance);
    }
}

// Fills in a tracker's hit (slot 71): its own kind, the tracker as the callback's context and
// ReturnPlayerToTrackedNode as the callback; sends the owner script event 2.
void PrepareTrackedNodeHit(ContactTrackerRecord* self, void* a1, HitRequest* out)
{
    GetActiveSwitchedCollider();
    s32 v = self->f04;
    out->context = self;
    out->kind = v;
    out->callback = (void (*)(void))ReturnPlayerToTrackedNode;
    TriggerScriptEvent(self->owner, 2, 0, 0);
}

// Adds the key entry to the tracker's list of up to 32 keys (resolved by FillTrackedNodes).
void AddTrackedKey(ContactTrackerRecord* self, s32 entry) { u32 n = self->count; if (n < 32) { self->keys[n] = entry; self->count = n + 1; } }

// Adds e to the tracker's list of up to 32 nodes when it is one of the six accepted classes
// (0x7E, 0x6E, 0x76, 0x70, 0x71, 0x81).
void AddTrackedNode(ContactTrackerRecord* self, BaseObject* e) {
    if (self->found < 0x20) {
        if (IsObjectOfKind(e, 0x7E) || IsObjectOfKind(e, 0x6E) || IsObjectOfKind(e, 0x76) ||
            IsObjectOfKind(e, 0x70) || IsObjectOfKind(e, 0x71) || IsObjectOfKind(e, 0x81)) {
            self->nodes[self->found++] = e;
        }
    }
}

// Removes the node value from the tracker's list (shifting the rest down), if it is there.
void RemoveTrackedNode(ContactTrackerRecord* self, s32 value)
{
    s32 i;
    for (i = 0; i < (s32)self->found; i++) {
        if ((s32)self->nodes[i] == value) {
            break;
        }
    }
    if (i < (s32)self->found) {
        s32* p = (s32*)&self->nodes[i];
        CopyMemory(p, p + 1, ((s32)self->found - i - 1) * 4);
        self->found = (s32)self->found - 1;
    }
}
