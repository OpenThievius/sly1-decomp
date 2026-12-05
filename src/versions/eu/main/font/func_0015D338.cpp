// SPDX-License-Identifier: CC0-1.0
// PAL changes the y scale (0.5462963f) and the y offset (1920.0f).

void DrawFontQuad(Font* self, u32 color, PacketWriter* writer, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1)
{
    color = (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
    AddGifRegListFloat(writer, color, 0.0f);
    AddGifUvRegListEntry(writer, (s32)(u0 * 16.0f), (s32)(v0 * 16.0f));
    AddGifXyzfRegListEntry(writer, (s32)((x0 + 1728.0f) * 16.0f), (s32)((y0 * 0.5462963f + 1920.0f) * 16.0f), self->drawZ, 0);
    AddGifUvRegListEntry(writer, (s32)(u1 * 16.0f), (s32)(v1 * 16.0f));
    AddGifXyzfRegListEntry(writer, (s32)((x1 + 1728.0f) * 16.0f), (s32)((y1 * 0.5462963f + 1920.0f) * 16.0f), self->drawZ, 0);
}
