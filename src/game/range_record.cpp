// SPDX-License-Identifier: CC0-1.0
// Range records (include/range_record.h): a slab of space between an inner and an outer distance
// along a direction, drawn with the range microprogram over the parts of the colliders it crosses;
// its bounds, its owner slots on draw parts and its VIF packet. The file ends with two methods of
// the path-curve object.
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
#include "functions/packet_writer.h"
#include "functions/pose_source.h"
#include "functions/range_record.h"
#include "functions/texture_upload.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "math_constants.h"

struct RangeSlot {
    u8 pad00[0x18];
    f32 stamp;
    s32 count;
    RangeRecord* owners[4];
};
struct RangePartState { s32 mask; RangeSlot* slots; u8 pad08[0x28 - 8]; };
struct RangeFacePair { s32 part; s32 slot; };

// What the range record's first unpack holds: the view-projection matrix, the link's color bytes
// halved, and the near and far planes of the range with the clip below the near one.
struct RangeUniforms {
    u8 viewProjection[0x40];
    s32 color[4];
    f32 nearZ;
    f32 farZ;
    u8 pad58[4];
    f32 clipZ;
};

extern s32 g_meshQueueCount;
extern u8 g_rangeRecordProgram[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 Tangent(f32 x);

// The anim record a range record links when it has none of its own (LinkRangeRecord's key -1).
#define RANGE_RECORD_DEFAULT_KEY 0x2C
// The ranges PrepareRangeRecord gives a record that has none.
#define RANGE_RECORD_DEFAULT_NEAR 100.0f
#define RANGE_RECORD_DEFAULT_FAR 400.0f
// The tolerance under which two ranges or coordinates count as equal.
#define RANGE_RECORD_EPSILON 0.0001f
// The owners a RangeSlot holds in one frame.
#define RANGE_SLOT_MAX_OWNERS 4
// ModelPart::flags: the kinds of range record link (AnimRecord::kind) that reach the part: kind 2
// (blended) and kind 3 (brightened), anim_record.cpp's ANIM_RECORD_BLENDED and _BRIGHTENED.
#define MODEL_PART_RANGE_BLENDED 0x1
#define MODEL_PART_RANGE_BRIGHTENED 0x2
// The range record packet: the uniforms (six quadwords of 32-bit words) at VU1 address 0x16 and
// the linked mesh's data at 0x1C, then the range microprogram.
#define RANGE_VU_UNIFORMS 0x16
#define RANGE_VU_UNIFORM_QUADS 6
#define RANGE_VU_MESH 0x1C

// True when the record's link is drawn in the camera's current area: every area, or every bit of
// the camera's area mask.
static inline s32 IsRangeLinkInCameraArea(u32 linkMask, u32 areaMask)
{
    s32 visible = 0;
    if ((linkMask & ANIM_RECORD_ALL_AREAS) != 0 || (areaMask & linkMask) == areaMask) {
        visible = 1;
    }
    return visible;
}

// The depth the range microprogram clips at, this far in front of the slab's near depth.
f32 g_rangeRecordClipMargin = 50.0f;

// Sets up a range record: no near or far range yet, pointed down -z with y up, inner and outer
// distances 100 and 400, and no texture object.
void InitRangeRecord(RangeRecord* self)
{
    self->nearRange = -1.0f;
    self->farRange = -1.0f;
    self->upHint = g_unitYVector;
    self->innerDistance = 100.0f;
    self->outerDistance = 400.0f;
    self->textureObjectId = -1;
    Vu0::Q(self->direction) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-1.0f));
}

// Prepares a range record for drawing: links it to the default record if unlinked, gives it the
// default near and far ranges when it has none, and unless its link is drawn in every area
// reserves a cleared entry in the mesh queue while the queue has room.
void PrepareRangeRecord(RangeRecord* self)
{
    if (self->link == 0) {
        LinkRangeRecord(self, RANGE_RECORD_DEFAULT_KEY);
    }
    if (HasRangeRecordRanges(self) == 0) {
        StoreRangeRecordNear(self, RANGE_RECORD_DEFAULT_NEAR);
        StoreRangeRecordFar(self, RANGE_RECORD_DEFAULT_FAR);
    }
    if ((self->link->maskC & ANIM_RECORD_ALL_AREAS) == 0) {
        s32 queued = g_meshQueueCount;
        if (queued < MESH_QUEUE_CAPACITY) {
            FrameTarget* entry = &g_meshQueueEntries[queued];
            self->meshQueueEntry = entry;
            g_meshQueueCount = queued + 1;
            FillMemory(entry, 0, sizeof(FrameTarget));
        }
    }
}

