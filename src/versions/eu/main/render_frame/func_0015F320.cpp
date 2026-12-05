// SPDX-License-Identifier: CC0-1.0
// PAL: the blit covers a 256-line field where US's covers 224: the two SCISSOR heights, the
// sprite's Y coordinates and its texture's V differ.

void BlitFrameToDisplay(void)
{
    PacketWriter writer;
    Quad16 packet[100];
    InitGifPacket(&writer);
    UsePacketBufferMemory(&writer, 100, packet);
    BeginDmaTag(&writer);
    BeginGifTag(&writer, 0, 1, 0xE);
    u64 frame = *(u64*)((g_displayFrameCounter & 1) ? g_drawEnvBlockOdd : g_drawEnvBlockEven);
    AddGifRegisterWrite(&writer, 0x3F, (u64)0);
    AddGifRegisterWrite(&writer, 0x4E, FrameBits(frame) | ((u64)1 << 32));
    u64 disp = *(u64*)((g_displayFrameCounter & 1) ? g_fieldOffsetPacket0 : g_fieldOffsetPacket1);
    AddGifRegisterWrite(&writer, 6, ((disp & 0x1FF) << 5) | (((disp >> 16) & 0x3F) << 14) | (((disp >> 24) & 0x3F) << 20) | 0x2A8000000ULL);
    AddGifRegisterWrite(&writer, 0x14, (u64)0x61);
    AddGifRegisterWrite(&writer, 8, (u64)5);
    AddGifRegisterWrite(&writer, 0x47, (u64)0x30002);
    AddGifRegisterWrite(&writer, 0x42, 0x3000000064ULL);
    AddGifRegisterWrite(&writer, 1, 0x3F80000080808080ULL);
    AddGifRegisterWrite(&writer, 0x40, 0xFE0001027F0000ULL);
    BeginGifTag(&writer, 0x156, 2, 0x43);
    // 640 pixels in 20 columns of 32, taking the lines of the current field.
    s32 fieldV = (g_displayFieldParity & 1) ? 0 : 8;
    for (s32 column = 0; column < 0x280; column += 0x20) {
        AddGifUvEntry(&writer, column << 4, fieldV);
        AddGifXyzfEntry(&writer, (column + 0x6C0) << 4, 0x7800, 0, 0);
        AddGifUvEntry(&writer, (column + 0x20) << 4, fieldV + 0x1000);
        AddGifXyzfEntry(&writer, (column + 0x6E0) << 4, 0x8800, 0, 0);
    }
    BeginGifTag(&writer, 0, 1, 0xE);
    AddGifRegisterWrite(&writer, 0x4E, FrameBits(frame));
    AddGifRegisterWrite(&writer, 0x40, 0xFF0000027F0000ULL);
    BeginGifTag(&writer, 0, 1, 0xE);
    AddGifRegisterWrite(&writer, 0x61, (u64)0);
    EndGifPacket(&writer);
    AddDmaEndTag(&writer);
    CloseDmaTag(&writer);
    SendGsPacketAndWait(g_gifChannel, packet);
}
