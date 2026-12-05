// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitPromptElement: a copy of the font at PAL's prompt scales (D_eu_0027DBBC, D_eu_0027DBC0),
// the frame font, the two display flags (D_eu_00263EEC equal to 3, and a nonzero field of the
// object D_eu_0026ABE8 holds: US D_00262C84 and D_00269988) and the 16-bit text built by
// func_eu_001AED58.
extern f32 D_eu_0027DBBC;
extern f32 D_eu_0027DBC0;
extern s32 D_eu_00263EEC;
// Read as an aggregate's first word (its neighbours at 0x26ABE4 and 0x26ABEC are written through a base), so the
// load waits behind the stores to self, as retail's does.
extern ResumePromptSource* D_eu_0026ABE8[];
void SetupScreenElementText(PalScreenElement* self);
void RebuildPromptWideText(PalPromptElement* self);

void InitPromptElement(PalPromptElement* self)
{
    SetupScreenElementText(self);
    Font* font = self->font;
    const FontVt* vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)font + vt->adj1), D_eu_0027DBBC, D_eu_0027DBC0);
    if (GetFontById(FONT_ID_COUNTER) != 0) {
        self->frame = &g_promptStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->controllerConnected = D_eu_00263EEC == PAD_CONNECTION_READY;
    self->offersResume = 0;
    s32 offersResume = 0;
    if (D_eu_0026ABE8[0] != 0) {
        if (D_eu_0026ABE8[0]->offersResume != 0.0f) {
            offersResume = 1;
        }
    }
    self->offersResume = offersResume;
    RebuildPromptWideText(self);
}
