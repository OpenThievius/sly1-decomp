// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_func.h"
#include "packet_writer.h"
#include "globals.h"
#include "shapes.h"
#include "vertex_batch.h"
#include "value_range.h"
#include "game_clock.h"
#include "hit_target.h"
#include "deferred_request.h"
#include "vu0.h"
#include "trail_ring.h"
#include "functions/group_marker.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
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

// The larger of two floats.
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// Adds a point to the trail ring of a target object: the trail's edge offsets are turned by mat
// (the target's frame by default) and added to pos, the motion of each edge in the target's root
// frame gives the speed, and the speed sets the point's alpha and width; nothing is done without a
// batch mode, a target or a time step.
void AddTrailPoint(TrailRing* self, Vec4* pos, Mat3* mat, s32 flag, f32 scale, f32 dt)
{
    Vec4 pts[2];
    Vec4 motion[2];
    TrailPoint* e;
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
        Vu0::Q(pts[i]) = Vu0::Rotate(*mat, Vu0::Q(self->edgeOffsets[i]));
        Vu0::Q(pts[i]) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(pts[i]));
        ComputeObjectMotionInFrame(self->target, self->target->root, &pts[i], &motion[i], 0, 0, 0);
    }
    // The speed: the faster edge's, or the one edge's (none when it has no spread), plus scale
    // times the reach of the edges.
    if (self->edgeCount == 1) {
        f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(motion[0])));
        pts[1] = pts[0];
        speed = len;
        if (self->edgeSpread == 0.0f)
            speed = 0.0f;
    } else {
        speed = MaxF(Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(motion[0]))), Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(motion[1]))));
    }
    if (scale != 0.0f) {
        f32 m = 0.0f;
        for (i = 0; i < self->edgeCount; i++)
            m = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->edgeOffsets[i]))) >? m;
        speed += scale * m;
    }
    // The point's alpha follows the speed; a run of invisible points is not stored past the first.
    if (flag == 0)
        alpha = g_unitRange.Clamp(self->speedAlpha.Eval(speed));
    else
        alpha = 0.0f;
    if (alpha == 0.0f) {
        if (self->oldest == self->next)
            goto done;
        if (self->elems[(self->next + 0x3F) & 0x3F].alpha == 0.0f)
            goto done;
    }
    // A spread pushes the two edges apart along the camera's third axis, so that a single edge
    // still makes a ribbon.
    if (0.0f < self->edgeSpread) {
        f32 f = self->edgeSpread;
        Vu0::Q(pts[0]) = Vu0::MulAddX(Vu0::Q(pts[0]), Vu0::Q(g_camera->rotationRow2), Vu0::Scalar(f));
        Vu0::Q(pts[1]) = Vu0::MulAddX(Vu0::Q(pts[1]), Vu0::Q(g_camera->rotationRow2), Vu0::Scalar(-f));
    }
    {
        // A turn of more than about 11 degrees since the last point is filled in with points along
        // the turn (one per 0.2 radian), so that the ribbon curves; otherwise one point. The ring
        // keeps the newest 64, dropping the oldest.
        Mat3 step;
        Vec4 axis;
        f32 angle;
        MultiplyMatrices3x3(&self->lastRot, mat, &step);
        MatrixToAxisAngle(&step, &angle, &axis);
        if (0.2f < __builtin_fabsf(angle) && self->oldest != self->next) {
            s32 n = (s32)(__builtin_fabsf(angle) * 5.0f) + 1;
            f32 fn;
            s32 k;
            Mat3 cur = self->lastRot;
            TrailFrame frame;
            Vec4 dp;
            fn = (f32)n;
            BuildAxisAngleMatrix(&axis, angle / fn, &step);
            Vu0::Q(frame.pos) = Vu0::Q(self->lastPos);
            f32 ninv = -1.0f / fn;
            f32 inv = 1.0f / fn;
            u128 invScalar = Vu0::Scalar(inv);
            u128 end = Vu0::Q(*pos);
            Vu0::Q(dp) = Vu0::MulXSum(end, invScalar, Vu0::Q(frame.pos), Vu0::Scalar(ninv));
            for (k = 0; k < n; k++) {
                Mat3 a;
                Mat3 b;
                Vu0::Q(a.r[0]) = Vu0::Q(b.r[0]) = Vu0::RotateRows(Vu0::Q(step.r[0]), Vu0::Q(step.r[1]), Vu0::Q(step.r[2]), Vu0::Q(cur.r[0]));
                Vu0::Q(a.r[1]) = Vu0::Q(b.r[1]) = Vu0::RotateRows(Vu0::Q(step.r[0]), Vu0::Q(step.r[1]), Vu0::Q(step.r[2]), Vu0::Q(cur.r[1]));
                Vu0::Q(a.r[2]) = Vu0::Q(b.r[2]) = Vu0::RotateRows(Vu0::Q(step.r[0]), Vu0::Q(step.r[1]), Vu0::Q(step.r[2]), Vu0::Q(cur.r[2]));
                frame.rot = b;
                cur = a;
                Vu0::Q(frame.pos) = Vu0::Add(Vu0::Q(frame.pos), Vu0::Q(dp));
                for (i = 0; i < self->edgeCount; i++) {
                    Vu0::Q(pts[i]) = Vu0::Rotate(cur, Vu0::Q(self->edgeOffsets[i]));
                    Vu0::Q(pts[i]) = Vu0::Add(Vu0::Q(frame.pos), Vu0::Q(pts[i]));
                }
                e = &self->elems[self->next];
                e->time = g_gameClock.time;
                e->alpha = alpha;
                Vu0::Q(e->firstEdge) = Vu0::Q(pts[0]);
                Vu0::Q(e->secondEdge) = Vu0::Q(pts[1]);
                if ((u32)++self->next >= 0x40)
                    self->next = 0;
                if (self->next == self->oldest) {
                    if ((u32)++self->oldest >= 0x40)
                        self->oldest = 0;
                }
            }
        } else {
            e = &self->elems[self->next];
            e->time = g_gameClock.time;
            e->alpha = alpha;
            Vu0::Q(e->firstEdge) = Vu0::Q(pts[0]);
            Vu0::Q(e->secondEdge) = Vu0::Q(pts[1]);
            if ((u32)++self->next >= 0x40)
                self->next = 0;
            if (self->next == self->oldest) {
                if ((u32)++self->oldest >= 0x40)
                    self->oldest = 0;
            }
        }
    }
