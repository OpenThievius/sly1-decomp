// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the movie selector: its frame, the cursor's movie title, the 4x4 grid of letters and a
// line under the title (DrawMovieSelector in selection_menus.cpp). PAL: the selector's fields are
// at 0x518 to 0x570 (US 0x208 to 0x260, PalMovieSelector); the alignment flags are (0, 1) and
// PAL's third flag (SetTextLayoutVerticalPlacement) is cleared; the layout's alignment words are
// at +0x18 and +0x1C (the word PAL's layout adds); the default title is text 0xAC
// (GetTextTableEntry), drawn through a text reader (InitWideTextReader, DrawWrappedAlignedText)
// whose 0xC0-byte buffer is declared after the colour's block; the cells go through
// DrawFontString; the line's y is scaled by 0.5462963f and offset by 1920.0f.
const char* GetTextTableEntry(s32 id);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawMovieSelector(PalMovieSelector* self)
{
    S32P frameColor;
    PalCaptionLayout out;

    // The frame, faded by the element's blend.
    frameColor = self->colorWord;
    ((u8*)&frameColor)[3] = (u8)((f32)((u8*)&frameColor)[3] * self->blend);
    f32 p = self->w;
    f32 q = self->h;
    s32 held = frameColor.v;
    out.Pos(self->x, self->y);
    out.Size(p, q);
    {
        S32P slot;
        slot.v = held;
        s32* color = &slot.v;
        out.Color(color);
        out.SetHorizontalAlign(0);
        out.SetVerticalAlign(1);
        out.SetVerticalPlacement(0);
        FrameStyle* h = self->frame;
        if (h != 0) {
            slot = *(S32P*)&h->color;
            ((u8*)&h->color)[3] = (u8)((f32)((u8*)&h->color)[3] * self->blend);
            CaptionDrawer::Draw(self->frame, &out, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
    }
    // The title, then the grid of cells with the cursor's pulsing.
    const char* title = GetTextTableEntry(0xAC);
    if (IsMovieUnlocked(self->cursor) != 0)
        title = GetMovieTitle(self->cursor);
    f32 half = 0.5f;
    PalTextReader loc;
    InitWideTextReader(&loc, title, self->font, 0);
    PalCaptionLayout* o = &out;
    o->Draw(&loc, 0, &g_gsPacketWriter);
    f32 left = 18.0f;
    f32 gap = 12.0f;
    Font* f = GetFontById(4);
    PushUniformFontScale(f, 1.3f);
    f32 cellW = f->Width('_');
    f32 cellH = (f32)f->height * f->sy;
    f32 y0 = self->y + (f32)self->font->height * self->font->sy + gap + cellH * half;
    f32 x0 = self->x + left + cellW * half;
    f32 dx = f->Width('_') + left;
    f32 dy = (f32)f->height * f->sy + gap;
    out.w = 0;
    out.h = 0;
    o->verticalAlign = TEXT_ALIGN_CENTER;
    o->palVerticalAlign = TEXT_ALIGN_CENTER;
    for (s32 i = 0; i < 4; i++) {
        f32 y = y0 + (f32)i * dy;
        for (s32 j = 0; j < 4; j++) {
            f32 x = x0 + (f32)j * dx;
            s32 n = i * 4 + j;
            char s[2] = { IsMovieUnlocked(n) != 0 ? 'a' + n : '_', 0 };
            out.x = x;
            out.y = y;
            f32 k = 1.0f;
            if (n == self->cursor)
                k = (k - (Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f)) * 0.1f + k;
            f32 v = self->blend * (k * 1.3f);
            PushFontScale(f, v, v);
            DrawFontString(f, s, (TextBoxLayout*)&out, 0, &g_gsPacketWriter);
            PopFontScale(f);
        }
    }
    // The line under the title.
    PopFontScale(f);
    s32 y = (s32)(((self->y + (f32)self->font->height * self->font->sy + -1.0f) * 0.5462963f + 1920.0f) * 16.0f);
    S32P slot = *(S32P*)((u8*)&g_movieSelectorFrame + 0x18);
    DrawLineSegment((s32)((self->x + 1728.0f) * 16.0f), y, 0, (s32)((self->x + self->w + 1728.0f) * 16.0f), y, 0,
                    (S32P*)&slot, 0);
}
