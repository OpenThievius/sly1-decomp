// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's fields and the Binocucom screen's state 0x310 further on, and the screen 234.3 rows
// high where US has 246.4 (the unprojection's vertical scale).

// US ArcDrawRequest and ArcQueueRequest, holding PAL's arc.
struct PalArcDrawRequest {
    u8 pad00[0x60];
    PalHeldItemSparkle* arc;    // 0x60
};

struct PalArcQueueRequest {
    void (*fn)(PalArcDrawRequest* request); // 0x00
    s32 f04;                // 0x04
    s32 count;              // 0x08
    u8 pad0C[0x60 - 0x0C];
    PalHeldItemSparkle* arc; // 0x60
    u8 pad64[0x80 - 0x64];
};

void DrawArcOutlinePacket(PalArcDrawRequest* request);
void DrawArcTickPacket(PalArcDrawRequest* request);

// Clears a queue request, through an inline as in US.
static inline void ClearArcQueueRequest(PalArcQueueRequest* request)
{
    FillMemory(request, 0, sizeof(*request));
}

// The arc's frame: while the Binocucom screen shows a cutscene caption (state 4) only a fully grown arc that is fading
// out; otherwise once the menus are closed. Its held object goes where the arc's box shows it,
// unprojected at its depth, then (state 2 and 3) 20 above and 150 out from the camera, moved by
// the stick in state 2, or (state 4) at the special object's point; it is placed there and the
// outline and the ticks are queued, the camera's zoom put back.
void QueueArcDraw(PalHeldItemSparkle* self)
{
    Vec4 screen;
    Vec4 world;
    Vec4 aim;
    Vec4 dir;
    Mat3 basis;
    ArcPlacement place;
    s32 first;
    s32 last;
    f32 zoom;
    f32 zoomY;

    if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        if (self->fade != 1) {
            return;
        }
        if (self->phase != 1) {
            return;
        }
    } else if (!AreArcMenusClosed()) {
        return;
    }
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    // Draw the held object at its own zoom
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        zoom = g_camera->zoom;
        zoomY = g_camera->zoomGoal;
        SnapCameraZoom(g_camera, ((ArcHeld*)self->current)->zoom);
    }
    // The held object's place in the arc's box, unprojected at its depth
    {
        ArcHeld* held = (ArcHeld*)self->current;
        f32 sx = ((1.0f - held->u) * self->x + held->u * (self->x + self->w)) * 0.003125f - 1.0f;
        f32 sy = 1.0f - ((1.0f - held->v) * self->y + held->v * (self->y + self->h)) * 0.00426793983f;
        Vu0::Q(screen) = Vu0::FromFloats(sx, sy, held->depth);
        UnprojectCameraPoint(g_camera, (f32*)&screen, &world);
    }
    // Turn it toward a point beside the camera (moved by a stick in state 2), or place it at the
    // special object's point (state 4)
    {
        f32 dist = 150.0f;
        f32 height = 20.0f;
        switch (((PalBinocucomScreen*)&g_binocucomScreen)->state) {
        case BINOCUCOM_STATE_CONVERSATION:
            if (self->index == 0x1A) {
                dist = __builtin_fabsf(g_padRecord.stickX) * g_padRecord.stickX * 150.0f + dist;
                height = __builtin_fabsf(g_padRecord.stickY) * g_padRecord.stickY * 150.0f + height;
            } else {
                dist = __builtin_fabsf(g_padRecord.secondStickX) * g_padRecord.secondStickX * -150.0f + dist;
                height = __builtin_fabsf(g_padRecord.secondStickY) * g_padRecord.secondStickY * 150.0f + height;
            }
        case BINOCUCOM_STATE_FRAMED_CAPTION: {
            Camera* cam;
            if (self->index == 0x1A) {
                dist = -dist;
            }
            cam = g_camera;
            Vu0::Q(aim) = Vu0::Add(Vu0::Vec::Of(cam->position).q, Vu0::MulX(Vu0::Q(cam->rotationRow2), Vu0::Scalar(height)));
            Vu0::Q(aim) = Vu0::Add(Vu0::Q(aim), Vu0::MulX(Vu0::Q(cam->rotationRow1), Vu0::Scalar(dist)));
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(aim), Vu0::Q(world));
            BuildBasisFromXAndZHint(&dir, (const Vec4*)&cam->rotationRow2, &basis);
            BuildMatrixFromRotationAndTranslation(&world, &basis, (Mat4A*)&place);
            Vec4 pos;
            Vu0::Q(pos) = Vu0::Add(Vu0::Q(aim), Vu0::Rotate(*(Mat3*)&g_camera->rotation, Vu0::Q(((ArcHeld*)self->current)->offset)));
            ((PlacedObject*)self->sprite)->desc02()->setPosition((PlacedObject*)self->sprite, &pos);
            break;
        }
        case BINOCUCOM_STATE_CUTSCENE_CAPTION: {
            PlacedObject* special = (PlacedObject*)self->special;
            Vec4 pos;
            if (special == 0) {
                goto done;
            }
            BuildMatrixFromRotationAndTranslation(&special->worldPos, &special->worldRot, (Mat4A*)&place);
            TransformPointBetweenFrames((PlacedObject*)self->special, 0, &((ArcHeld*)self->current)->point, &pos);
            ((PlacedObject*)self->sprite)->desc02()->setPosition((PlacedObject*)self->sprite, &pos);
            break;
        }
        }
    }
    // Queue the outline packet, draw the held object, then queue the closing packet
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        PalArcQueueRequest request;
        ClearArcQueueRequest(&request);
        request.count = 2;
        request.fn = DrawArcOutlinePacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
    ((ArcHeld*)self->current)->flags &= ~((u64)1 << 32);
    place.scaleX = place.scaleY = 1.0f;
    ((ArcHeld*)self->current)->desc02()->applyTransform((ArcHeld*)self->current, g_camera, &place);
    ((ArcHeld*)self->current)->flags |= (u64)0x8000 << 17;
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        PalArcQueueRequest request;
        ClearArcQueueRequest(&request);
        request.count = 2;
        request.fn = DrawArcTickPacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
done:
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        SnapCameraZoom(g_camera, zoom);
        g_camera->zoomGoal = zoomY;
    }
}
