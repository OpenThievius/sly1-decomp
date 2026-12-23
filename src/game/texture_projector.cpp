// SPDX-License-Identifier: CC0-1.0
// Texture projectors (texture_projector.h): the slab of space one covers and its bounds, the model strips
// it reaches and its draw packet, which draws those strips again with the projected image. The file
// ends with two methods of the path-curve object.
#include "common.h"
#include "fpu.h"
#include "vu0.h"
#include "path_curve_object.h"
#include "world.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "list_iter.h"
#include "shapes.h"
#include "camera.h"
#include "texture_projector.h"
#include "model_part.h"
#include "collider.h"
#include "game_clock.h"
#include "material.h"
#include "mesh_collision.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/packet_writer.h"
#include "functions/pose_source.h"
#include "functions/texture_projector.h"
#include "functions/texture_upload.h"
#include "functions/world.h"
#include "functions/switch.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "vif_unpack.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "functions/tangent.h"
#include "math_constants.h"
#include "vu_programs.h"
#include "libm.h"
#include "object_finder.h"

// The projector microprogram's parameters. nearZ and farZ are the slab's depths: the image stretches
// from its edge past them, and nothing nearer than clipZ gets any.
struct ProjectorUniforms {
    u8 viewProjection[64];
    s32 color[4];
    f32 nearZ;
    f32 farZ;
    u8 reserved[4];
    f32 clipZ;
};

// The image of a projector that names none: the round drop shadow every level has.
#define PROJECTOR_DEFAULT_IMAGE 0x2C
// The size of a projector that is given none.
#define PROJECTOR_DEFAULT_NEAR_HALF_WIDTH 100.0f
#define PROJECTOR_DEFAULT_FAR_HALF_WIDTH 400.0f
// The tolerance under which two half-widths or coordinates count as equal.
#define PROJECTOR_EPSILON 0.0001f
// Where the draw packet unpacks to in VU1 data memory: the parameters, then the image's GS set-up.
#define PROJECTOR_VU_UNIFORMS 0x16
#define PROJECTOR_VU_UNIFORM_QUADWORDS 6
#define PROJECTOR_VU_IMAGE 0x1C

// How far in front of its near end a projector still draws.
f32 g_projectorClipMargin = 50.0f;

// Sets up a projector pointing straight down, its size still unset.
void InitTextureProjector(TextureProjector* self)
{
    self->nearHalfWidth = -1.0f;
    self->farHalfWidth = -1.0f;
    self->up = g_unitYVector;
    self->nearDistance = 100.0f;
    self->farDistance = 400.0f;
    self->shadowCasterId = OBJECT_ID_NONE;
    Vu0::Q(self->direction) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-1.0f));
}

// Gives a projector the default image and size where it has none, and a packet copy when its image is
// loaded in some areas only, so that the packet follows the image's place in GS memory.
void PrepareTextureProjector(TextureProjector* self)
{
    if (!self->image) {
        SetTextureProjectorImage(self, PROJECTOR_DEFAULT_IMAGE);
    }
    if (!HasTextureProjectorSize(self)) {
        SetTextureProjectorNearHalfWidth(self, PROJECTOR_DEFAULT_NEAR_HALF_WIDTH);
        SetTextureProjectorFarHalfWidth(self, PROJECTOR_DEFAULT_FAR_HALF_WIDTH);
    }
    if ((self->image->imageMask & IMAGE_MASK_RESIDENT) == 0) {
        if (g_packetCopyCount < PACKET_COPY_CAPACITY) {
            self->imageCopy = &g_packetCopies[g_packetCopyCount++];
            FillMemory(self->imageCopy, 0, sizeof(PacketCopy));
        }
    }
}

// Drops the packet, so that QueueTextureProjectorPacket builds it again.
void InvalidateTextureProjectorPacket(TextureProjector* self)
{
    self->packetQuadwords = 0;
}

