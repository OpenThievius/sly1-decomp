// SPDX-License-Identifier: CC0-1.0
// PAL: the same sum of the characters' advances, reading the bytes unsigned.
f32 MeasureFontString(Font* self, const u8* text)
{
    if (text == 0) {
        return 0.0f;
    }
    const u8* cursor = text;
    f32 width = 0.0f;
    if (*cursor != 0) {
        do {
            f32 advance = self->Width(*cursor);
            cursor++;
            width += advance;
        } while (*cursor != 0);
    }
    return width;
}
