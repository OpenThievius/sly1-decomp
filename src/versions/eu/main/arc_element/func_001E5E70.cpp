// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: sets up the 69 ring elements (PalHeldItemSparkle: fields 0x310 further on, tail 0x520 further on).

// PAL's own definitions of the directory, on PAL's layout.
void InitArcPoints(PalHeldItemSparkle* self, s32 kind);
void CreateArcSprite(PalHeldItemSparkle* self);
void GetArcVisibleRange(PalHeldItemSparkle* self, s32* first, s32* second);
void WriteArcOutlineVertices(PalHeldItemSparkle* self, PacketWriter* c, s32 k);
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

// Initialises the arc element (its kinds 0x1A and the other one mirror each other): size 160 by
// 126.3, the edge positions and the 69 points, each with an angular step of 1/69 and its start
// state.
void InitArcPoints(PalHeldItemSparkle* self, s32 kind)
{
    self->w = 160.0f;
    self->h = 126.305084f;
    self->lineLen = self->lineLen2 = 2.7457628f;
    InitScreenElement((ScreenElement*)self, kind);
    // Which way the half circle bulges: away from the left edge for kind 0x1A, from the right
    // for the other
    f32 sign;
    if (kind == 0x1A) {
        self->edgeTo = 0.0f;
        self->edgeFrom = self->w - 63.152542f;
        sign = 1.0f;
    } else {
        self->edgeTo = self->w;
        self->edgeFrom = 63.152542f;
        sign = -1.0f;
    }
    // The 69 points down the half circle, alternately dim and grey, each with random flicker
    // rates (livelier for kind 0x1A)
    f32 step = 1.0f / 69.0f;
    s32 i = 0;
    u32 dim = 0x30000000;
    s32 special = 0x1A;
    ArcPointStep* p;
    for (p = (ArcPointStep*)(self->pts - 1); i < 69; i++) {
        f32 t = (f32)i * step;
        f32 y = t + t - 1.0f;
        p->y = y;
        p->x = sign * Fpu::Sqrt(1.0f - y * y);
        p->colorA = p->colorB = (i & 1) ? dim : 0x30808080;
        p->level = p->target = 0.0f;
        if (self->index == special) {
            p->rateA = RandomFloatInRange(0.6f, 0.8f);
            p->rateB = RandomFloatInRange(0.4f, 0.6f);
            p->rateC = RandomFloatInRange(0.05f, 0.2f);
        } else {
            p->rateA = RandomFloatInRange(0.3f, 0.4f);
            p->rateB = RandomFloatInRange(0.2f, 0.3f);
            p->rateC = RandomFloatInRange(0.1f, 0.4f);
        }
        if (i != 0) {
            p->previousNextY = p->y;
            p->previousNextX = p->x;
        }
        // address arithmetic: steps to the next 0x2C-byte record, as US does
        p = (ArcPointStep*)((u8*)p + 0x2C);
    }
    self->pts[68].nextY = 1.0f;
    self->pts[68].nextX = 0;
    // The rates of the pulse that runs along the arc
    if (self->index == 0x1A) {
        self->pulseA = RandomFloatInRange(1.0f, 1.4f);
        self->pulseB = RandomFloatInRange(0.6f, 0.8f);
        self->pulseC = RandomFloatInRange(0.1f, 0.2f);
    } else {
        self->pulseA = RandomFloatInRange(0.5f, 0.7f);
        self->pulseB = RandomFloatInRange(0.2f, 0.3f);
        self->pulseC = RandomFloatInRange(0.3f, 0.5f);
    }
}