// Recomputes the sphere around the slab, centered on its axis. A straight slab gets the sphere through
// the middle of both ends, which leaves its corners outside. A widening or narrowing one gets the
// sphere through both rims, centered where the perpendicular bisector of the side meets the axis.
// Bug: the side's slope leaves out nearHalfWidth, so the near rim sticks out of the sphere a little.
void UpdateTextureProjectorBounds(TextureProjector* self)
{
    Vec4 toCenter;
    f32 radius;
    f32 centerDistance;
    if (AreFloatsNearlyEqual(self->nearHalfWidth, self->farHalfWidth, PROJECTOR_EPSILON)) {
        radius = fabsf(self->farDistance - self->nearDistance) * 0.5f;
        centerDistance = self->nearDistance + radius;
        self->boundsRadius = radius;
    } else {
        // Distances from the apex, the point on the axis where the sides meet
        f32 nearDistance = self->nearDistance;
        f32 farHalfWidth = self->farHalfWidth;
        f32 farDistance = self->farDistance;
        f32 nearHalfWidth = self->nearHalfWidth;
        f32 originFromApex = (nearDistance * farHalfWidth - farDistance * nearHalfWidth) / (nearHalfWidth - farHalfWidth);
        f32 length = farDistance - nearDistance;
        f32 nearFromApex = nearDistance + originFromApex;
        f32 farFromApex = farDistance + originFromApex;
        f32 slant = Fpu::Sqrt(length * length + farHalfWidth * farHalfWidth);
        f32 nearSlant = nearFromApex * slant / length;
        f32 midSlant = nearSlant + slant * 0.5f;
        f32 centerFromApex = nearSlant * midSlant / nearFromApex;
        radius = Fpu::Sqrt((farFromApex - centerFromApex) * (farFromApex - centerFromApex) + farHalfWidth * farHalfWidth);
        centerDistance = centerFromApex - originFromApex;
        self->boundsRadius = radius;
    }
    Vu0::Q(toCenter) = Vu0::MulX(Vu0::Q(self->direction), Vu0::Scalar(centerDistance));
    Vu0::Q(self->boundsCenter) = Vu0::Add(Vu0::Q(self->origin), Vu0::Q(toCenter));
}

// Sets the image by its key (OBJECT_ID_NONE: the default shadow).
void SetTextureProjectorImage(TextureProjector* self, s32 key)
{
    self->image = FindMaterial(key != OBJECT_ID_NONE ? key : PROJECTOR_DEFAULT_IMAGE);
    if (self->image) {
        InvalidateTextureProjectorPacket(self);
    }
}

// Returns whether both half-widths are set.
s32 HasTextureProjectorSize(TextureProjector* self)
{
    return self->nearHalfWidth >= 0.0f && self->farHalfWidth >= 0.0f;
}

// Sets the near end's half-width, and the far end's too while that is unset.
// Bug: the bounds are not recomputed, so they stay those of the old widths until the projector moves, turns or
// gets a new near or far distance. The next function and SetTextureProjectorAngle do the same.
void SetTextureProjectorNearHalfWidth(TextureProjector* self, f32 halfWidth)
{
    self->nearHalfWidth = halfWidth;
    if (self->farHalfWidth < 0.0f) {
        self->farHalfWidth = halfWidth;
    }
    InvalidateTextureProjectorPacket(self);
}

// Sets the far end's half-width, and the near end's too while that is unset.
void SetTextureProjectorFarHalfWidth(TextureProjector* self, f32 halfWidth)
{
    self->farHalfWidth = halfWidth;
    if (self->nearHalfWidth < 0.0f) {
        self->nearHalfWidth = halfWidth;
    }
    InvalidateTextureProjectorPacket(self);
}

// Returns whether two vectors agree in x, y and z within PROJECTOR_EPSILON.
static inline s32 AreVectorsNearlyEqual(const Vec4& a, const Vec4& b)
{
    u128 first = Vu0::Q(a);
    u128 second = Vu0::Q(b);
    return AreFloatsNearlyEqual(Vu0::ToFpuFloat(first), Vu0::ToFpuFloat(second), PROJECTOR_EPSILON)
        && AreFloatsNearlyEqual(Vu0::ToFloatY(first), Vu0::ToFloatY(second), PROJECTOR_EPSILON)
        && AreFloatsNearlyEqual(Vu0::ToFloatZ(first), Vu0::ToFloatZ(second), PROJECTOR_EPSILON);
}

