// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the arc's position and size 0x310 further on, and PAL's screen height, scale and centre.

#define PAL_GS_X(x) ((s32)(((x) + 1728.0f) * 16.0f))
#define PAL_GS_Y(y) ((s32)(((y) * 0.5462963f + 1920.0f) * 16.0f))

// Draw callback queued after the held object: over the element's rectangle clipped to the screen
// (640 by 468.6) it draws three sprites that put back the depth and alpha the outline packet
// changed [inference], then resets the scissor to the whole screen. Nothing is drawn when the
// visible range is empty.
void DrawArcTickPacket(PalArcDrawRequest* request)
{
    PacketWriter buf;
    s32 first, last;
    PalHeldItemSparkle* self = request->arc;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    PushBackMemoryMark();
    InitGifPacket(&buf);
    AllocateTempPacketBuffer(&buf, 0x200);
    f32 zero = 0.0f;
    f32 right = 640.0f;
    f32 bottom = 468.61017f;
    f32 x0 = zero >? self->x;
    f32 y0 = zero >? self->y;
    f32 x1 = right <? self->x + self->w;
    f32 y1 = bottom <? self->y + self->h;
    BeginGifTag(&buf, 6, 3, 0x44E);
    AddGifRegisterWrite(&buf, 0x47, 0x32001);
    s32 ax = PAL_GS_X(x0);
    s32 ay = PAL_GS_Y(y0);
    AddGifXyzfEntry(&buf, ax, ay, 0, 0);
    s32 bx = PAL_GS_X(x1);
    s32 by = PAL_GS_Y(y1);
    AddGifXyzfEntry(&buf, bx, by, 0, 0);
    BeginGifTag(&buf, 6, 3, 0x44E);
    AddGifRegisterWrite(&buf, 0x47, 0x3E001);
    AddGifXyzfEntry(&buf, ax, ay, 0xFFFFFF0, 0);
    AddGifXyzfEntry(&buf, bx, by, 0xFFFFFF0, 0);
    BeginGifTag(&buf, 0x46, 5, 0x441EE);
    AddGifRegisterWrite(&buf, 0x47, 0x31001);
    AddGifRegisterWrite(&buf, 0x42, 0x5A);
    AddGifRgbaEntry(&buf, 0x80000000);
    AddGifXyzfEntry(&buf, ax, ay, 0, 0);
    AddGifXyzfEntry(&buf, bx, by, 0, 0);
    BeginGifTag(&buf, 0, 1, 0xE);
    AddGifRegisterWrite(&buf, 0x40, 0xFF0000027F0000ULL);
    EndGifPacket(&buf);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifDirectFromWriter(&g_vifPacketWriter, &buf);
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}
