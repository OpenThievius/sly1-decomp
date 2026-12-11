// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's fields and the Binocucom screen's state 0x310 further on, and the screen 234.3 rows
// high where US has 246.4 (the unprojection's vertical scale).

#define PAL_SCREEN_TO_PROJECTION_Y 0.00426794f  // 2 / 468.6

// US ArcDrawRequest, holding PAL's arc.
struct PalArcDrawRequest {
    void (*draw)(PalArcDrawRequest* request); // 0x00
    f32 depth;              // 0x04: 0, the arc's packets are not sorted
    s32 group;              // 0x08
    u8 pad0C[0x60 - 0x0C];
    PalPortraitArc* arc; // 0x60
    u8 pad64[0x80 - 0x64];
};

typedef char check_PalArcDrawRequest[sizeof(PalArcDrawRequest) == 0x80 ? 1 : -1];

void DrawArcOutlinePacket(PalArcDrawRequest* request);
void EndArcMaskPacket(PalArcDrawRequest* request);

// Clears a request before it is filled in.
static inline void ClearArcDrawRequest(PalArcDrawRequest* request)
{
    FillMemory(request, 0, sizeof(*request));
}

// Draws the speaker the arc shows, a 3D portrait in the arc's box: in a cutscene caption only for
// a full arc whose speaker is talking (ARC_FADE_SPEAKING), otherwise once the menus are closed,
// and never while no point shows. The speaker stands where the arc's box shows it (unprojected at
// its own depth and zoom), turned toward a point 20 up and 150 to the side of the camera (the left
// arc's on the other side; in a conversation each arc's point moves with its stick, the left stick
// for the left arc), or in a cutscene caption placed in the special object's (the partner's)
// frame. Outside a cutscene caption the draw sits between the mask's two packets,
// and the camera's zoom is put back after.
void QueueArcDraw(PalPortraitArc* self)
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
        if (self->fade != ARC_FADE_SPEAKING) {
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
    // Draw the speaker at its own zoom
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        zoom = g_camera->zoom;
        zoomGoal = g_camera->zoomGoal;
        SnapCameraZoom(g_camera, ((ArcSpeaker*)self->current)->zoom);
    }
    // The speaker's place in the arc's box, unprojected at its depth
    {
        ArcSpeaker* speaker = (ArcSpeaker*)self->current;
        f32 screenX = ((1.0f - speaker->u) * self->x + speaker->u * (self->x + self->w)) * SCREEN_TO_PROJECTION_X - 1.0f;
        f32 screenY = 1.0f - ((1.0f - speaker->v) * self->y + speaker->v * (self->y + self->h)) * PAL_SCREEN_TO_PROJECTION_Y;
        Vu0::Q(screen) = Vu0::FromFloats(screenX, screenY, speaker->depth);
        UnprojectCameraPoint(g_camera, &screen.x, &world);
    }
    // Turn it toward a point beside the camera (moved by the arc's stick in a conversation, by the
    // square of the stick for a fine touch near the center), or place it in the special object's frame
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
            BuildBasisFromXAndZHint(&dir, &camera->rotationRow2, &basis);
            BuildMatrixFromRotationAndTranslation(&world, &basis, (Mat4A*)&place);
            // Its light at the aim point plus the speaker's offset turned into the camera's frame
            Vec4 pos;
            Vu0::Q(pos) = Vu0::Add(Vu0::Q(aim), Vu0::Rotate(g_camera->rotationMatrix, Vu0::Q(((ArcSpeaker*)self->current)->offset)));
            self->light->desc02()->setPosition(self->light, &pos);
            break;
        }
        case BINOCUCOM_STATE_CUTSCENE_CAPTION: {
            PlacedObject* special = self->special;
            Vec4 pos;
            // No special object: nothing to place it by, so nothing is drawn (the camera's zoom
            // still goes back)
            if (special == 0) {
                goto done;
            }
            BuildMatrixFromRotationAndTranslation(&special->worldPos, &special->worldRot, (Mat4A*)&place);
            TransformPointBetweenFrames(self->special, 0, &((ArcSpeaker*)self->current)->point, &pos);
            self->light->desc02()->setPosition(self->light, &pos);
            break;
        }
        }
    }
    // Queue the outline packet, draw the speaker (its flag lifted for the draw), then queue
    // the packet that ends the mask
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        PalArcDrawRequest request;
        ClearArcDrawRequest(&request);
        request.group = ARC_DRAW_GROUP;
        request.draw = DrawArcOutlinePacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
    ((ArcSpeaker*)self->current)->flags &= ~PLACED_FLAG_HIDDEN;
    place.scaleX = place.scaleY = 1.0f;
    ((ArcSpeaker*)self->current)->desc02()->applyTransform((ArcSpeaker*)self->current, g_camera, &place);
    ((ArcSpeaker*)self->current)->flags |= PLACED_FLAG_HIDDEN;
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        PalArcDrawRequest request;
        ClearArcDrawRequest(&request);
        request.group = ARC_DRAW_GROUP;
        request.draw = EndArcMaskPacket;
        request.arc = self;
        QueueDeferredRequest((DeferredRequest*)&request);
    }
done:
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        SnapCameraZoom(g_camera, zoom);
        g_camera->zoomGoal = zoomGoal;
    }
}