// Moves the projector; one that has not moved keeps its packet.
void SetTextureProjectorPosition(TextureProjector* self, Vec4* position)
{
    if (!AreVectorsNearlyEqual(self->origin, *position)) {
        self->origin = *position;
        UpdateTextureProjectorBounds(self);
        InvalidateTextureProjectorPacket(self);
    }
}

// Turns the projector; one that has not turned keeps its packet.
void SetTextureProjectorDirection(TextureProjector* self, Vec4* direction)
{
    if (!AreVectorsNearlyEqual(self->direction, *direction)) {
        self->direction = *direction;
        UpdateTextureProjectorBounds(self);
        InvalidateTextureProjectorPacket(self);
    }
}

// Sets how far from the projector its image starts.
void SetTextureProjectorNearDistance(TextureProjector* self, f32 distance)
{
    self->nearDistance = distance;
    UpdateTextureProjectorBounds(self);
    InvalidateTextureProjectorPacket(self);
}

// Sets how far from the projector its image ends.
void SetTextureProjectorFarDistance(TextureProjector* self, f32 distance)
{
    self->farDistance = distance;
    UpdateTextureProjectorBounds(self);
    InvalidateTextureProjectorPacket(self);
}

// Sets both half-widths from the full angle, in degrees, the projector's cone opens to.
void SetTextureProjectorAngle(TextureProjector* self, f32 angle)
{
    f32 halfTangent = Tangent(angle * HALF_RADIANS_PER_DEGREE);
    self->nearHalfWidth = halfTangent * self->nearDistance;
    self->farHalfWidth = halfTangent * self->farDistance;
    InvalidateTextureProjectorPacket(self);
}

// Sets which way the image's top points.
void SetTextureProjectorUp(TextureProjector* self, const Vec4* up)
{
    self->up = *up;
    InvalidateTextureProjectorPacket(self);
}

// Returns whether the image is loaded and the part receives its kind.
s32 DoesTextureProjectorAffectPart(TextureProjector* self, u32 partFlags)
{
    return self->image && IsMaterialInAreas(self->image, g_camera->areaMask)
        && (((partFlags & MODEL_PART_RECEIVES_SHADOWS) != 0 && self->image->kind == MATERIAL_KIND_PROJECTED_SHADOW)
            || ((partFlags & MODEL_PART_RECEIVES_PROJECTED_LIGHT) != 0 && self->image->kind == MATERIAL_KIND_PROJECTED_LIGHT));
}

// Collider filter: accepts a collider whose faces lead to the model strips drawn there.
s32 IsTextureProjectorSurface(void* context, Collider* collider)
{
    return (collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) == 0 && collider->faceStarts != NULL;
}

// Finds the surfaces the projector falls on: for each collider its axis enters, adds it to this frame's
// projectors of the strips drawn at the face hit. The first strip that has no room left ends the search.
static inline void AddProjectorToStrips(TextureProjector* self)
{
    s32 colliderCount;
    Collider** colliders;
    GatherCollidersInSphere(g_currentWorld, NULL, self->boundsRadius, &self->boundsCenter, IsTextureProjectorSurface, NULL,
                            &colliderCount, &colliders);
    Vec4 nearPoint;
    Vec4 farPoint;
    if (colliderCount != 0) {
        Vu0::Q(nearPoint) = Vu0::MulAddX(Vu0::Vec::Of(self->origin), Vu0::Vec::Of(self->direction),
                                         Vu0::Vec::LoadScalar(self->nearDistance)).q;
        Vu0::V(farPoint) = Vu0::MulAddX(Vu0::Vec::Of(self->origin), Vu0::Vec::Of(self->direction),
                                        Vu0::Vec::LoadScalar(self->farDistance));
    }
    ColliderSpan hit;
    for (s32 i = 0; i < colliderCount; i++) {
        Collider* collider = colliders[i];
        if (CollectFaceTreeSpans(collider->tree.nodes, &nearPoint, &farPoint, NULL, 1, &hit) != 0 && hit.entryFace) {
            s32 face = hit.entryFace - collider->meshCopy.faces;
            s32 end = collider->faceStarts[face + 1];
            for (s32 j = collider->faceStarts[face]; j < end; j++) {
                FaceStripRef* ref = &collider->faceStrips[j];
                ModelPart* part = &collider->model.parts[ref->part];
                if (DoesTextureProjectorAffectPart(self, part->flags) != 0) {
                    ModelPartState* state = &collider->model.partStates[ref->part];
                    StripDrawCache* strip = &state->strips[ref->strip];
                    if (strip->projectorTime != g_gameClock.time) {
                        strip->projectorTime = g_gameClock.time;
                        strip->projectorCount = 0;
                    }
                    if ((u32)strip->projectorCount >= STRIP_PROJECTOR_CAPACITY) {
                        return;
                    }
                    strip->projectors[strip->projectorCount] = self;
                    strip->projectorCount++;
                }
            }
        }
    }
}

