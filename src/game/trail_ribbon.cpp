// SPDX-License-Identifier: CC0-1.0
// The file from 0x1C29E8 to 0x1C3390 (its .data from 0x274998, the ribbon's texture coordinates,
// layout/us/files.tsv): the trail ring (TrailRing, trail_ring.h), which keeps the last placements of
// two edge points of a target (the cane's swing, BlendPlayerPose), and the ribbon drawn through
// them: a vertex batch of two vertices a point, fading with the point's age, queued in the
// translucent draw group. Its name is ours, after its role.
#include "common.h"
#include "asm_func.h"
#include "packet_writer.h"
#include "globals.h"
#include "shapes.h"
#include "vertex_batch.h"
#include "value_range.h"
#include "game_clock.h"
#include "treasure_chest.h"
#include "deferred_request.h"
#include "vu0.h"
#include "trail_ring.h"
#include "group_marker.h"
#include "functions/group_marker.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/packet_writer.h"
#include "functions/trail_ribbon.h"
#include "functions/game_progress.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// The object that draws a trail: an alpha scale at +0x50 and its ring at +0x60.
struct TrailOwner {
    u8 pad0[0x50];
    f32 alphaScale;
    u8 pad54[0xC];
    TrailRing* ring;
};

// The texture coordinates of a point's two vertices: (0, 1.0f) for the first edge, (0, 0) for
// the second (the second array is 16 zero bytes).
u8 g_trailEdgeTexCoord[8] = { 0, 0, 0, 0, 0, 0, 0x80, 0x3F };
u8 g_trailZeroTexCoord[16] = { 0 };

// Empties the trail's ring buffer (both ends back to 0).
void ResetTrailRing(TrailRing* self)
{
    self->next = 0;
    self->oldest = 0;
}

// A point's frame as AddTrailPoint steps it from the last placement to the new one.
struct TrailFrame { Mat3 rot; Vec4 pos; };

// A turn of more than this (radians, about 11 degrees) since the last point is filled in with
// one point per this much of the turn.
#define TRAIL_TURN_STEP 0.2f
#define TRAIL_TURN_STEPS_PER_RADIAN 5.0f

// The larger of two floats.
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// Stores a point (its two edges, its alpha and the time now) at point, the ring's next slot; when the
// ring is full the oldest point is dropped.
static inline void PushTrailPoint(TrailRing* self, TrailPoint* point, f32 alpha, Vec4* edgePoints)
{
    point->time = g_gameClock.time;
    point->alpha = alpha;
    Vu0::Q(point->firstEdge) = Vu0::Q(edgePoints[0]);
    Vu0::Q(point->secondEdge) = Vu0::Q(edgePoints[1]);
    if ((u32)++self->next >= TRAIL_RING_SIZE)
        self->next = 0;
    if (self->next == self->oldest) {
        if ((u32)++self->oldest >= TRAIL_RING_SIZE)
            self->oldest = 0;
    }
}

