// SPDX-License-Identifier: CC0-1.0
// The trail ring (trail_ring.h) and the ribbon drawn through it: a triangle strip of two vertices a point.
#include "common.h"
#include "camera.h"
#include "shapes.h"
#include "vertex_batch.h"
#include "value_range.h"
#include "game_clock.h"
#include "deferred_request.h"
#include "vu0.h"
#include "trail_ring.h"
#include "group_marker.h"
#include "scalar_math.h"
#include "mul_rotation.h"
#include "functions/group_marker.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/packet_writer.h"
#include "functions/trail_ribbon.h"
#include "functions/game_progress.h"
#include "functions/camera.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "libm.h"

// The texture coordinates of a point's outer and inner vertices.
Point2 g_trailOuterTexCoord = { 0.0f, 1.0f };
Point2 g_trailInnerTexCoord[2] = { { 0.0f, 0.0f } };

// Empties the trail.
void ResetTrailRing(TrailRing* self)
{
    self->next = 0;
    self->oldest = 0;
}

// A turn of more than this (radians) since the last point is filled in with a point per this much of it.
#define TRAIL_TURN_STEP 0.2f
#define TRAIL_TURN_STEPS_PER_RADIAN 5.0f

// Fills point, the next free one of the ring, dropping the oldest when the ring is full.
static inline void PushTrailPoint(TrailRing* self, TrailPoint* point, f32 alpha, Vec4* edgePoints)
{
    point->time = g_gameClock.time;
    point->alpha = alpha;
    point->outerEdge = edgePoints[0];
    point->innerEdge = edgePoints[1];
    if ((u32)++self->next >= TRAIL_RING_SIZE) {
        self->next = 0;
    }
    if (self->next == self->oldest) {
        if ((u32)++self->oldest >= TRAIL_RING_SIZE) {
            self->oldest = 0;
        }
    }
}

// Adds the target's place this frame to the trail: at pos and rot, or where it is when null. The faster its
// edges move, the more opaque the point; spinRate (radians a second) adds a spin that the target's motion
// does not show, and breakTrail leaves a gap in the ribbon.
void AddTrailPoint(TrailRing* self, Vec4* pos, Mat3* rot, s32 breakTrail, f32 spinRate, f32 dt)
{
    Vec4 edgePoints[2];
    Vec4 edgeMotion[2];
    TrailPoint* point;
    s32 i;
    f32 speed;
    f32 alpha;
    if (!self->batchMode || !self->target || dt == 0.0f) {
        return;
    }
    if (!pos) {
        pos = &self->target->worldPos;
    }
    if (!rot) {
        rot = &self->target->worldRot;
    }
    for (i = 0; i < self->edgeCount; i++) {
        Vu0::Q(edgePoints[i]) = Vu0::Rotate(*rot, Vu0::Q(self->edgeOffsets[i]));
        Vu0::Q(edgePoints[i]) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(edgePoints[i]));
        ComputeObjectMotionInFrame(self->target, self->target->root, &edgePoints[i], &edgeMotion[i], NULL, NULL, NULL);
    }
    // The speed of the faster edge (none for a single edge with no spread), and what the spin adds.
    if (self->edgeCount == 1) {
        speed = Vu0::ToFloatFromGpr(Vu0::Length(Vu0::Q(edgeMotion[0])));
        edgePoints[1] = edgePoints[0];
        if (self->edgeSpread == 0.0f) {
            speed = 0.0f;
        }
    } else {
        speed = Greater(Vu0::ToFloatFromGpr(Vu0::Length(Vu0::Q(edgeMotion[0]))), Vu0::ToFloatFromGpr(Vu0::Length(Vu0::Q(edgeMotion[1]))));
    }
    if (spinRate != 0.0f) {
        f32 reach = 0.0f;
        for (i = 0; i < self->edgeCount; i++) {
            reach = MaxF(Vu0::ToFloat(Vu0::Length(Vu0::Q(self->edgeOffsets[i]))), reach);
        }
        speed += spinRate * reach;
    }
    // One invisible point is enough to end a stretch of ribbon.
    if (breakTrail == 0) {
        alpha = g_unitRange.Clamp(self->speedAlpha.Eval(speed));
    } else {
        alpha = 0.0f;
    }
    if (alpha != 0.0f || (self->oldest != self->next &&
                          self->points[(self->next + TRAIL_RING_SIZE - 1) & (TRAIL_RING_SIZE - 1)].alpha != 0.0f)) {
        if (self->edgeSpread > 0.0f) {
            f32 spread = self->edgeSpread;
            Vu0::Q(edgePoints[0]) = Vu0::MulAddX(Vu0::Q(edgePoints[0]), Vu0::Q(g_camera->up), Vu0::Scalar(spread));
            Vu0::Q(edgePoints[1]) = Vu0::MulAddX(Vu0::Q(edgePoints[1]), Vu0::Q(g_camera->up), Vu0::Scalar(-spread));
        }
        // A sharp turn since the last point is filled in, so that the ribbon curves.
        Mat3 turn;
        Vec4 axis;
        f32 angle;
        MultiplyTransposedByMatrix3x3(&self->lastRot, rot, &turn);
        MatrixToAxisAngle(&turn, &angle, &axis);
        if (fabsf(angle) > TRAIL_TURN_STEP && self->oldest != self->next) {
            s32 steps = (s32)(fabsf(angle) * TRAIL_TURN_STEPS_PER_RADIAN) + 1;
            Mat3 stepRot = self->lastRot;
            Mat3 nextRot;
            Vec4 stepPos;
            Vec4 posStep;
            f32 stepCount = (f32)steps;
            BuildAxisAngleMatrix(&axis, angle / stepCount, &turn);
            stepPos = self->lastPos;
            f32 negShare = -1.0f / stepCount;
            f32 share = 1.0f / stepCount;
            u128 shareScalar = Vu0::Scalar(share);
            u128 end = Vu0::Q(*pos);
            Vu0::Q(posStep) = Vu0::MulXSum(end, shareScalar, Vu0::Q(stepPos), Vu0::Scalar(negShare));
            for (s32 step = 0; step < steps; step++) {
                MulRotation(&nextRot, turn, stepRot);
                stepRot = nextRot;
                Vu0::Q(stepPos) = Vu0::Add(Vu0::Q(stepPos), Vu0::Q(posStep));
                for (i = 0; i < self->edgeCount; i++) {
                    Vu0::Q(edgePoints[i]) = Vu0::Rotate(stepRot, Vu0::Q(self->edgeOffsets[i]));
                    Vu0::Q(edgePoints[i]) = Vu0::Add(Vu0::Q(stepPos), Vu0::Q(edgePoints[i]));
                }
                point = &self->points[self->next];
                PushTrailPoint(self, point, alpha, edgePoints);
            }
        } else {
            point = &self->points[self->next];
            PushTrailPoint(self, point, alpha, edgePoints);
        }
    }
    self->lastPos = *pos;
    self->lastRot = *rot;
}