// Marks the record's drawing packet as not built, so QueueRangeRecordPacket builds it again.
void InvalidateRangeRecordPacket(RangeRecord* self)
{
    self->packetQuads = 0;
}

// Recomputes the sphere around the record's slab (the part of its direction from innerDistance to
// outerDistance, nearRange and farRange wide on each side there): boundsCenter on the axis and
// boundsRadius. For equal ranges the center is halfway along and the radius half the length, which
// leaves the slab's corners outside. Otherwise the slab is a frustum slice, and the code follows
// the sphere through both rims, centered where the perpendicular bisector of the side meets the
// axis, but it takes the side's slope as farRange / (outer - inner) where the side's is
// (farRange - nearRange) / (outer - inner): the radius reaches the outer rim, and the inner rim lies
// outside by more the larger nearRange is (computed from the code: inner 100, outer 400, ranges 20
// and 80 give radius 154.5 with the inner rim 169.0 from the center; ranges 1 and 80, 160.4 and
// 160.9).
void UpdateRangeRecordBounds(RangeRecord* self)
{
    Vec4 scaled;
    f32 half;
    f32 centerDistance;
    // Equal ranges: a box, its sphere centered halfway between the inner and outer distances
    if (AreFloatsNearlyEqual(self->nearRange, self->farRange, RANGE_RECORD_EPSILON)) {
        half = (__builtin_fabsf(self->outerDistance - self->innerDistance)) * 0.5f;
        centerDistance = self->innerDistance + half;
        self->boundsRadius = half;
    } else {
        // A frustum slice: the apex where the sides meet, then the sphere through the side's points
        // at the inner and outer distances, taking the side's slope as farRange / span (see above)
        f32 inner = self->innerDistance;
        f32 farRange = self->farRange;
        f32 outer = self->outerDistance;
        f32 nearRange = self->nearRange;
        f32 originFromApex = (inner * farRange - outer * nearRange) / (nearRange - farRange);
        f32 span = outer - inner;
        f32 innerFromApex = inner + originFromApex;
        f32 outerFromApex = outer + originFromApex;
        f32 slant = Fpu::Sqrt(span * span + farRange * farRange);
        f32 innerSlant = innerFromApex * slant / span;
        f32 midSlant = innerSlant + slant * 0.5f;
        f32 centerFromApex = innerSlant * midSlant / innerFromApex;
        half = Fpu::Sqrt((outerFromApex - centerFromApex) * (outerFromApex - centerFromApex) + farRange * farRange);
        centerDistance = centerFromApex - originFromApex;
        self->boundsRadius = half;
    }
    Vu0::Q(scaled) = Vu0::MulX(Vu0::Q(self->direction), Vu0::Scalar(centerDistance));
    Vu0::Q(self->boundsCenter) = Vu0::Add(Vu0::Q(self->origin), Vu0::Q(scaled));
}

// Links the record to the anim record found for key (the default one when key is -1) and
// invalidates its packet if it was found.
void LinkRangeRecord(RangeRecord* self, s32 key)
{
    AnimRecord* found = FindAnimRecord(key != -1 ? key : RANGE_RECORD_DEFAULT_KEY);
    self->link = found;
    if (found)
        InvalidateRangeRecordPacket(self);
}

// True when both near and far ranges are set (not negative).
s32 HasRangeRecordRanges(RangeRecord* self)
{
    s32 hasRanges = 0;
    if (0.0f <= self->nearRange && 0.0f <= self->farRange)
        hasRanges = 1;
    return hasRanges;
}

// Stores the near range; the far range takes the same value while it is unset (negative).
// Invalidates the packet.
void StoreRangeRecordNear(RangeRecord* self, f32 range)
{
    self->nearRange = range;
    if (self->farRange < 0.0f)
        self->farRange = range;
    InvalidateRangeRecordPacket(self);
}

// Stores the far range; the near range takes the same value while it is unset (negative).
// Invalidates the packet.
void StoreRangeRecordFar(RangeRecord* self, f32 range)
{
    self->farRange = range;
    if (self->nearRange < 0.0f) {
        self->nearRange = range;
    }
    InvalidateRangeRecordPacket(self);
}

// Two floats within RANGE_RECORD_EPSILON of each other (one component of a position or direction).
static inline s32 IsNearlyEqual(f32 a, f32 b)
{
    return AreFloatsNearlyEqual(a, b, RANGE_RECORD_EPSILON);
}

