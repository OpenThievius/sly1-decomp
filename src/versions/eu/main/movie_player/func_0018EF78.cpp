// SPDX-License-Identifier: CC0-1.0
// Builds the packet that draws the decoded movie picture as one textured sprite (DrawMovieFrame
// in movie_player.cpp). PAL: the sprite is 256 lines tall (US 224), PAL's field.
void DrawMovieFrame(void* packetMemory, s32 width, s32 height)
{
    PacketWriter packet;
    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, MOVIE_DRAW_PACKET_SIZE, packetMemory);
    BeginDmaTag(&packet);
    // The texture and how it is drawn: clamped, filtered, blended, with no depth test.
    BeginGifTag(&packet, GS_PRIM_SPRITE, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEX0_1,
                        GS_TEX0(MOVIE_PICTURE_GS_BLOCK, MOVIE_PICTURE_GS_WIDTH, GS_PSMCT32, 10, 10, 0, GS_TFX_DECAL));
    AddGifRegisterWrite(&packet, GS_TEX1_1, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&packet, GS_CLAMP_1, GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP));
    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    // The sprite, then a FINISH.
    BeginGifTag(&packet, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV, 5,
                GIF_REGS5(GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_AD));
    AddGifUvEntry(&packet, 8, 8);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(-320), MOVIE_GS_COORD(-128), 0, 0);
    AddGifUvEntry(&packet, (width << 4) | 8, (height << 4) | 8);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(320), MOVIE_GS_COORD(128), 0, 0);
    AddGifRegisterWrite(&packet, GS_FINISH, 0);
    EndGifPacket(&packet);
    AddDmaEndTag(&packet);
    DetachPacketBuffer(&packet, 0, 0);
}
