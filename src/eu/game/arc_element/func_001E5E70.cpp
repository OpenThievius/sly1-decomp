// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets up the 69 ring elements (PalPortraitArc: fields 0x310 further on, tail 0x520 further on).

// PAL's arc: 69 points down a half circle of radius 63.15 (the later PAL definitions of this file
// use these too).
#define PAL_ARC_POINT_COUNT 69
#define PAL_ARC_RADIUS 63.152542f

// PAL's own definitions of the directory, on PAL's layout.
void InitArcPoints(PalPortraitArc* self, s32 kind);
void CreateArcLight(PalPortraitArc* self);
void GetArcVisibleRange(PalPortraitArc* self, s32* first, s32* last);
void WriteArcOutlineVertices(PalPortraitArc* self, PacketWriter* packet, s32 depth);
void WriteArcPointVertices(PalPortraitArc* self, PacketWriter* buf);
void WriteArcTickVertices(PalPortraitArc* self, PacketWriter* buf);
void SetArcFade(PalPortraitArc* self, s32 fade);
void ApplyArcTarget(PalPortraitArc* self);
void SetArcPhase(PalPortraitArc* self, s32 mode);
void SetArcMode(PalPortraitArc* self, s32 value);
void UpdateArc(PalPortraitArc* self);
void QueueArcDraw(PalPortraitArc* self);
void SetArcTarget(PalPortraitArc* self, void* value);
void SetArcSpecialObject(PalPortraitArc* self, void* special);
void ResetArc(PalPortraitArc* self);

// Class slot Init of the two speakers' portrait arcs (left SCREEN_ELEMENT_LEFT_ARC, right
// SCREEN_ELEMENT_RIGHT_ARC, mirror images): a 160 by 126.3 (twice the radius) box, the edge the arc
// stands against and its center, the 69 points down the half circle and the rates of their flicker.
void InitArcPoints(PalPortraitArc* self, s32 kind)
{
    self->w = 160.0f;
    self->h = 126.305084f;
    self->tickLength = self->tickLength2 = 2.7457628f;
    InitScreenElement((ScreenElement*)self, kind);
    // Which way the half circle bulges: the left arc stands against its box's left edge with its
    // center one radius in from the right, the right arc the other way round
    f32 sign;
    if (kind == SCREEN_ELEMENT_LEFT_ARC) {
        self->edgeOffsetX = 0.0f;
        self->centerOffsetX = self->w - PAL_ARC_RADIUS;
        sign = 1.0f;
    } else {
        self->edgeOffsetX = self->w;
        self->centerOffsetX = PAL_ARC_RADIUS;
        sign = -1.0f;
    }
    // The 69 points down the unit half circle (y from -1 to 1), alternately dark and gray at
    // alpha 0x30, each with random flicker rates (livelier for the left arc); each point is also
    // the previous one's next
    f32 step = 1.0f / PAL_ARC_POINT_COUNT;
    s32 i = 0;
    u32 darkColor = 0x30000000;
    s32 leftArc = SCREEN_ELEMENT_LEFT_ARC;
    ArcPointStep* view;
    for (view = (ArcPointStep*)(self->pts - 1); i < PAL_ARC_POINT_COUNT; i++) {
        f32 t = (f32)i * step;
        f32 y = t + t - 1.0f;
        view->y = y;
        view->x = sign * Fpu::Sqrt(1.0f - y * y);
        view->colorA = view->colorB = (i & 1) ? darkColor : 0x30808080;
        view->level = view->target = 0.0f;
        if (self->index == leftArc) {
            view->rateA = RandomFloatInRange(0.6f, 0.8f);
            view->rateB = RandomFloatInRange(0.4f, 0.6f);
            view->rateC = RandomFloatInRange(0.05f, 0.2f);
        } else {
            view->rateA = RandomFloatInRange(0.3f, 0.4f);
            view->rateB = RandomFloatInRange(0.2f, 0.3f);
            view->rateC = RandomFloatInRange(0.1f, 0.4f);
        }
        if (i != 0) {
            view->previousNextY = view->y;
            view->previousNextX = view->x;
        }
        // On to the next point
        view = (ArcPointStep*)((u8*)view + sizeof(PortraitArcPoint));
    }
    // The last point leads to the bottom of the circle
    self->pts[PAL_ARC_POINT_COUNT - 1].nextY = 1.0f;
    self->pts[PAL_ARC_POINT_COUNT - 1].nextX = 0;
    // The rates of the pulse that runs along the arc
    if (self->index == SCREEN_ELEMENT_LEFT_ARC) {
        self->pulseA = RandomFloatInRange(1.0f, 1.4f);
        self->pulseB = RandomFloatInRange(0.6f, 0.8f);
        self->pulseC = RandomFloatInRange(0.1f, 0.2f);
    } else {
        self->pulseA = RandomFloatInRange(0.5f, 0.7f);
        self->pulseB = RandomFloatInRange(0.2f, 0.3f);
        self->pulseC = RandomFloatInRange(0.3f, 0.5f);
    }
}