// Sets the record's position (origin) if the new one differs in any component, then recomputes its
// bounds and invalidates its cached packet.
void SetRangeRecordPosition(RangeRecord* self, Vec4* value)
{
    u128 current = Vu0::Q(self->origin);
    u128 next = Vu0::Q(*value);
    s32 same = IsNearlyEqual(Vu0::ToFloatMoved(current), Vu0::ToFloatMoved(next))
        && IsNearlyEqual(Vu0::ToFloatY(current), Vu0::ToFloatY(next))
        && IsNearlyEqual(Vu0::ToFloatZ(current), Vu0::ToFloatZ(next));
    if (!same) {
        self->origin = *value;
        UpdateRangeRecordBounds(self);
        InvalidateRangeRecordPacket(self);
    }
}

// Sets the record's direction if the new one differs in any component, then recomputes its
// bounds and invalidates its cached packet.
void SetRangeRecordDirection(RangeRecord* self, Vec4* value)
{
    u128 current = Vu0::Q(self->direction);
    u128 next = Vu0::Q(*value);
    s32 same = IsNearlyEqual(Vu0::ToFloatMoved(current), Vu0::ToFloatMoved(next))
        && IsNearlyEqual(Vu0::ToFloatY(current), Vu0::ToFloatY(next))
        && IsNearlyEqual(Vu0::ToFloatZ(current), Vu0::ToFloatZ(next));
    if (!same) {
        self->direction = *value;
        UpdateRangeRecordBounds(self);
        InvalidateRangeRecordPacket(self);
    }
}

// Stores the inner distance, updates the record's bounds and invalidates the packet.
void StoreRangeRecordInner(RangeRecord* self, f32 distance)
{
    self->innerDistance = distance;
    UpdateRangeRecordBounds(self);
    InvalidateRangeRecordPacket(self);
}

// Stores the outer distance, updates the record's bounds and invalidates the packet.
void StoreRangeRecordOuter(RangeRecord* self, f32 distance)
{
    self->outerDistance = distance;
    UpdateRangeRecordBounds(self);
    InvalidateRangeRecordPacket(self);
}

// Sets the near and far ranges from a cone of the given angle in degrees: tan(angle / 2) times the
// inner and outer distances; invalidates the packet.
void ScaleRangeRecordByAngle(RangeRecord* self, f32 angle)
{
    f32 halfTangent = Tangent(angle * HALF_RADIANS_PER_DEGREE);
    self->nearRange = halfTangent * self->innerDistance;
    self->farRange = halfTangent * self->outerDistance;
    InvalidateRangeRecordPacket(self);
}

// Stores the up hint of the record's basis and invalidates the packet.
void StoreRangeRecordVector(RangeRecord* self, Quad16* src)
{
    *(Quad16*)&self->upHint = *src;
    InvalidateRangeRecordPacket(self);
}

// True when the record's link is drawn in the camera's area and its kind is one the part's flags
// take (MODEL_PART_RANGE_BLENDED or _BRIGHTENED).
s32 RangeRecordMatchesKinds(RangeRecord* self, u32 partFlags)
{
    s32 matches = 0;
    if (self->link != 0) {
        if (IsRangeLinkInCameraArea(self->link->maskC, g_camera->areaMask)) {
            if (((partFlags & MODEL_PART_RANGE_BLENDED) != 0 && self->link->kind == 2) || ((partFlags & MODEL_PART_RANGE_BRIGHTENED) != 0 && self->link->kind == 3)) {
                matches = 1;
            }
        }
    }
    return matches;
}

// Collider filter of UpdateRangeRecord: a part that queries may touch and whose faces lead to
// draw parts (it has face starts).
s32 IsRangeRecordBodyCandidate(void* context, Collider* collider)
{
    s32 accepted = 0;
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) == 0) {
        accepted = collider->faceStarts != 0;
    }
    return accepted;
}

