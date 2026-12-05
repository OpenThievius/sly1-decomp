// SPDX-License-Identifier: CC0-1.0
// PAL: the screen is 256 lines a field (US 224).
void FillScreenColor(u8* buffer, Rgba4* color, s32 alphaTest)
{
    PacketWriter packet;
    s32 x;

    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, SCREEN_CLEAR_PACKET_QWORDS, buffer);
    BeginGifTag(&packet, (s8)color->a >= 0 ? GS_PRIM_SPRITE | GS_PRIM_BLEND : GS_PRIM_SPRITE, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_RGBAQ, (u64)color->r | ((u64)color->g << 8) | ((u64)color->b << 16) | ((u64)color->a << 24));
    AddGifRegisterWrite(&packet, GS_TEST_1,
                        alphaTest != 0 ? GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
                                       : GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    for (x = 0; x < DISPLAY_WIDTH; x += SCREEN_CLEAR_STRIP_WIDTH) {
        AddGifRegisterWrite(&packet, GS_XYZ2, GS_XYZ2_POINT(GS_DRAW_CENTRE - DISPLAY_WIDTH / 2 + x, GS_DRAW_CENTRE - PAL_DISPLAY_FIELD_HEIGHT / 2));
        AddGifRegisterWrite(&packet, GS_XYZ2,
                            GS_XYZ2_POINT(GS_DRAW_CENTRE - DISPLAY_WIDTH / 2 + SCREEN_CLEAR_STRIP_WIDTH + x, GS_DRAW_CENTRE + PAL_DISPLAY_FIELD_HEIGHT / 2));
    }
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
    EndGifPacket(&packet);
}