done:
    self->lastPos = *pos;
    self->lastRot = *mat;
}

// Queues the ribbon draw (DrawTrailRibbon) as a deferred request sorted by the target's distance
// along the camera's view; nothing when the ring holds fewer than 2 points.
void QueueTrailRibbonDraw(TrailRing* self, u8* cam)
{
    DeferredRequest req;
    Vec4 diff;
    s32 count = self->next - self->oldest;
    if (count < 0) {
        count += 0x40;
    }
    if (count >= 2) {
        FillMemory(&req, 0, sizeof(DeferredRequest));
        req.callback = (void*)DrawTrailRibbon;
        req.group = 0xD;
        Vu0::Q(diff) = Vu0::Sub(Vu0::Q(self->target->worldPos), Vu0::Q(*(Vec4*)(cam + 0x40)));
        req.depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(*(Vec4*)(cam + 0x80))));
        *(f32*)&req.block.q[4] = 1.0f;
        req.arg = self;
        QueueDeferredRequest(&req);
    }
}

// Draws the trail as a ribbon: starts a vertex batch with the ring's batch mode and the target's
// lights, then goes through the ring's points from the oldest, giving each vertex a colour whose
// alpha falls with its age (seconds since it was added), and flushes the batch.
void DrawTrailRibbon(TrailOwner* self)
{
    VertexBatch b;
    Rgba4 c;
    Rgba4 c2;
    TrailRing* r = self->ring;
    s32 none = -1;
    s32 best = none;
    u32 size = sizeof(TrailPoint);
    u32 idx;
    InitVertexBatch(&b);
    *(u32*)&c = 0xFFFFFFFF;
    BeginDmaTag(&g_vifPacketWriter);
    b.f98 = 0;
    SetVertexBatchTransform(&b, ((u8*)&g_zeroVector), (u8*)&g_identityMatrix);
    SetVertexBatchMode(&b, (u8*)r->batchMode);
    SelectVertexBatchLights(&b, ((u8*)&g_zeroVector), r->target->boundRadius);
    // Two vertices a point, from the oldest: the first edge at the point's faded alpha, the second
    // edge further faded.
    idx = r->oldest;
    if (idx != r->next) {
        do {
            f32 zero = 0.0f;
            f32 full = 255.0f;
            TrailPoint* e = (TrailPoint*)((u8*)r->elems + idx * size);
            f32 t = g_gameClock.time - e->time;
            f32 v = g_unitRange.Clamp(r->ageAlpha.Eval(t));
            f32 alpha = self->alphaScale * e->alpha * v;
            if (zero < alpha) {
                alpha = alpha * full;
                if (best <= none)
                    best = idx;
                c.a = (s32)alpha;
            } else {
                c.a = 0;
            }
            SetVertexTexCoord(&b, (U64P*)g_trailEdgeTexCoord);
            idx++;
            c2 = c;
            SetVertexColor(&b, &c2);
            SetVertexPosition(&b, (Vec3*)e->firstEdge);
            AddVertex(&b, 0);
            c.a = (s32)((f32)c.a * r->edgeAlphaScale);
            SetVertexTexCoord(&b, (U64P*)g_trailZeroTexCoord);
            c2 = c;
            SetVertexColor(&b, &c2);
            SetVertexPosition(&b, (Vec3*)e->secondEdge);
            AddVertex(&b, 0);
            if (idx >= 0x40)
                idx = 0;
        } while (idx != r->next);
    }
    // The points before the first visible one are dropped from the ring.
    if (best >= 0)
        r->oldest = best;
    else
        r->oldest = r->next;
    FlushVertexBatch(&b);
    CloseDmaTag(&g_vifPacketWriter);
    DestroyVertexBatch(&b, 2);
}
