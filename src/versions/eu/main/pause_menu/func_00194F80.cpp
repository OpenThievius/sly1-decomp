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
    f32 boxX;
    f32 boxY;
    f32 boxHeight;
    f32 boxWidth;
    f32 pulse;
    f32 targetFade;
    s32 alpha;
    PalMenuPage* menu;
    f32 lineHeight;
    f32 ruleY;
    f32 itemX;
    s32 i;
    s32 page;

    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    // The box at the slide's blend: from a point at its centre to its full size.
    {
        f32 fullWidth = self->w;
        f32 fullHeight = self->h;
        f32 slide = self->blend;
        f32 centerX = self->shownX + fullWidth * 0.5f;
        f32 centerY = self->shownY + fullHeight * 0.5f;
        boxWidth = fullWidth * slide;
        boxX = self->shownX * slide + centerX * (1.0f - slide);
        boxY = self->shownY * slide + centerY * (1.0f - slide);
        boxHeight = fullHeight * slide;
    }
    // A pulse from 0 to 1; on the paused page with nothing above the menu the menu fades by
    // D_00262CEC.
    pulse = Sine(g_gameClock.elapsed * PAUSE_MENU_PULSE_RATE) * 0.5f + 0.5f;
    page = self->page;
    menu = &((PalMenuPage*)&g_pauseMenuPages)[page];
    targetFade = 1.0f;
    if (page == PAUSE_MENU_PAGE_PAUSED && g_elementStack.count == 2) {
        targetFade = 1.0f - D_00262CEC;
    }
    self->fade = ApproachValueWithRamp(self->fade, targetFade, g_gameClock.step, (RampProfile*)g_fadeRampProfile, 0);
    alpha = (u8)(s32)(self->fade * 255.0f);
    // The box, pulsing toward grey on pages without choices (the "please wait" pages).
    if (self->frame != 0) {
        PalTextBoxLayout layout;
        s32 backColor = 0xFF808080;
        layout.Pos(boxX, boxY);
        layout.Size(boxWidth, boxHeight);
        {
            LayoutRgba colorWords;
            colorWords.value = backColor;
            layout.Color((s32*)&colorWords);
        }
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        SetTextLayoutVerticalPlacement(&layout, 0);
        Rgba4 savedColor = *(Rgba4*)&self->frame->color;
        {
            Rgba4 faded = savedColor;
            faded.a = alpha;
            *(Rgba4*)&self->frame->color = faded;
        }
        if (menu->count == 0) {
            FrameStyle* frame = self->frame;
            Rgba4 waitGrey;
            waitGrey.r = PAUSE_MENU_WAIT_GREY;
            waitGrey.g = PAUSE_MENU_WAIT_GREY;
            waitGrey.b = PAUSE_MENU_WAIT_GREY;
            waitGrey.a = alpha;
            Rgba4 pulsed;
            LerpColor::Do(&pulsed, *(Rgba4*)&frame->color, waitGrey, pulse * pulse);
            *(Rgba4*)&frame->color = pulsed;
        }
        DrawBoxWithFont::Do(self->frame, &layout, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = savedColor;
    }
    // The title (a text id, -1 for none), wrapped into the element's lines and centred at the
    // top; the items start under it.
    if (menu->title != -1) {
        PalTextReader reader;
        PalTextBoxLayout layout;
        Rgba4 titleColor;
        f32 scale = menu->titleScale * self->blend;
        PushFontScale(self->font, scale, scale);
        InitTextReaderFromTextTable(&reader, menu->title, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, self->blend * 500.0f);
        titleColor.r = PAUSE_MENU_TITLE_GREY;
        titleColor.g = PAUSE_MENU_TITLE_GREY;
        titleColor.b = PAUSE_MENU_TITLE_GREY;
        titleColor.a = alpha;
        PalSetupLayout::Do(&layout, boxX, boxY, boxWidth, boxHeight, *(s32*)&titleColor, &self->lines, 1);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        boxY += self->lines.height;
        PopFontScale(self->font);
    }
    // The items: a horizontal row is centred as a whole (two spaces between items), a column item
    // by item. boxY is now the top of the current item.
    ruleY = boxY + -1.0f; // (boxY - 1.0f compiles to another instruction)
    {
        f32 scale = menu->itemScale * self->blend;
        PushFontScale(self->font, scale, scale);
    }
    lineHeight = PauseMenuLineHeight::Of(self->font);
    if (menu->vertical == 0) {
        f32 rowWidth = 0.0f;
        for (s32 item = 0; item < menu->count; item++) {
            PalTextReader reader;
            if (item != 0) {
                rowWidth += PauseMenuItemGap::Of(self->font);
            }
            void* label = GetMenuChoiceLabel(page, menu->items[item]);
            InitWideTextReader(&reader, label, self->font, 0);
            rowWidth += SumTextWidth(&reader);
        }
        itemX = boxX + (boxWidth - rowWidth) * 0.5f;
    }
    for (i = 0; i < menu->count; i++) {
        Rgba4 itemColor;
        f32 grow;
        f32 width;
        void* label;
        f32 grownHeight;
        if (i == self->cursor) {
            Rgba4 c;
            c.r = PAUSE_MENU_CURSOR_GREY;
            c.g = PAUSE_MENU_CURSOR_GREY;
            c.b = (s32)(pulse * 64.0f) + 0x2F;
            c.a = alpha;
            itemColor = c;
            grow = (1.0f - pulse) * PAUSE_MENU_CURSOR_GROWTH + 1.0f;
        } else {
            Rgba4 c;
            c.r = PAUSE_MENU_ITEM_GREY;
            c.g = PAUSE_MENU_ITEM_GREY;
            c.b = PAUSE_MENU_ITEM_GREY;
            c.a = alpha;
            itemColor = c;
            grow = 1.0f;
        }
        // The label's width at the items' scale places it; grown, it stays centred on that place.
        PalTextReader reader;
        label = GetMenuChoiceLabel(page, menu->items[i]);
        InitWideTextReader(&reader, label, self->font, 0);
        width = SumTextWidth(&reader);
        if (menu->vertical != 0) {
            itemX = boxX + (boxWidth - width) * 0.5f;
        }
        {
            f32 scale = menu->itemScale * self->blend * grow;
            PushFontScale(self->font, scale, scale);
        }
        InitWideTextReader(&reader, label, self->font, 0);
        f32 grownWidth = SumTextWidth(&reader);
        grownHeight = PauseMenuLineHeight::Of(self->font);
        PalTextBoxLayout layout;
        PalSetupLayout::Do(&layout, itemX + (width - grownWidth) * 0.5f, boxY + (lineHeight - grownHeight) * 0.5f, boxWidth, grownHeight, *(s32*)&itemColor, 0, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
        if (menu->vertical != 0) {
            boxY += PauseMenuLineHeight::Of(self->font);
        } else {
            itemX += width + PauseMenuItemGap::Of(self->font);
        }
    }
    PopFontScale(self->font);
    // The rule between the title and the choices, across the box, in the menu style's colour.
    if (menu->title != -1 && menu->count != 0) {
        Rgba4 ruleColor = *(Rgba4*)&g_pauseMenuBoxStyle.color;
        ruleColor.a = alpha;
        s32 gsY = PalScreenToGs::Y(ruleY);
        DrawLineSegment(PalScreenToGs::X(boxX), gsY, 0, PalScreenToGs::X(boxX + boxWidth), gsY, 0, &ruleColor, 0);
    }
}
