// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets up the 69 ring elements (PalHeldItemSparkle: fields 0x310 further on, tail 0x520 further on).

// PAL's arc: 69 points down a half circle of radius 63.15, and the screen's y mapped by 0.5462963
// from 1920 (the later PAL definitions of this file use these too).
#define PAL_ARC_POINT_COUNT 69
#define PAL_ARC_RADIUS 63.152542f
#define PAL_GIF_SCREEN_Y(y) ((s32)(((y) * 0.5462963f + 1920.0f) * 16.0f))

// PAL's own definitions of the directory, on PAL's layout.
void InitArcPoints(PalHeldItemSparkle* self, s32 kind);
void CreateArcSprite(PalHeldItemSparkle* self);
void GetArcVisibleRange(PalHeldItemSparkle* self, s32* first, s32* last);
void WriteArcOutlineVertices(PalHeldItemSparkle* self, PacketWriter* packet, s32 depth);
void WriteArcPointVertices(PalHeldItemSparkle* self, PacketWriter* buf);
void WriteArcTickVertices(PalHeldItemSparkle* self, PacketWriter* buf);
void SetArcFade(PalHeldItemSparkle* self, s32 fade);
void ApplyArcTarget(PalHeldItemSparkle* self);
void SetArcPhase(PalHeldItemSparkle* self, s32 mode);
void SetArcMode(PalHeldItemSparkle* self, s32 value);
void UpdateArc(PalHeldItemSparkle* self);
void QueueArcDraw(PalHeldItemSparkle* self);
void SetArcTarget(PalHeldItemSparkle* self, void* value);
void SetArcSpecialObject(PalHeldItemSparkle* self, void* special);
void ResetArc(PalHeldItemSparkle* self);

// Class slot Init of the two arcs of the Binocucom's sight (left SCREEN_ELEMENT_LEFT_ARC, right
// SCREEN_ELEMENT_RIGHT_ARC, mirror images): a 160 by 126.3 (twice the radius) box, the edge the arc
// stands against and its centre, the 69 points down the half circle and the rates of their flicker.
void InitArcPoints(PalHeldItemSparkle* self, s32 kind)
{
    self->w = 160.0f;
    self->h = 126.305084f;
    self->lineLen = self->lineLen2 = 2.7457628f;
    InitScreenElement((ScreenElement*)self, kind);
    // Which way the half circle bulges: the left arc stands against its box's left edge with its
    // centre one radius in from the right, the right arc the other way round
    f32 sign;
    if (kind == SCREEN_ELEMENT_LEFT_ARC) {
        self->edgeTo = 0.0f;
        self->edgeFrom = self->w - PAL_ARC_RADIUS;
        sign = 1.0f;
    } else {
        self->edgeTo = self->w;
        self->edgeFrom = PAL_ARC_RADIUS;
        sign = -1.0f;
    }
    // The 69 points down the unit half circle (y from -1 to 1), alternately dark and grey at
    // alpha 0x30, each with random flicker rates (livelier for the left arc); each point is also
    // the previous one's next
    f32 step = 1.0f / PAL_ARC_POINT_COUNT;
    s32 i = 0;
    u32 dim = 0x30000000;
    s32 special = SCREEN_ELEMENT_LEFT_ARC;
    ArcPointStep* view;
    for (view = (ArcPointStep*)(self->pts - 1); i < PAL_ARC_POINT_COUNT; i++) {
        f32 t = (f32)i * step;
        f32 y = t + t - 1.0f;
        view->y = y;
        view->x = sign * Fpu::Sqrt(1.0f - y * y);
        view->colorA = view->colorB = (i & 1) ? dim : 0x30808080;
        view->level = view->target = 0.0f;
        if (self->index == special) {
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
        // address arithmetic: one SparklePoint on, as US does
        view = (ArcPointStep*)((u8*)view + sizeof(SparklePoint));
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
