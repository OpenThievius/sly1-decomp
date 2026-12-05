// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_functions.h"
#include "fpu.h"
#include "vu0.h"
#include "path_curve_object.h"
#include "world.h"
#include "packet_writer.h"
#include "list_iter.h"
#include "shapes.h"
#include "globals.h"
#include "range_record.h"
#include "model_part.h"
#include "collider.h"
#include "game_clock.h"
#include "cursor_animator.h"
#include "asm_func.h"
#include "mesh_collision.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/range_record.h"
#include "functions/texture_upload.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/warp_menu.h"

struct RangeSlot {
    u8 pad00[0x18];
    f32 stamp;
    s32 count;
    RangeRecord* owners[4];
};
struct RangePartState { s32 mask; RangeSlot* slots; u8 pad08[0x28 - 8]; };
struct RangeFacePair { s32 part; s32 slot; };

// What the range record's first unpack holds: a matrix, the sizes of the record's colour bytes
// halved, and the near and far planes of the range with the clip below the near one.
struct RangeUniforms {
    u8 pad00[0x40];
    s32 sizes[4];
    f32 nearZ;
    f32 farZ;
    u8 pad58[4];
    f32 clipZ;
};

extern s32 g_meshQueueCount;
extern u8 g_rangeRecordProgram[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 Tangent(f32 x);

// The file's .data, in retail's order.
f32 g_rangeRecordClipMargin = 50.0f;

ASM_FUNC(func_001B1AC8);

// Prepares a range record for drawing: links it to record 0x2C if unlinked, gives it defaults of
// 100 near and 400 far when it has no ranges, and unless its link's mask has bit 0x10000000
// reserves a cleared 16-byte entry in the mesh queue (up to 0x4000).
void PrepareRangeRecord(RangeRecord* self)
{
    if (self->link == 0) {
        LinkRangeRecord(self, 0x2C);
    }
    if (HasRangeRecordRanges(self) == 0) {
        StoreRangeRecordNear(self, 100.0f);
        StoreRangeRecordFar(self, 400.0f);
    }
    if ((self->link->maskC & 0x10000000) == 0) {
        s32 idx = g_meshQueueCount;
        if (idx < 0x4000) {
            FrameTarget* p = &g_meshQueueEntries[idx];
            self->meshQueueEntry = p;
            g_meshQueueCount = idx + 1;
            FillMemory(p, 0, 16);
        }
    }
}

// Marks the record's drawing packet as not built, so QueueRangeRecordPacket builds it again.
void InvalidateRangeRecordPacket(RangeRecord* self)
{
    self->packetValid = 0;
}

// Recomputes halfLength and the centre point v50 of the record's bounding sphere from its inner and
// outer distances along its direction and its near and far ranges (the slab is a box when the
// ranges are equal, otherwise a frustum slice); v50 is placed along the direction from the
// position.
void UpdateRangeRecordBounds(RangeRecord* self)
{
    Vec4 scaled;
    f32 half;
    f32 t;
    // Equal ranges: a box, its sphere centred halfway between the inner and outer distances
    if (AreFloatsNearlyEqual(self->nearRange, self->farRange, 1e-4f)) {
        half = (__builtin_fabsf(self->outerDistance - self->innerDistance)) * 0.5f;
        t = self->innerDistance + half;
        self->halfLength = half;
    } else {
        // A frustum slice: the apex where the sides meet, then the sphere through the inner
        // rim and the outer rim
        f32 inner = self->innerDistance;
        f32 farRange = self->farRange;
        f32 outer = self->outerDistance;
        f32 nearRange = self->nearRange;
        f32 apexOffset = (inner * farRange - outer * nearRange) / (nearRange - farRange);
        f32 span = outer - inner;
        f32 innerFromApex = inner + apexOffset;
        f32 outerFromApex = outer + apexOffset;
        f32 s = Fpu::Sqrt(span * span + farRange * farRange);
        f32 u = innerFromApex * s / span;
        f32 w = u + s * 0.5f;
        f32 r = u * w / innerFromApex;
        half = Fpu::Sqrt((outerFromApex - r) * (outerFromApex - r) + farRange * farRange);
        t = r - apexOffset;
        self->halfLength = half;
    }
    Vu0::Q(scaled) = Vu0::MulX(Vu0::Q(self->direction), Vu0::Scalar(t));
    Vu0::Q(self->boundsCenter) = Vu0::Add(Vu0::Q(self->origin), Vu0::Q(scaled));
}

// Links the record to the record found for key (0x2C when key is -1) and invalidates its packet if
// it was found.
void LinkRangeRecord(RangeRecord* self, s32 key)
{
    AnimRecord* found = FindAnimRecord(key != -1 ? key : 0x2C);
    self->link = found;
    if (found)
        InvalidateRangeRecordPacket(self);
}

// True when both near and far ranges are set (not negative).
s32 HasRangeRecordRanges(RangeRecord* p)
{
    s32 r = 0;
    if (0.0f <= p->nearRange && 0.0f <= p->farRange)
        r = 1;
    return r;
}

// Stores the near range; the far range takes the same value while it is unset (negative).
// Invalidates the packet.
void StoreRangeRecordNear(RangeRecord* p, f32 v)
{
    p->nearRange = v;
    if (p->farRange < 0.0f)
        p->farRange = v;
    InvalidateRangeRecordPacket(p);
}

// Stores the far range; the near range takes the same value while it is unset (negative).
// Invalidates the packet.
void StoreRangeRecordFar(RangeRecord* o, f32 v)
{
    o->farRange = v;
    if (o->nearRange < 0.0f) {
        o->nearRange = v;
    }
    InvalidateRangeRecordPacket(o);
}

// Two floats within 1e-4 of each other, as an inline function of its own: retail sets the
// tolerance again before each of a vector's three tests, where the constant written at each call
// is shared by CSE in one saved register (SetRangeRecordPosition, SetRangeRecordDirection).
static inline s32 IsNearlyEqual(f32 a, f32 b)
{
    return AreFloatsNearlyEqual(a, b, 0.0001f);
}

// Sets the record's position (v10) if the new one differs in any component, then recomputes its
// bounds and invalidates its cached packet.
void SetRangeRecordPosition(RangeRecord* self, Vec4* v)
{
    u128 a = Vu0::Q(self->origin);
    u128 b = Vu0::Q(*v);
    s32 same = IsNearlyEqual(Vu0::ToFloatMoved(a), Vu0::ToFloatMoved(b))
        && IsNearlyEqual(Vu0::ToFloatY(a), Vu0::ToFloatY(b))
        && IsNearlyEqual(Vu0::ToFloatZ(a), Vu0::ToFloatZ(b));
    if (!same) {
        self->origin = *v;
        UpdateRangeRecordBounds(self);
        InvalidateRangeRecordPacket(self);
    }
}

// Sets the record's direction (v20) if the new one differs in any component, then recomputes its
// bounds and invalidates its cached packet.
void SetRangeRecordDirection(RangeRecord* self, Vec4* v)
{
    u128 a = Vu0::Q(self->direction);
    u128 b = Vu0::Q(*v);
    s32 same = IsNearlyEqual(Vu0::ToFloatMoved(a), Vu0::ToFloatMoved(b))
        && IsNearlyEqual(Vu0::ToFloatY(a), Vu0::ToFloatY(b))
        && IsNearlyEqual(Vu0::ToFloatZ(a), Vu0::ToFloatZ(b));
    if (!same) {
        self->direction = *v;
        UpdateRangeRecordBounds(self);
        InvalidateRangeRecordPacket(self);
    }
}

// Stores the inner distance, updates the record's bounds and invalidates the packet.
void StoreRangeRecordInner(RangeRecord* o, f32 v)
{
    o->innerDistance = v;
    UpdateRangeRecordBounds(o);
    InvalidateRangeRecordPacket(o);
}

// Stores the outer distance, updates the record's bounds and invalidates the packet.
void StoreRangeRecordOuter(RangeRecord* o, f32 v)
{
    o->outerDistance = v;
    UpdateRangeRecordBounds(o);
    InvalidateRangeRecordPacket(o);
}

// Sets the near and far ranges to tan(s/2) times the inner and outer distances, where s is an angle
// in degrees (s times pi/360 is the half angle in radians), and invalidates the packet.
void ScaleRangeRecordByAngle(RangeRecord* o, f32 s)
{
    f32 t = Tangent(s * 0.00872664712f);
    o->nearRange = t * o->innerDistance;
    o->farRange = t * o->outerDistance;
    InvalidateRangeRecordPacket(o);
}

// Stores a vector at 0x30 and invalidates the packet.
void StoreRangeRecordVector(RangeRecord* self, Quad16* src)
{
    *(Quad16*)&self->upHint = *src;
    InvalidateRangeRecordPacket(self);
}

// True when the record passes the camera's mask (as in QueueRangeRecordPacket) and its link's kind
// is 2 for bit 1 of bits or 3 for bit 2.
s32 RangeRecordMatchesKinds(RangeRecord* self, u32 bits)
{
    s32 r = 0;
    if (self->link != 0) {
        u32 flags = self->link->maskC;
        Camera* g = g_camera;
        u32 mask = g->areaMask;
        s32 ok = 0;
        if ((flags & 0x10000000) != 0 || (mask & flags) == mask) {
            ok = 1;
        }
        if (ok != 0) {
            if (((bits & 1) != 0 && self->link->kind == 2) || ((bits & 2) != 0 && self->link->kind == 3)) {
                r = 1;
            }
        }
    }
    return r;
}

// Collider filter: accepts a collider without flag bit 43 that has face starts.
s32 IsRangeRecordBodyCandidate(void* context, Collider* collider)
{
    s32 r = 0;
    if ((collider->colliderFlags & (1UL << 43)) == 0) {
        r = collider->faceStarts != 0;
    }
    return r;
}

// Each frame gathers the colliders within halfLength of the record's centre and, for each one hit
// by the segment from the inner to the outer distance along the record's direction, registers the
// record as an owner (up to four per slot) in the slots of that face's draw parts whose kinds
// match. Slots are reset when their stamp differs from the clock time.
void UpdateRangeRecord(RangeRecord* self, f32 dt)
{
    Vec4 innerPoint;
    Vec4 outerPoint;
    s32 count;
    Collider** list;
    PushBackMemoryMark();
    GatherCollidersInSphere(g_currentWorld, 0, self->halfLength, &self->boundsCenter, (s32 (*)(void*, Collider*))IsRangeRecordBodyCandidate, 0, &count, &list);
    // The segment the record covers, from its inner to its outer distance
    if (count != 0) {
        *(Vu0::Vec*)&innerPoint = Vu0::MulAddX(Vu0::Vec::Of(self->origin), Vu0::Vec::Of(self->direction), Vu0::Vec::ScalarAt(self->innerDistance));
        *(Vu0::Vec*)&outerPoint = Vu0::MulAddX(Vu0::Vec::Of(self->origin), Vu0::Vec::Of(self->direction), Vu0::Vec::ScalarAt(self->outerDistance));
    }
    MeshHit hit;
    // For each face the segment crosses, add the record to the owners of the matching parts
    for (s32 i = 0; i < count; i++) {
        Collider* obj = list[i];
        if (CollectTreeNodeSpans(obj->tree.nodes, &innerPoint, &outerPoint, 0, 1, (ColliderSpan*)&hit) != 0) {
            if (hit.entryFace != 0) {
                s32 face = ((u8*)hit.entryFace - (u8*)obj->meshCopy.faces) >> 5;
                s32 end = obj->faceStarts[face + 1];
                for (s32 j = obj->faceStarts[face]; j < end; j++) {
                    RangeFacePair* pair = (RangeFacePair*)obj->refs + j;
                    ModelPart* part = (ModelPart*)obj->drawParts + pair->part;
                    if (RangeRecordMatchesKinds(self, part->flags) != 0) {
                        RangePartState* state = (RangePartState*)obj->partStates + pair->part;
                        RangeSlot* slot = state->slots + pair->slot;
                        if (slot->stamp != g_gameClock.time) {
                            slot->stamp = g_gameClock.time;
                            slot->count = 0;
                        }
                        if ((u32)slot->count >= 4) {
                            goto done;
                        }
                        slot->owners[slot->count] = self;
                        slot->count++;
                    }
                }
            }
        }
    }
done:
    PopBackMemoryMark();
}

// When the linked object is visible to the camera, builds the draw packet of a range record: the
// animation entry's draw plus a uniform block with the view-projection matrix of the record's slab
// (orthographic when nearRange equals farRange, else perspective from the inner and outer
// distances), the near, far and clip depths and four halved size bytes of the link.
void BuildRangeRecordPacket(RangeRecord* self)
{
    if (self->link != 0) {
        Camera* g = g_camera;
        s32 bits = self->link->maskC;
        s32 need = g->areaMask;
        s32 ok = 0;
        if ((bits & 0x10000000) != 0 || (need & bits) == need) {
            ok = 1;
        }
        if (ok != 0) {
            PacketWriter pw;
            FrameTarget spare;
            Vec4 pos;
            Mat3 basis;
            Mat4A proj;
            Vec4 axis;
            RangeUniforms* p;
            // A VIF packet in the record's own block: the uniforms, the linked mesh's upload
            // and the range microprogram
            InitPacketWriter(&pw);
            FrameTarget* dst = self->meshQueueEntry;
            if (dst == 0) {
                dst = &spare;
            }
            UsePacketBufferMemory(&pw, 0x20, self->packetBlock);
            ReserveVifUnpack(&pw, 0xC, 6, 0x16, 0, (u8**)&p);
            AnimRecordEntry* ents = self->link->ents;
            ReserveVifUnpack(&pw, 0xC, ents->type, 0x1C, &dst->count, &dst->dstAddr);
            dst->value = ents->addr;
            dst->flag = 0;
            SubmitMeshQueueEntry(dst);
            WriteVifMscal(&pw, g_rangeRecordProgram);
            WriteVifFlushE(&pw);
            DetachPacketBuffer(&pw, (u32*)&self->packetValid, 0);
            // The slab's camera: an orthographic box for equal ranges, else a perspective
            // from the apex
            axis = self->direction;
            BuildBasisFromXAndZHint(&axis, &self->upHint, &basis);
            if (AreFloatsNearlyEqual(self->nearRange, self->farRange, 0.0001f) != 0) {
                pos = self->origin;
                InitIdentityMatrix((Mat4*)&proj);
                f32 half = 0.5f;
                f32 q = half / self->nearRange;
                proj.m[0][0] = q;
                proj.m[1][1] = q;
                proj.m[3][0] = half;
                proj.m[3][1] = half;
                p->nearZ = -3.40282347e+38f;
                p->farZ = 3.40282347e+38f;
                p->clipZ = self->innerDistance - g_rangeRecordClipMargin;
            } else {
                f32 k = (self->farRange * self->innerDistance - self->nearRange * self->outerDistance) / (self->farRange - self->nearRange);
                f32 lo = self->innerDistance - k;
                Vu0::Set(pos, Vu0::MulAddX(Vu0::Q(self->origin), Vu0::Q(axis), Vu0::Scalar(k)));
                f32 hi = self->outerDistance - k;
                BuildProjectionMatrix((Mat4*)&proj, 0.5f / (self->nearRange / lo), 0.5f / (self->nearRange / lo), 0.5f, 0.5f, lo, hi);
                if (lo < hi) {
                    p->nearZ = lo;
                    p->farZ = hi;
                } else {
                    p->nearZ = hi;
                    p->farZ = lo;
                }
                p->clipZ = p->nearZ - g_rangeRecordClipMargin;
            }
            // The uniforms: the view-projection matrix and the link's halved size bytes
            BuildViewProjectionMatrix((f32*)&pos, (f32*)&basis, &proj, (Quad16*)self->viewProjection);
            CopyMemory(p, self->viewProjection, 0x40);
            for (s32 i = 0; i < 4; i++) {
                p->sizes[i] = ((((u8*)self->link) + i)[4] + 1) >> 1;
            }
        }
    }
}

// Draws a range record if its link's mask passes the camera's (bit 0x10000000 or all of the
// camera's bits): builds its packet when it has none and appends a reference to it to the VIF
// packet.
void QueueRangeRecordPacket(RangeRecord* self)
{
    if (self->link != 0) {
        Camera* c = g_camera;
        s32 bits = self->link->maskC;
        s32 need = c->areaMask;
        s32 drawn = 0;
        if ((bits & 0x10000000) != 0) {
            goto set;
        }
        if ((need & bits) != need) {
            goto skip;
        }
    set:
        drawn = 1;
    skip:
        if (drawn != 0) {
            // Build the packet the first time, then call it from the frame's VIF packet
            if (self->packetValid == 0) {
                BuildRangeRecordPacket(self);
                if (self->packetValid == 0) {
                    goto done;
                }
            }
            PacketWriter* g = &g_vifPacketWriter;
            u64 hi = (u64)(u32)self->packetBlock << 32;
            u64 v = (u64)(s64)(self->packetValid | 0x40000000) | hi;
            *(u64*)g->cur = v;
            g->cur = g->cur + 0x10;
        }
    }
done:
    ;
}

ASM_FUNC(func_001B26F8);

// Collects into out, up to max, the range records of the world's list 0x1C00 whose range reaches
// the sphere at center of the given radius; *outCount gets how many.
void CollectRangeRecordsInReach(World* self, void* center, s32 max, s32* outCount, RangeRecord** out, f32 radius)
{
    ListFrame frame;
    s32 count = 0;
    RangeRecord* node;
    for (node = (RangeRecord*)self->rangeRecords.head; node != 0; node = node->next) {
        if (RangeRecordReachesSphere(node, center, radius) == 0) {
            continue;
        }
        if (count < max) {
            *out = node;
            out++;
            count++;
        } else {
            break;
        }
    }
    *outCount = count;
}

// Loads a path-curve object: creates its curve from the stream's first byte, lets the curve read
// its own data from the stream and then reads the property records.
void LoadPathCurveObject(PathCurveObject* self, BufferedStream* stream)
{
    PathCurve* p = CreatePathCurve(ReadBufferedU8(stream));
    self->curve = p;
    void (*fn)(PathCurve* self, BufferedStream* stream) = p->vt->read;
    if (fn != 0) {
        fn(p, stream);
    }
    ReadPropertyRecords(self, stream);
}

// Gives the object a new parent. The path curve is told (its method at +4) the transforms of the
// old and the new parent, with the identity standing for none, so it can convert its points between
// the two frames; then the object is reparented.
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* other)
{
    Mat4A a;
    Mat4A b;
    PathCurve* h;
    if (self->parent) {
        BuildMatrixFromRotationAndTranslation(&((PlacedObject*)self->parent)->worldPos, &((PlacedObject*)self->parent)->worldRot, &a);
    } else {
        a = g_identityMatrix4.m;
    }
    if (other) {
        BuildMatrixFromRotationAndTranslation(&((PlacedObject*)other)->worldPos, &((PlacedObject*)other)->worldRot, &b);
    } else {
        b = g_identityMatrix4.m;
    }
    h = self->curve;
    if (h->vt->transformPoints) {
        h->vt->transformPoints(h, &a, &b);
    }
    ReparentObject(self, other);
}
