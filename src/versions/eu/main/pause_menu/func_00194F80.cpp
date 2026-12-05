// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: draws a menu box with its title (laid out into the element's line record), its items and a separator line.
// PAL's layout is a word longer (PalTextBoxLayout): the base's horizontalAlign is PAL's line record,
// its verticalAlign PAL's horizontal alignment, and the word added PAL's vertical one.
void SetTextLayoutVerticalPlacement(PalTextBoxLayout* out, s32 v);
PalTextReader* InitTextReaderFromTextTable(PalTextReader* out, s32 id, Font* font, s32 zero);
PalTextReader* InitWideTextReader(PalTextReader* out, void* str, Font* font, s32 zero);
// PAL hands the layout's word at 0x14 the lines it wraps where the US build passes flags: left as
// the free function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(PalTextBoxLayout* out, PalTextLines* lines);
void BreakTextIntoLines(PalTextReader* buf, PalTextLines* lines, f32 w);
void DrawWrappedAlignedText(PalTextReader* buf, PalTextBoxLayout* out, s32 zero, void* data);
f32 SumTextWidth(PalTextReader* buf);
void* GetMenuChoiceLabel(s32 menu, s32 id);

// SetupLayout (pause_menu.cpp) on PAL's layout, its line record handed on.
struct PalSetupLayout { static void Do(PalTextBoxLayout* out, f32 x, f32 y, f32 w, f32 h, s32 color, PalTextLines* lines, s32 flag)
{
    out->Pos(x, y);
    out->Size(w, h);
    LayoutRgba tmp;
    tmp.value = color;
    out->Color((s32*)&tmp);
    SetTextLayoutHorizontalAlign(out, lines);
    out->SetVerticalAlign(flag);
    SetTextLayoutVerticalPlacement(out, 0);
} };

