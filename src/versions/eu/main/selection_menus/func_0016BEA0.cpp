// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the movie selector: its frame, the cursor's movie title, the 4x4 grid of letters and a
// line under the title (DrawMovieSelector in selection_menus.cpp). PAL: the selector's fields are
// at 0x518 to 0x570 (US 0x208 to 0x260, PalMovieSelector); the alignment flags are (0, 1) and
// PAL's third flag (SetTextLayoutVerticalPlacement) is cleared; the layout's alignment words are
// at +0x18 and +0x1C (the word PAL's layout adds); the default title is text 0xAC
// (GetTextTableEntry), drawn through a text reader (InitWideTextReader, DrawWrappedAlignedText)
// whose 0xC0-byte buffer is declared after the colour's block; the cells go through
// DrawFontString; the line goes through PalScreenToGs.
const char* GetTextTableEntry(s32 id);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawMovieSelector(PalMovieSelector* self)
{
    S32P boxColor;
    PalCaptionLayout layout;

    // The box, faded by the element's blend.
    boxColor = self->colorWord;
    FadeColorAlpha(&boxColor, self->blend);
    f32 width = self->w;
    f32 height = self->h;
    s32 boxColorBits = boxColor.v;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    {
        S32P slot;
        slot.v = boxColorBits;
        s32* color = &slot.v;
        layout.Color(color);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(1);
        layout.SetVerticalPlacement(0);
        // The frame, its colour faded for the draw and then put back (written out, as US).
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            slot = *(S32P*)&frame->color;
            ((u8*)&frame->color)[3] = (u8)((f32)((u8*)&frame->color)[3] * self->blend);
            CaptionDrawer::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
    }
    // The title, then the grid of cells with the cursor's pulsing.
    const char* title = GetTextTableEntry(0xAC);
    if (IsMovieUnlocked(self->cursor) != 0)
        title = GetMovieTitle(self->cursor);
    f32 half = 0.5f;
    PalTextReader reader;
    InitWideTextReader(&reader, title, self->font, 0);
    PalCaptionLayout* textLayout = &layout;
    textLayout->Draw(&reader, 0, &g_gsPacketWriter);
    f32 columnGap = 18.0f;
    f32 rowGap = 12.0f;
    Font* cellFont = GetFontById(4);
    PushUniformFontScale(cellFont, 1.3f);
    f32 cellWidth = cellFont->Width('_');
    f32 cellHeight = (f32)cellFont->height * cellFont->sy;
    f32 firstRowY = self->y + (f32)self->font->height * self->font->sy + rowGap + cellHeight * half;
    f32 firstColumnX = self->x + columnGap + cellWidth * half;
    f32 columnPitch = cellFont->Width('_') + columnGap;
    f32 rowPitch = (f32)cellFont->height * cellFont->sy + rowGap;
    layout.w = 0;
    layout.h = 0;
    textLayout->verticalAlign = TEXT_ALIGN_CENTER;
    textLayout->palVerticalAlign = TEXT_ALIGN_CENTER;
    for (s32 row = 0; row < MOVIE_GRID_SIDE; row++) {
        f32 y = firstRowY + (f32)row * rowPitch;
        for (s32 column = 0; column < MOVIE_GRID_SIDE; column++) {
            f32 x = firstColumnX + (f32)column * columnPitch;
            s32 movie = row * MOVIE_GRID_SIDE + column;
            char letter[2] = { IsMovieUnlocked(movie) != 0 ? 'a' + movie : '_', 0 };
            layout.x = x;
            layout.y = y;
            f32 factor = 1.0f;
            if (movie == self->cursor)
                factor = (factor - (Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f)) * 0.1f + factor;
            f32 scale = self->blend * (factor * 1.3f);
            PushFontScale(cellFont, scale, scale);
            DrawFontString(cellFont, letter, (TextBoxLayout*)&layout, 0, &g_gsPacketWriter);
            PopFontScale(cellFont);
        }
    }
    // The line under the title.
    PopFontScale(cellFont);
    s32 lineY = PalScreenToGs::Y(self->y + (f32)self->font->height * self->font->sy + -1.0f);
    S32P lineColor = *(S32P*)&g_movieSelectorFrame.color;
    DrawLineSegment(PalScreenToGs::X(self->x), lineY, 0, PalScreenToGs::X(self->x + self->w), lineY, 0, &lineColor, 0);
}