// Lists the projector on the strips its image falls on this frame.
void UpdateTextureProjector(TextureProjector* self, f32 dt)
{
    PushBackMemoryMark();
    AddProjectorToStrips(self);
    PopBackMemoryMark();
}

// Builds the draw packet, unless the image is not loaded: it unpacks the projector's parameters and the
// image's GS set-up and runs the projector microprogram. A straight slab projects orthographically, any
// other in perspective from the apex where its sides meet.
void BuildTextureProjectorPacket(TextureProjector* self)
{
    if (!self->image || !IsMaterialInAreas(self->image, g_camera->areaMask)) {
        return;
    }
    VifWriter packet;
    ProjectorUniforms* uniforms;
    PacketCopy spareCopy;
    PacketCopy* imageCopy = self->imageCopy ? self->imageCopy : &spareCopy;
    UsePacketBufferMemory(&packet, sizeof(self->packet) / 16, self->packet);
    ReserveVifUnpack(&packet, VIF_UNPACK_V4_32, PROJECTOR_VU_UNIFORM_QUADWORDS, PROJECTOR_VU_UNIFORMS, NULL, &uniforms);
    MaterialPass* imageSetup = self->image->passes;
    ReserveVifUnpack(&packet, VIF_UNPACK_V4_32, imageSetup->frameQuadwords, PROJECTOR_VU_IMAGE, &imageCopy->size,
                     &imageCopy->dstAddr);
    imageCopy->source = (u8*)imageSetup->frames;
    imageCopy->vertexCount = 0;
    MakePacketCopy(imageCopy);
    WriteVifMscal(&packet, g_textureProjectorProgram);
    WriteVifFlushE(&packet);
    DetachPacketBuffer(&packet, &self->packetQuadwords, NULL);
    Vec4 eye;
    Mat3 basis;
    Mat4A projection;
    Vec4 axis = self->direction;
    BuildBasisFromXAndZHint(&axis, &self->up, &basis);
    if (AreFloatsNearlyEqual(self->nearHalfWidth, self->farHalfWidth, PROJECTOR_EPSILON) != 0) {
        // The slab's width onto 0 to 1 around the axis, at every depth
        eye = self->origin;
        InitIdentityMatrix(&projection);
        f32 scale = 0.5f / self->nearHalfWidth;
        projection.m[0][0] = scale;
        projection.m[1][1] = scale;
        projection.m[3][0] = 0.5f;
        projection.m[3][1] = 0.5f;
        uniforms->nearZ = -F32_MAX;
        uniforms->farZ = F32_MAX;
        uniforms->clipZ = self->nearDistance - g_projectorClipMargin;
    } else {
        // The apex lies behind the origin when the slab widens and ahead of it when it narrows,
        // which turns the depths negative and swaps them
        f32 apexDistance = (self->farHalfWidth * self->nearDistance - self->nearHalfWidth * self->farDistance)
                         / (self->farHalfWidth - self->nearHalfWidth);
        f32 nearDepth = self->nearDistance - apexDistance;
        Vu0::Set(eye, Vu0::MulAddX(Vu0::Q(self->origin), Vu0::Q(axis), Vu0::Scalar(apexDistance)));
        f32 farDepth = self->farDistance - apexDistance;
        BuildProjectionMatrix(&projection, 0.5f / (self->nearHalfWidth / nearDepth),
                              0.5f / (self->nearHalfWidth / nearDepth), 0.5f, 0.5f, nearDepth, farDepth);
        if (nearDepth < farDepth) {
            uniforms->nearZ = nearDepth;
            uniforms->farZ = farDepth;
        } else {
            uniforms->nearZ = farDepth;
            uniforms->farZ = nearDepth;
        }
        uniforms->clipZ = uniforms->nearZ - g_projectorClipMargin;
    }
    BuildViewProjectionMatrix(&eye, &basis, &projection, &self->viewProjection);
    CopyMemory(uniforms, &self->viewProjection, sizeof(self->viewProjection));
    for (s32 i = 0; i < 4; i++) {
        uniforms->color[i] = (self->image->color[i] + 1) >> 1;
    }
}