// Adds a point to the trail ring of a target object: the trail's edge offsets are turned by mat
// (the target's frame by default) and added to pos, the motion of each edge in the target's root
// frame gives the speed, and the speed sets the point's alpha and width; nothing is done without a
// batch mode, a target or a time step. Each frame the trail is on (BlendPlayerPose for the cane).
void AddTrailPoint(TrailRing* self, Vec4* pos, Mat3* mat, s32 hidden, f32 scale, f32 dt)
{
    Vec4 edgePoints[2];
    Vec4 edgeMotion[2];
    TrailPoint* point;
    s32 i;
    f32 speed;
    f32 alpha;
    if (self->batchMode == 0 || self->target == 0 || dt == 0.0f)
        return;
    if (pos == 0)
        pos = &self->target->worldPos;
    if (mat == 0)
        mat = &self->target->worldRot;
    // The edges' places and their motion.
    for (i = 0; i < self->edgeCount; i++) {
        Vu0::Q(edgePoints[i]) = Vu0::Rotate(*mat, Vu0::Q(self->edgeOffsets[i]));
        Vu0::Q(edgePoints[i]) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(edgePoints[i]));
        ComputeObjectMotionInFrame(self->target, self->target->root, &edgePoints[i], &edgeMotion[i], 0, 0, 0);
    }
    // The speed: the faster edge's, or the one edge's (none when it has no spread), plus scale
    // times the reach of the edges.
    if (self->edgeCount == 1) {
        f32 edgeSpeed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(edgeMotion[0])));
        edgePoints[1] = edgePoints[0];
        speed = edgeSpeed;
        if (self->edgeSpread == 0.0f)
            speed = 0.0f;
    } else {
        speed = MaxF(Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(edgeMotion[0]))), Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(edgeMotion[1]))));
    }
    if (scale != 0.0f) {
        f32 reach = 0.0f;
        for (i = 0; i < self->edgeCount; i++)
            reach = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->edgeOffsets[i]))) >? reach;
        speed += scale * reach;
    }
    // The point's alpha follows the speed (none while hidden); a run of invisible points is not
    // stored past the first.
    if (hidden == 0)
        alpha = g_unitRange.Clamp(self->speedAlpha.Eval(speed));
    else
        alpha = 0.0f;
    if (alpha != 0.0f || (self->oldest != self->next &&
                          self->elems[(self->next + TRAIL_RING_SIZE - 1) & (TRAIL_RING_SIZE - 1)].alpha != 0.0f)) {
        // A spread pushes the two edges apart along the camera's third axis, so that a single edge
        // still makes a ribbon.
        if (0.0f < self->edgeSpread) {
            f32 spread = self->edgeSpread;
            Vu0::Q(edgePoints[0]) = Vu0::MulAddX(Vu0::Q(edgePoints[0]), Vu0::Q(g_camera->rotationRow2), Vu0::Scalar(spread));
            Vu0::Q(edgePoints[1]) = Vu0::MulAddX(Vu0::Q(edgePoints[1]), Vu0::Q(g_camera->rotationRow2), Vu0::Scalar(-spread));
        }
        // A sharp turn since the last point is filled in with points along the turn, so that the
        // ribbon curves; otherwise one point.
        Mat3 turn;
        Vec4 axis;
        f32 angle;
        MultiplyTransposedByMatrix3x3(&self->lastRot, mat, &turn);
        MatrixToAxisAngle(&turn, &angle, &axis);
        if (TRAIL_TURN_STEP < __builtin_fabsf(angle) && self->oldest != self->next) {
            s32 steps = (s32)(__builtin_fabsf(angle) * TRAIL_TURN_STEPS_PER_RADIAN) + 1;
            f32 stepCount;
            s32 step;
            Mat3 stepRot = self->lastRot;
            TrailFrame frame;
            Vec4 posStep;
            stepCount = (f32)steps;
            // turn becomes one step's rotation; the position moves a straight share each step.
            BuildAxisAngleMatrix(&axis, angle / stepCount, &turn);
            Vu0::Q(frame.pos) = Vu0::Q(self->lastPos);
            f32 negShare = -1.0f / stepCount;
            f32 share = 1.0f / stepCount;
            u128 shareScalar = Vu0::Scalar(share);
            u128 end = Vu0::Q(*pos);
            Vu0::Q(posStep) = Vu0::MulXSum(end, shareScalar, Vu0::Q(frame.pos), Vu0::Scalar(negShare));
            for (step = 0; step < steps; step++) {
                Mat3 nextRot;
                Mat3 frameRot;
                Vu0::Q(nextRot.r[0]) = Vu0::Q(frameRot.r[0]) = Vu0::RotateRows(Vu0::Q(turn.r[0]), Vu0::Q(turn.r[1]), Vu0::Q(turn.r[2]), Vu0::Q(stepRot.r[0]));
                Vu0::Q(nextRot.r[1]) = Vu0::Q(frameRot.r[1]) = Vu0::RotateRows(Vu0::Q(turn.r[0]), Vu0::Q(turn.r[1]), Vu0::Q(turn.r[2]), Vu0::Q(stepRot.r[1]));
                Vu0::Q(nextRot.r[2]) = Vu0::Q(frameRot.r[2]) = Vu0::RotateRows(Vu0::Q(turn.r[0]), Vu0::Q(turn.r[1]), Vu0::Q(turn.r[2]), Vu0::Q(stepRot.r[2]));
                frame.rot = frameRot;
                stepRot = nextRot;
                Vu0::Q(frame.pos) = Vu0::Add(Vu0::Q(frame.pos), Vu0::Q(posStep));
                for (i = 0; i < self->edgeCount; i++) {
                    Vu0::Q(edgePoints[i]) = Vu0::Rotate(stepRot, Vu0::Q(self->edgeOffsets[i]));
                    Vu0::Q(edgePoints[i]) = Vu0::Add(Vu0::Q(frame.pos), Vu0::Q(edgePoints[i]));
                }
                point = &self->elems[self->next];
                PushTrailPoint(self, point, alpha, edgePoints);
            }
        } else {
            point = &self->elems[self->next];
            PushTrailPoint(self, point, alpha, edgePoints);
        }
    }
    // The placement the next point's turn is measured from.
    self->lastPos = *pos;
    self->lastRot = *mat;
}