// Queues the ribbon's draw with the translucent objects, by the target's depth in the camera's view.
void QueueTrailRibbonDraw(TrailRing* self, u8* cameraObject)
{
    DeferredRequest request;
    Vec4 toTarget;
    Camera* camera = (Camera*)cameraObject;
    s32 count = self->next - self->oldest;
    if (count < 0) {
        count += TRAIL_RING_SIZE;
    }
    if (count >= 2) {
        FillMemory(&request, 0, sizeof(DeferredRequest));
        request.callback = DrawTrailRibbon;
        request.group = DRAW_GROUP_TRANSLUCENT;
        Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(self->target->worldPos), Vu0::Q(camera->position));
        request.depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(toTarget), Vu0::Q(camera->forward)));
        request.block.outerFade = 1.0f;
        request.trail = self;
        QueueDeferredRequest(&request);
    }
}

// Draws the ribbon from its oldest point.
void DrawTrailRibbon(DeferredRequest* self)
{
    TrailRing* ring = self->trail;
    s32 firstVisible = -1;
    u32 stride = sizeof(TrailPoint);
    VertexBatch batch;
    Rgba color;
    Rgba vertexColor;
    color.word = 0xFFFFFFFF;
    BeginDmaTag(&g_vifPacketWriter);
    batch.cullBackfaces = 0;
    SetVertexBatchTransform(&batch, &g_zeroVector, &g_identityMatrix);
    SetVertexBatchMaterial(&batch, ring->batchMode);
    SelectVertexBatchLights(&batch, &g_zeroVector, ring->target->boundRadius);
    u32 index = ring->oldest;
    while (index != ring->next) {
        f32 invisible = 0.0f;
        TrailPoint* point = (TrailPoint*)((u8*)ring->points + index * stride);
        f32 age = g_gameClock.time - point->time;
        f32 ageFade = g_unitRange.Clamp(ring->ageAlpha.Eval(age));
        f32 alpha = self->block.outerFade * point->alpha * ageFade;
        if (invisible < alpha) {
            f32 alphaMax = 255.0f;
            alpha *= alphaMax;
            if (firstVisible < 0) {
                firstVisible = index;
            }
            color.a = (s32)alpha;
        } else {
            color.a = 0;
        }
        SetVertexTexCoord(&batch, &g_trailOuterTexCoord);
        index++;
        vertexColor = color;
        SetVertexColor(&batch, &vertexColor);
        SetVertexPosition(&batch, (Vec3*)&point->outerEdge);
        AddVertex(&batch, 0);
        color.a = (s32)((f32)color.a * ring->edgeAlphaScale);
        SetVertexTexCoord(&batch, g_trailInnerTexCoord);
        vertexColor = color;
        SetVertexColor(&batch, &vertexColor);
        SetVertexPosition(&batch, (Vec3*)&point->innerEdge);
        AddVertex(&batch, 0);
        if (index >= TRAIL_RING_SIZE) {
            index = 0;
        }
    }
    // The points faded out are dropped from the ring.
    if (firstVisible >= 0) {
        ring->oldest = firstVisible;
    } else {
        ring->oldest = ring->next;
    }
    FlushVertexBatch(&batch);
    CloseDmaTag(&g_vifPacketWriter);
}
