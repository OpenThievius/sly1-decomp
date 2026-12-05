// SPDX-License-Identifier: CC0-1.0
// PAL: the full-screen scissor restored is PAL's 640 by 256 field.
void ResetFontClipRect(Font* unused, Vec4U* clip, PacketWriter* writer)
{
    if (clip != 0) {
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, GS_SCISSOR(0, 639, 0, 255));
    }
}