// Each frame gathers the colliders within boundsRadius of the record's center and, for each one hit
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
    GatherCollidersInSphere(g_currentWorld, 0, self->boundsRadius, &self->boundsCenter, (s32 (*)(void*, Collider*))IsRangeRecordBodyCandidate, 0, &count, &list);
    // The segment the record covers, from its inner to its outer distance
    if (count != 0) {
        Vu0::Q(innerPoint) = Vu0::MulAddX(Vu0::Vec::Of(self->origin), Vu0::Vec::Of(self->direction), Vu0::Vec::ScalarAt(self->innerDistance)).q;
        *(Vu0::Vec*)&outerPoint = Vu0::MulAddX(Vu0::Vec::Of(self->origin), Vu0::Vec::Of(self->direction), Vu0::Vec::ScalarAt(self->outerDistance));
    }
    MeshHit hit;
    // For each face the segment crosses, add the record to the owners of the matching parts
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (CollectTreeNodeSpans(collider->tree.nodes, &innerPoint, &outerPoint, 0, 1, (ColliderSpan*)&hit) != 0) {
            if (hit.entryFace != 0) {
                s32 face = hit.entryFace - (MeshFace*)collider->meshCopy.faces;
                s32 end = collider->faceStarts[face + 1];
                for (s32 j = collider->faceStarts[face]; j < end; j++) {
                    RangeFacePair* pair = (RangeFacePair*)collider->refs + j;
                    ModelPart* part = (ModelPart*)collider->drawParts + pair->part;
                    if (RangeRecordMatchesKinds(self, part->flags) != 0) {
                        RangePartState* state = (RangePartState*)collider->partStates + pair->part;
                        RangeSlot* slot = state->slots + pair->slot;
                        if (slot->stamp != g_gameClock.time) {
                            slot->stamp = g_gameClock.time;
                            slot->count = 0;
                        }
                        if ((u32)slot->count >= RANGE_SLOT_MAX_OWNERS) {
                            goto done; // a full slot ends the update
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

// When its link is drawn in the camera's area, builds the draw packet of a range record (called by
// QueueRangeRecordPacket when the packet must be built again): a VIF packet that unpacks a uniform
// block and the link's mesh data and runs the range microprogram. The uniforms hold the
// view-projection matrix of the record's slab (orthographic when nearRange equals farRange, else a
// perspective from the apex where its sides meet), the near, far and clip depths and the link's
// color halved.
void BuildRangeRecordPacket(RangeRecord* self)
{
    if (self->link != 0) {
        if (IsRangeLinkInCameraArea(self->link->maskC, g_camera->areaMask)) {
            PacketWriter packet;
            FrameTarget spareEntry;
            Vec4 eye;
            Mat3 basis;
            Mat4A projection;
            Vec4 axis;
            RangeUniforms* uniforms;
            // A VIF packet in the record's own block: the uniforms, the linked mesh's data (copied
            // through its mesh queue entry, or a spare one) and the range microprogram
            InitPacketWriter(&packet);
            FrameTarget* meshEntry = self->meshQueueEntry;
            if (meshEntry == 0) {
                meshEntry = &spareEntry;
            }
            UsePacketBufferMemory(&packet, sizeof(self->packetBlock) / 16, self->packetBlock);
            ReserveVifUnpack(&packet, VIF_UNPACK_V4_32, RANGE_VU_UNIFORM_QUADS, RANGE_VU_UNIFORMS, 0, (u8**)&uniforms);
            AnimRecordEntry* mesh = self->link->ents;
            ReserveVifUnpack(&packet, VIF_UNPACK_V4_32, mesh->type, RANGE_VU_MESH, &meshEntry->count, &meshEntry->dstAddr);
            meshEntry->value = mesh->addr;
            meshEntry->flag = 0;
            SubmitMeshQueueEntry(meshEntry);
            WriteVifMscal(&packet, g_rangeRecordProgram);
            WriteVifFlushE(&packet);
            DetachPacketBuffer(&packet, (u32*)&self->packetQuads, 0);
            // The slab's camera: an orthographic box for equal ranges, else a perspective
            // from the apex
            axis = self->direction;
            BuildBasisFromXAndZHint(&axis, &self->upHint, &basis);
            if (AreFloatsNearlyEqual(self->nearRange, self->farRange, RANGE_RECORD_EPSILON) != 0) {
                // The box: x and y scaled by the range into 0..1 around the center, every depth
                eye = self->origin;
                InitIdentityMatrix((Mat4*)&projection);
                f32 scale = 0.5f / self->nearRange;
                projection.m[0][0] = scale;
                projection.m[1][1] = scale;
                projection.m[3][0] = 0.5f;
                projection.m[3][1] = 0.5f;
                uniforms->nearZ = -F32_MAX;
                uniforms->farZ = F32_MAX;
                uniforms->clipZ = self->innerDistance - g_rangeRecordClipMargin;
            } else {
                // The perspective from the apex, apexDistance along the direction from the origin
                // (behind it when negative), its sides mapped to 0 and 1 across
                f32 apexDistance = (self->farRange * self->innerDistance - self->nearRange * self->outerDistance) / (self->farRange - self->nearRange);
                f32 innerDepth = self->innerDistance - apexDistance;
                Vu0::Set(eye, Vu0::MulAddX(Vu0::Q(self->origin), Vu0::Q(axis), Vu0::Scalar(apexDistance)));
                f32 outerDepth = self->outerDistance - apexDistance;
                BuildProjectionMatrix((Mat4*)&projection, 0.5f / (self->nearRange / innerDepth), 0.5f / (self->nearRange / innerDepth), 0.5f, 0.5f, innerDepth, outerDepth);
                if (innerDepth < outerDepth) {
                    uniforms->nearZ = innerDepth;
                    uniforms->farZ = outerDepth;
                } else {
                    uniforms->nearZ = outerDepth;
                    uniforms->farZ = innerDepth;
                }
                uniforms->clipZ = uniforms->nearZ - g_rangeRecordClipMargin;
            }
            // The uniforms: the view-projection matrix and the link's color, halved (rounded)
            BuildViewProjectionMatrix((f32*)&eye, (f32*)&basis, &projection, (Quad16*)self->viewProjection);
            CopyMemory(uniforms, self->viewProjection, sizeof(self->viewProjection));
            for (s32 i = 0; i < 4; i++) {
                uniforms->color[i] = (self->link->rangeColor[i] + 1) >> 1;
            }
        }
    }
}

// Draws a range record if its link is drawn in the camera's area: builds its packet when it has
// none and appends a reference to it to the frame's VIF packet.
void QueueRangeRecordPacket(RangeRecord* self)
{
    if (self->link != 0) {
        if (IsRangeLinkInCameraArea(self->link->maskC, g_camera->areaMask)) {
            // Build the packet the first time, then call it from the frame's VIF packet
            if (self->packetQuads == 0) {
                BuildRangeRecordPacket(self);
                if (self->packetQuads == 0) {
                    return;
                }
            }
            // A DMA REFS tag: the packet's quadwords, read from the record's block.
            *(u64*)g_vifPacketWriter.cur = (u64)(s64)(self->packetQuads | DMA_TAG_REFS) | (u64)(u32)self->packetBlock << 32;
            g_vifPacketWriter.cur += 16;
        }
    }
}

// Whether a point lies outside the sphere of the given center and radius.
static inline s32 IsPointBeyondSphere(const void* point, const Vec4* center, f32 radius)
{
    return radius * radius < Vu0::ToFloatMoved(Vu0::SelfDot(Vu0::Sub(Vu0::Q(*(const Vec4*)point), Vu0::Q(*center))));
}

// Whether a range record drawn in the camera's area reaches the sphere at center: the sphere's
// center lies within radius plus the record's boundsRadius of its boundsCenter.
s32 RangeRecordReachesSphere(RangeRecord* node, void* center, f32 radius)
{
    if (node->link == 0 || !IsRangeLinkInCameraArea(node->link->maskC, g_camera->areaMask)) {
        return 0;
    }
    s32 reaches = 1;
    if (IsPointBeyondSphere(center, &node->boundsCenter, radius + node->boundsRadius)) {
        reaches = 0;
    }
    return reaches;
}

// Collects into out, up to max, the world's range records in use whose range reaches the sphere at
// center of the given radius; *outCount gets how many.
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
    PathCurve* curve = CreatePathCurve(ReadBufferedU8(stream));
    self->curve = curve;
    void (*read)(PathCurve* self, BufferedStream* stream) = curve->vt->read;
    if (read != 0) {
        read(curve, stream);
    }
    ReadPropertyRecords(self, stream);
}

// Gives the object a new parent. The path curve is told (its method at +4) the transforms of the
// old and the new parent, with the identity standing for none; then the object is reparented. The
// curves' methods (TransformPathCurvePoints, TransformSplinePathPoints) move each point p to
// p new^-1 old (row vectors). For points kept in the parent's frame, keeping their world place
// would take p old new^-1; the two agree when the two transforms commute (as when neither parent
// is rotated).
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* newParent)
{
    Mat4A oldFrame;
    Mat4A newFrame;
    PathCurve* curve;
    if (self->parent) {
        BuildMatrixFromRotationAndTranslation(&((PlacedObject*)self->parent)->worldPos, &((PlacedObject*)self->parent)->worldRot, &oldFrame);
    } else {
        oldFrame = g_identityMatrix4.m;
    }
    if (newParent) {
        BuildMatrixFromRotationAndTranslation(&((PlacedObject*)newParent)->worldPos, &((PlacedObject*)newParent)->worldRot, &newFrame);
    } else {
        newFrame = g_identityMatrix4.m;
    }
    curve = self->curve;
    if (curve->vt->transformPoints) {
        curve->vt->transformPoints(curve, &oldFrame, &newFrame);
    }
    ReparentObject(self, newParent);
}
