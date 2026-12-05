// SPDX-License-Identifier: CC0-1.0
// PAL: the blit covers a 256-line field where US's covers 224: the two SCISSOR heights, the
// sprite's Y coordinates and its texture's V differ.

#define BLIT_HEIGHT_PAL 256

// Writes a GS packet that copies the finished frame buffer onto the displayed one, blended, as a
// strip of 32-pixel-wide sprites over the whole 640 x 256 picture, sampling half a line down on
// the even field, and waits for the DMA to send it. RunRenderThread runs it after each frame.
void BlitFrameToDisplay(void)
{
    PacketWriter writer;
    Quad16 packet[100];
    InitGifPacket(&writer);
    UsePacketBufferMemory(&writer, 100, packet);
    BeginDmaTag(&writer);
    // Set up a textured copy between the two buffers: z writes masked, the other buffer's FRAME
    // as the texture, bilinear filtering, the depth test always passing, the top and bottom lines
    // left out of the scissor.
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    u64 zbuf = *(u64*)((g_displayFrameCounter & 1) ? g_drawEnvBlockOdd : g_drawEnvBlockEven);
    AddGifRegisterWrite(&writer, GS_TEXFLUSH, (u64)0);
    AddGifRegisterWrite(&writer, GS_ZBUF_1, ZbufBaseAndFormat(zbuf) | GS_ZBUF_ZMSK);
    u64 sourceFrame = *(u64*)((g_displayFrameCounter & 1) ? g_fieldOffsetPacket0 : g_fieldOffsetPacket1);
    AddGifRegisterWrite(&writer, GS_TEX0_1, TextureFromFrame(sourceFrame));
    AddGifRegisterWrite(&writer, GS_TEX1_1, (u64)BLIT_TEX1);
    AddGifRegisterWrite(&writer, GS_CLAMP_1, (u64)BLIT_CLAMP);
    AddGifRegisterWrite(&writer, GS_TEST_1, (u64)BLIT_TEST);
    AddGifRegisterWrite(&writer, GS_ALPHA_1, BLIT_ALPHA);
    AddGifRegisterWrite(&writer, GS_RGBAQ, BLIT_RGBAQ);
    AddGifRegisterWrite(&writer, GS_SCISSOR_1, GS_SCISSOR(0, BLIT_WIDTH - 1, 1, BLIT_HEIGHT_PAL - 2));
    BeginGifTag(&writer, BLIT_SPRITE_PRIM, 2, GIF_REGS2(GIF_REG_UV, GIF_REG_XYZF2));
    // 640 pixels in 20 columns of 32, taking the lines of the current field.
    s32 fieldV = (g_displayFieldParity & 1) ? 0 : BLIT_FIELD_HALF_LINE;
    for (s32 column = 0; column < BLIT_WIDTH; column += BLIT_COLUMN_WIDTH) {
        AddGifUvEntry(&writer, column << 4, fieldV);
        AddGifXyzfEntry(&writer, (column + GS_XY_CENTER - BLIT_WIDTH / 2) << 4, (GS_XY_CENTER - BLIT_HEIGHT_PAL / 2) << 4, 0, 0);
        AddGifUvEntry(&writer, (column + BLIT_COLUMN_WIDTH) << 4, fieldV + (BLIT_HEIGHT_PAL << 4));
        AddGifXyzfEntry(&writer, (column + BLIT_COLUMN_WIDTH + GS_XY_CENTER - BLIT_WIDTH / 2) << 4, (GS_XY_CENTER + BLIT_HEIGHT_PAL / 2) << 4, 0, 0);
    }
    // Restore the z buffer's writes and the full scissor, then finish.
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_ZBUF_1, ZbufBaseAndFormat(zbuf));
    AddGifRegisterWrite(&writer, GS_SCISSOR_1, GS_SCISSOR(0, BLIT_WIDTH - 1, 0, BLIT_HEIGHT_PAL - 1));
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_FINISH, (u64)0);
    EndGifPacket(&writer);
    AddDmaEndTag(&writer);
    CloseDmaTag(&writer);
    SendGsPacketAndWait(g_gifChannel, packet);
}
