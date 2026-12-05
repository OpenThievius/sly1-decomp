// SPDX-License-Identifier: CC0-1.0
// Builds the packet that draws the decoded movie picture as one textured sprite. PAL: the two
// AddGifXyzfEntry calls pass 0x7800 and 0x8800 where US passes 0x7900 and 0x8700.
void DrawMovieFrame(void* self, s32 width, s32 height)
{
    PacketWriter buf;
    InitGifPacket(&buf);
    UsePacketBufferMemory(&buf, 0x12, self);
    BeginDmaTag(&buf);
    BeginGifTag(&buf, 6, 1, 0xE);
    AddGifRegisterWrite(&buf, 6, 0x0AA8029E00ULL);
    AddGifRegisterWrite(&buf, 0x14, 0x61);
    AddGifRegisterWrite(&buf, 8, 5);
    AddGifRegisterWrite(&buf, 0x42, 0x44);
    AddGifRegisterWrite(&buf, 0x47, 0x31001);
    BeginGifTag(&buf, 0x116, 5, 0xE4343);
    AddGifUvEntry(&buf, 8, 8);
    AddGifXyzfEntry(&buf, 0x6C00, 0x7800, 0, 0);
    AddGifUvEntry(&buf, (width << 4) | 8, (height << 4) | 8);
    AddGifXyzfEntry(&buf, 0x9400, 0x8800, 0, 0);
    AddGifRegisterWrite(&buf, 0x61, 0);
    EndGifPacket(&buf);
    AddDmaEndTag(&buf);
    DetachPacketBuffer(&buf, 0, 0);
}
