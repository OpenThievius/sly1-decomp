// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
extern f32 D_eu_0027939C;
extern s32 g_letterboxMode;
// PAL lays the object out 0x310 bytes later from color on, calls one more setter
// (func_eu_001374E0), reads a PAL-only float, has a 0xC0 buffer, passes a fourth argument to InitTextReader and uses its own func_eu_0015E7E0.
void SetTextLayoutVerticalPlacement(void* out, s32 flag);
void* InitTextReader(void* out, void* p, void* handle, s32 extra);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* data);

// Draws the line of the completion percent with a changing glyph in front, using the current time
// to slide it in and out (it is kept shown for 2 seconds in mode 2, then closed after one second
// once the background job has ended).
void DrawCyclingGlyphElement(PalCyclingGlyphElement* self)
{
    u8 out[0x20];
    s32 tmp[4];
    char str[0x20];
    u8 buf[0xC0];
    f32 adj;
    f32 d;
    s32 held;
    s32 c;
    const char* fmt;
    char* sp;
    f32 px;
    f32 py;

    if (self->mode == 0) {
        return;
    }
    // With the letterbox it stays 2 s; otherwise it hides a second after the save job ends
    d = g_elapsedTime - self->since;
    if (self->mode == 2) {
        if (g_letterboxMode == self->mode) {
            self->flag = d < 2.0f;
        }
    }
    if (self->flag != 0) {
        adj = (1.0f - D_eu_0027939C) * 54.305084f;
    } else {
        adj = 0.0f;
        if (self->mode == 2) {
            if (1.0f < d) {
                if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
                    self->vt->hide((ScreenElement*)self);
                }
            }
        }
    }
    held = self->color;
    px = self->w;
    py = self->h;
    ((TextBoxLayout*)out)->Pos(self->x, self->y + adj);
    ((TextBoxLayout*)out)->Size(px, py);
    tmp[0] = held;
    ((TextBoxLayout*)out)->Color(tmp);
    ((TextBoxLayout*)out)->SetHorizontalAlign(0);
    ((TextBoxLayout*)out)->SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(out, 0);
    fmt = "%c&1^07~b2a83d%d%%&.";
    sp = str;
    c = GetCyclingGlyph();
    FormatToString(sp, fmt, c, ComputeCompletionPercent(g_saveData));
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(buf, sp, self->font, 0);
    DrawWrappedAlignedText(buf, out, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
