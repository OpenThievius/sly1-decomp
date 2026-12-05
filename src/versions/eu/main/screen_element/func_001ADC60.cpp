// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitTitleElement: a copy of the font at the title's scales, the frame font, and the icon's
// record: the element takes its size when there is one, else the title's text from PAL's text
// table (entry 0xB).

void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);
const char* GetTextTableEntry(s32 id);

void InitTitleElement(PalTitleElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_titleFontScaleX, g_titleFontScaleY);
    if (GetFontById(FONT_ID_COUNTER) != 0) {
        self->frame = &g_titleStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    AnimRecord* logo = FindAnimRecord(TITLE_LOGO_ANIM_RECORD);
    self->icon = logo;
    if (logo != 0) {
        SetScreenElementSize(self, TITLE_LOGO_WIDTH, TITLE_LOGO_HEIGHT);
    } else {
        const char* text = GetTextTableEntry(0xB);     // the game's title
        self->vt->setText((ScreenElement*)self, text);
    }
}
