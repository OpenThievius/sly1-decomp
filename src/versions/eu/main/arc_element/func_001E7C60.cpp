// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's fields and the Binocucom screen's state 0x310 further on, and the screen 234.3 rows
// high where US has 246.4 (the unprojection's vertical scale).

#define PAL_ARC_PIXEL_Y_SCALE 0.00426793983f    // 2 / 468.6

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

// Draws the object the arc holds, a 3D portrait in the arc's box: in a cutscene caption only for
// a full arc fading out, otherwise once the menus are closed, and never while no point shows. The
// object stands where the arc's box shows it (unprojected at its own depth and zoom), turned
// toward a point 20 up and 150 to the side of the camera (the left arc's on the other side,
// moved by its stick in a conversation), or in a cutscene caption placed in the special object's
// frame. Outside a cutscene caption the draw sits between the outline packet and the tick packet,
// and the camera's zoom is put back after.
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
    f32 zoomGoal;

    if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        if (self->fade != ARC_FADE_OUT) {
            return;
        }
        if (self->phase != ARC_PHASE_FULL) {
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
        zoomGoal = g_camera->zoomGoal;
        SnapCameraZoom(g_camera, ((ArcHeld*)self->current)->zoom);
    }
    // The held object's place in the arc's box, unprojected at its depth
    {
        ArcHeld* held = (ArcHeld*)self->current;
        f32 screenX = ((1.0f - held->u) * self->x + held->u * (self->x + self->w)) * ARC_PIXEL_X_SCALE - 1.0f;
        f32 screenY = 1.0f - ((1.0f - held->v) * self->y + held->v * (self->y + self->h)) * PAL_ARC_PIXEL_Y_SCALE;
        Vu0::Q(screen) = Vu0::FromFloats(screenX, screenY, held->depth);
        UnprojectCameraPoint(g_camera, (f32*)&screen, &world);
    }
    // Turn it toward a point beside the camera (moved by the arc's stick in a conversation, by the
    // square of the stick for a fine touch near the centre), or place it in the special object's frame
    {
        f32 side = 150.0f;
        f32 height = 20.0f;
        switch (((PalBinocucomScreen*)&g_binocucomScreen)->state) {
        case BINOCUCOM_STATE_CONVERSATION:
            if (self->index == SCREEN_ELEMENT_LEFT_ARC) {
                side = __builtin_fabsf(g_padRecord.stickX) * g_padRecord.stickX * 150.0f + side;
                height = __builtin_fabsf(g_padRecord.stickY) * g_padRecord.stickY * 150.0f + height;
            } else {
                side = __builtin_fabsf(g_padRecord.secondStickX) * g_padRecord.secondStickX * -150.0f + side;
                height = __builtin_fabsf(g_padRecord.secondStickY) * g_padRecord.secondStickY * 150.0f + height;
            }
            // fall through
        case BINOCUCOM_STATE_FRAMED_CAPTION: {
            Camera* camera;
            if (self->index == SCREEN_ELEMENT_LEFT_ARC) {
                side = -side;
            }
            camera = g_camera;
            Vu0::Q(aim) = Vu0::Add(Vu0::Vec::Of(camera->position).q, Vu0::MulX(Vu0::Q(camera->rotationRow2), Vu0::Scalar(height)));
            Vu0::Q(aim) = Vu0::Add(Vu0::Q(aim), Vu0::MulX(Vu0::Q(camera->rotationRow1), Vu0::Scalar(side)));
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(aim), Vu0::Q(world));
            BuildBasisFromXAndZHint(&dir, (const Vec4*)&camera->rotationRow2, &basis);
            BuildMatrixFromRotationAndTranslation(&world, &basis, (Mat4A*)&place);
            // Its sprite at the aim point plus the held object's offset turned into the camera's frame
            Vec4 pos;
            Vu0::Q(pos) = Vu0::Add(Vu0::Q(aim), Vu0::Rotate(*(Mat3*)&g_camera->rotation, Vu0::Q(((ArcHeld*)self->current)->offset)));
            ((PlacedObject*)self->sprite)->desc02()->setPosition((PlacedObject*)self->sprite, &pos);
            break;
        }
        case BINOCUCOM_STATE_CUTSCENE_CAPTION: {
            PlacedObject* special = (PlacedObject*)self->special;
            Vec4 pos;
            // No special object: nothing to place it by, so nothing is drawn. The goto joins the
            // zoom restore retail re-tests (a return here drops that test)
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
    // Queue the outline packet, draw the held object (its flag lifted for the draw), then queue
    // the tick packet
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        PalArcQueueRequest request;
        ClearArcQueueRequest(&request);
        request.count = 2;
        request.fn = DrawArcOutlinePacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
    ((ArcHeld*)self->current)->flags &= ~ARC_HELD_OBJECT_FLAG;
    place.scaleX = place.scaleY = 1.0f;
    ((ArcHeld*)self->current)->desc02()->applyTransform((ArcHeld*)self->current, g_camera, &place);
    ((ArcHeld*)self->current)->flags |= ARC_HELD_OBJECT_FLAG;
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
        g_camera->zoomGoal = zoomGoal;
    }
}