// Draws the projected image over the strip just drawn, unless the image is not loaded: refers the
// frame's VIF packet to the projector's own, built first when something changed.
void QueueTextureProjectorPacket(TextureProjector* self)
{
    if (self->image && IsMaterialInAreas(self->image, g_camera->areaMask)) {
        if (self->packetQuadwords == 0) {
            BuildTextureProjectorPacket(self);
            if (self->packetQuadwords == 0) {
                return;
            }
        }
        *(u64*)g_vifPacketWriter.cur = (u64)(s64)(self->packetQuadwords | DMA_TAG_REFS) | (u64)(u32)self->packet << 32;
        g_vifPacketWriter.cur += 16;
    }
}

// Returns whether a point lies outside a sphere.
static inline s32 IsPointBeyondSphere(const void* point, const Vec4* center, f32 radius)
{
    u128 fromCenter = Vu0::Sub(Vu0::Q(*(const Vec4*)point), Vu0::Q(*center));
    return radius * radius < Vu0::ToFpuFloat(Vu0::Dot(fromCenter, fromCenter));
}

// Returns whether the image is loaded and the projector's bounds touch the sphere.
s32 DoesTextureProjectorReachSphere(TextureProjector* self, void* center, f32 radius)
{
    if (!self->image || !IsMaterialInAreas(self->image, g_camera->areaMask)) {
        return 0;
    }
    s32 reaches = 1;
    if (IsPointBeyondSphere(center, &self->boundsCenter, radius + self->boundsRadius)) {
        reaches = 0;
    }
    return reaches;
}

// Collects into out up to max of the world's projectors that reach the sphere, and sets *outCount to how many.
void CollectTextureProjectorsInReach(World* self, void* center, s32 max, s32* outCount, TextureProjector** out, f32 radius)
{
    ListFrame frame;
    s32 count = 0;
    for (TextureProjector* projector = (TextureProjector*)self->projectors.head; projector; projector = projector->next) {
        if (DoesTextureProjectorReachSphere(projector, center, radius) != 0) {
            if (count < max) {
                *out++ = projector;
                count++;
            } else {
                break;
            }
        }
    }
    *outCount = count;
}

// Loads a path-curve object: its curve's kind and data, then its properties.
void LoadPathCurveObject(PathCurveObject* self, BufferedStream* stream)
{
    PathCurve* curve = CreatePathCurve(ReadStreamU8(stream));
    self->curve = curve;
    if (curve->vt->read) {
        curve->vt->read(curve, stream);
    }
    ReadPropertyRecords(self, stream);
}

// Gives the object a new parent, moving the curve's points, which are kept in the parent's frame, from
// the old parent's frame to the new one's.
// Bug: the curves apply the two transforms in the wrong order, so the points only keep their place in
// the world when the two commute (as when neither parent is rotated).
void ReparentPathCurveObject(PathCurveObject* self, BaseObject* newParent)
{
    Mat4A oldFrame;
    Mat4A newFrame;
    if (self->parent) {
        BuildMatrixFromRotationAndTranslation(&self->parent->worldPos, &self->parent->worldRot, &oldFrame);
    } else {
        oldFrame = g_identityMatrix4.m;
    }
    if (newParent) {
        BuildMatrixFromRotationAndTranslation(&((PlacedObject*)newParent)->worldPos, &((PlacedObject*)newParent)->worldRot,
                                              &newFrame);
    } else {
        newFrame = g_identityMatrix4.m;
    }
    if (self->curve->vt->transformPoints) {
        self->curve->vt->transformPoints(self->curve, &oldFrame, &newFrame);
    }
    ReparentObject(self, newParent);
}
