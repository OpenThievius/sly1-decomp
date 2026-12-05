// SPDX-License-Identifier: CC0-1.0
// PAL's own definition: draws a ring of vertices around a centre, in PAL's screen scale.
void DrawColoredCircle(f32 cx, f32 cy, f32 radius, f32 angle, s32 n, s32* c1, s32* c2, s32 flags)
{
    FanPoint rim;   // the rim point, and the transparent black of the alternate rim points
    s32 i;
    f32 step = 6.2831855f / (f32)n;   // 2 pi / n
    // The alpha test never passes but still writes the frame (no depth); the depth test always
    // passes; normal or additive blend.
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, (flags & 1) ? GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST) : GS_ALPHA_NORMAL);
    // The fan: the centre, then n + 1 rim points (the last closes it). Screen pixels go to GS
    // coordinates (x + 2048 - 320, y * 0.546 + 2048 - 128, in 1/16 pixel).
    BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));
    AddGifRgbaEntry(&g_gsPacketWriter, *c1);
    AddGifXyzfEntry(&g_gsPacketWriter, (u32)(s32)((cx + 1728.0f) * 16.0f),
                  (u32)(s32)((cy * 0.546296298f + 1920.0f) * 16.0f), 0, 0);
    rim.k = 0;
    for (i = 0; i < n + 1; i++) {
        ComputeSinCos(WrapAngle(angle), &rim.x, &rim.y);
        rim.x = rim.x * radius + cx;
        rim.y = rim.y * radius + cy;
        if ((i & 1) && (flags & 2)) {
            AddGifRgbaEntry(&g_gsPacketWriter, rim.k);
        } else {
            AddGifRgbaEntry(&g_gsPacketWriter, *c2);
        }
        angle += step;
        AddGifXyzfEntry(&g_gsPacketWriter, (u32)(s32)((rim.x + 1728.0f) * 16.0f),
                      (u32)(s32)((rim.y * 0.546296298f + 1920.0f) * 16.0f), 0, 0);
    }
}
