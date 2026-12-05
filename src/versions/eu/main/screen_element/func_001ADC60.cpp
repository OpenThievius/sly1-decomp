// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitTitleElement: a copy of the font at the title's scales (D_eu_0027DB98, D_eu_0027DB9C),
// the frame font (D_eu_0027DBA0, PAL's g_titleStyle), and the icon's record: the element takes its
// size when there is one, else the title's text from PAL's text table (entry 0xB).
extern f32 D_eu_0027DB98;
extern f32 D_eu_0027DB9C;
extern FrameStyle D_eu_0027DBA0;

void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);
const char* GetTextTableEntry(s32 id);

void InitTitleElement(PalTitleElement* self)
{
    SetupScreenElementText(self);
    Font* font = self->font;
    // the class's this-adjustment from its vtable, not a field
    self->font = font->vt->clone((Font*)((u8*)font + font->vt->adj1), D_eu_0027DB98, D_eu_0027DB9C);
    if (GetFontById(FONT_ID_COUNTER) != 0) {
        self->frame = &D_eu_0027DBA0;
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
