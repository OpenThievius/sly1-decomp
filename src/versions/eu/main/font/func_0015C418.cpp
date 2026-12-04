// SPDX-License-Identifier: CC0-1.0
// PAL: the same sum of the characters' advances, reading the bytes unsigned.
f32 MeasureFontString(Font* self, const u8* s)
{
    if (s == 0) {
        return 0.0f;
    }
    const u8* p = s;
    f32 total = 0.0f;
    if (*p != 0) {
        do {
            f32 r = self->vt->width((Font*)((u8*)self + self->vt->adj3), *p);
            p++;
            total += r;
        } while (*p != 0);
    }
    return total;
}