// Slot 9 (draw): as US's, with the title wrapped into the element's lines and the labels as
// 16-bit text.
void DrawPauseMenu(PalPauseMenu* self)
{
    f32 cx;
    f32 cy;
    f32 h;
    f32 w;
    f32 pulse;
    f32 fade;
    s32 alpha;
    PalMenuPage* menu;
    f32 lineH;
    f32 base;
    f32 x;
    s32 i;
    s32 page;

    if (self->mode == 0) {
        return;
    }
    {
        f32 ww = self->w;
        f32 hh = self->h;
        f32 s = self->blend;
        f32 centerX = self->shownX + ww * 0.5f;
        f32 centerY = self->shownY + hh * 0.5f;
        w = ww * s;
        cx = self->shownX * s + centerX * (1.0f - s);
        cy = self->shownY * s + centerY * (1.0f - s);
        h = hh * s;
    }
    // On the main page with nothing above the menu, the box fades by D_00262CEC.
    pulse = Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f;
    page = self->page;
    menu = &((PalMenuPage*)&g_pauseMenuPages)[page];
    fade = 1.0f;
    if (page == 0 && g_elementStack.count == 2) {
        fade = 1.0f - D_00262CEC;
    }
    self->fade = ApproachValueWithRamp(self->fade, fade, g_gameClock.step, (RampProfile*)g_fadeRampProfile, 0);
    alpha = (u8)(s32)(self->fade * 255.0f);
    // The box, pulsing toward grey on pages without choices (the "please wait" pages).
    if (self->frame != 0) {
        PalTextBoxLayout out;
        s32 backColor = 0xFF808080;
        out.Pos(cx, cy);
        out.Size(w, h);
        {
            LayoutRgba colorWords;
            colorWords.value = backColor;
            out.Color((s32*)&colorWords);
        }
        out.SetHorizontalAlign(0);
        out.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&out, 0);
        Rgba4 saved = *(Rgba4*)&self->frame->color;
        {
            Rgba4 t = saved;
            t.a = alpha;
            *(Rgba4*)&self->frame->color = t;
        }
        if (menu->count == 0) {
            FrameStyle* cur = self->frame;
            Rgba4 gray;
            gray.r = 0x6F;
            gray.g = 0x6F;
            gray.b = 0x6F;
            gray.a = alpha;
            Rgba4 res;
            LerpColor::Do(&res, *(Rgba4*)&cur->color, gray, pulse * pulse);
            *(Rgba4*)&cur->color = res;
        }
        DrawBoxWithFont::Do(self->frame, &out, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = saved;
    }
    if (menu->title != -1) {
        PalTextReader buf;
        PalTextBoxLayout out;
        Rgba4 c;
        f32 sc = menu->titleScale * self->blend;
        PushFontScale(self->font, sc, sc);
        InitTextReaderFromTextTable(&buf, menu->title, self->font, 0);
        BreakTextIntoLines(&buf, &self->lines, self->blend * 500.0f);
        c.r = 0x7F;
        c.g = 0x7F;
        c.b = 0x7F;
        c.a = alpha;
        PalSetupLayout::Do(&out, cx, cy, w, h, *(s32*)&c, &self->lines, 1);
        DrawWrappedAlignedText(&buf, &out, 0, &g_gsPacketWriter);
        cy += self->lines.height;
        PopFontScale(self->font);
    }
    // The items: a horizontal row is centred as a whole, a vertical one item by item.
    base = cy + -1.0f;
    {
        f32 sc = menu->itemScale * self->blend;
        PushFontScale(self->font, sc, sc);
    }
    lineH = (f32)self->font->height * self->font->sy;
    if (menu->vertical == 0) {
        f32 total = 0.0f;
        for (s32 k = 0; k < menu->count; k++) {
            PalTextReader buf;
            if (k != 0) {
                total += (f32)self->font->advance * self->font->sx + (f32)self->font->advance * self->font->sx;
            }
            void* str = GetMenuChoiceLabel(page, menu->items[k]);
            InitWideTextReader(&buf, str, self->font, 0);
            total += SumTextWidth(&buf);
        }
        x = cx + (w - total) * 0.5f;
    }
    for (i = 0; i < menu->count; i++) {
        Rgba4 col;
        f32 grow;
        f32 width;
        void* str;
        f32 th;
        if (i == self->cursor) {
            Rgba4 c;
            c.r = 0x6F;
            c.g = 0x6F;
            c.b = (s32)(pulse * 64.0f) + 0x2F;
            c.a = alpha;
            col = c;
            grow = (1.0f - pulse) * 0.1f + 1.0f;
        } else {
            Rgba4 c;
            c.r = 0x5F;
            c.g = 0x5F;
            c.b = 0x5F;
            c.a = alpha;
            col = c;
            grow = 1.0f;
        }
        PalTextReader buf;
        str = GetMenuChoiceLabel(page, menu->items[i]);
        InitWideTextReader(&buf, str, self->font, 0);
        width = SumTextWidth(&buf);
        if (menu->vertical != 0) {
            x = cx + (w - width) * 0.5f;
        }
        {
            f32 sc = menu->itemScale * self->blend * grow;
            PushFontScale(self->font, sc, sc);
        }
        InitWideTextReader(&buf, str, self->font, 0);
        f32 width2 = SumTextWidth(&buf);
        th = (f32)self->font->height * self->font->sy;
        PalTextBoxLayout out;
        PalSetupLayout::Do(&out, x + (width - width2) * 0.5f, cy + (lineH - th) * 0.5f, w, th, *(s32*)&col, 0, 0);
        DrawWrappedAlignedText(&buf, &out, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
        if (menu->vertical != 0) {
            cy += (f32)self->font->height * self->font->sy;
        } else {
            x += width + ((f32)self->font->advance * self->font->sx + (f32)self->font->advance * self->font->sx);
        }
    }
    PopFontScale(self->font);
    // The rule between the title and the choices.
    if (menu->title != -1 && menu->count != 0) {
        Rgba4 c = *(Rgba4*)&g_pauseMenuBoxStyle.color;
        c.a = alpha;
        s32 y = (s32)((base * 0.5462963f + 1920.0f) * 16.0f);
        DrawLineSegment((s32)((cx + 1728.0f) * 16.0f), y, 0, (s32)((cx + w + 1728.0f) * 16.0f), y, 0, &c, 0);
    }
}