// Queues the ribbon draw (DrawTrailRibbon) as a deferred request sorted by the target's distance
// along the camera's view; nothing when the ring holds fewer than 2 points. DrawPlayer calls it
// while the cane trail is on.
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
        request.callback = (void*)DrawTrailRibbon;
        // The translucent group, drawn farthest first (BucketDeferredRequests).
        request.group = DRAW_GROUP_TRANSLUCENT;
        Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(self->target->worldPos), Vu0::Q(camera->position));
        request.depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(toTarget), Vu0::Q(camera->rotation)));
        // The transform block's outer fade (its word at 0x50 of the request) is 1 (DrawTrailRibbon itself does not read it).
        request.block.outerFade = 1.0f;
        request.arg = self;
        QueueDeferredRequest(&request);
    }
}

// Draws the trail as a ribbon (the deferred request QueueTrailRibbonDraw queued): starts a vertex
// batch with the ring's batch mode and the target's lights, then goes through the ring's points
// from the oldest, giving each vertex a color whose alpha falls with its age (seconds since it
// was added), and flushes the batch.
void DrawTrailRibbon(TrailOwner* self)
{
    VertexBatch batch;
    Rgba4 color;
    Rgba4 vertexColor;
    TrailRing* ring = self->ring;
    s32 firstVisible = -1;
    u32 stride = sizeof(TrailPoint);
    u32 index;
    InitVertexBatch(&batch);
    *(u32*)&color = 0xFFFFFFFF; // white
    BeginDmaTag(&g_vifPacketWriter);
    batch.cullBackfaces = 0;
    SetVertexBatchTransform(&batch, ((u8*)&g_zeroVector), (u8*)&g_identityMatrix);
    SetVertexBatchMode(&batch, (u8*)ring->batchMode);
    SelectVertexBatchLights(&batch, ((u8*)&g_zeroVector), ring->target->boundRadius);
    // Two vertices a point, from the oldest: the first edge at the point's faded alpha (texture
    // v 1), the second edge further faded (v 0).
    index = ring->oldest;
    if (index != ring->next) {
        do {
            f32 invisible = 0.0f;
            TrailPoint* point = (TrailPoint*)((u8*)ring->elems + index * stride);
            f32 age = g_gameClock.time - point->time;
            f32 ageFade = g_unitRange.Clamp(ring->ageAlpha.Eval(age));
            f32 alpha = self->alphaScale * point->alpha * ageFade;
            if (invisible < alpha) {
                f32 alphaMax = 255.0f;
                alpha = alpha * alphaMax;
                if (firstVisible < 0)
                    firstVisible = index;
                color.a = (s32)alpha;
            } else {
                color.a = 0;
            }
            SetVertexTexCoord(&batch, (U64P*)g_trailEdgeTexCoord);
            index++;
            vertexColor = color;
            SetVertexColor(&batch, &vertexColor);
            SetVertexPosition(&batch, (Vec3*)point->firstEdge);
            AddVertex(&batch, 0);
            color.a = (s32)((f32)color.a * ring->edgeAlphaScale);
            SetVertexTexCoord(&batch, (U64P*)g_trailZeroTexCoord);
            vertexColor = color;
            SetVertexColor(&batch, &vertexColor);
            SetVertexPosition(&batch, (Vec3*)point->secondEdge);
            AddVertex(&batch, 0);
            if (index >= TRAIL_RING_SIZE)
                index = 0;
        } while (index != ring->next);
    }
    // The points before the first visible one are dropped from the ring.
    if (firstVisible >= 0)
        ring->oldest = firstVisible;
    else
        ring->oldest = ring->next;
    FlushVertexBatch(&batch);
    CloseDmaTag(&g_vifPacketWriter);
    DestroyVertexBatch(&batch, 2);
}
