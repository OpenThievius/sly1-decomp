// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL (US RebuildPromptText): builds the prompt's 16-bit text on the stack from PAL's text
// table (a line, a separator, an optional third), sets the colour at +0x518 (grey with a
// controller, red without) and passes the text to the element's setText (slot 8).
extern s32 D_eu_0027DBC8[];
extern u8 D_eu_0024E358[];
extern s32 D_eu_002636EC;
const char* GetTextTableEntry(s32 id);
u16* CopyWideString(u16* dst, const char* src);
u16* AppendStringToWide(u16* dst, const u8* src);
u16* AppendWideString(u16* dst, const char* src);

void RebuildPromptWideText(PalPromptElement* self)
{
    u16 text[256];
    Rgba4 c;
    if (self->controllerConnected != 0) {
        c.r = 0x6F;
        c.g = 0x6F;
        c.b = 0x6F;
        c.a = 0xFF;
        *(Rgba4*)&self->rgba = c;
        CopyWideString(text, GetTextTableEntry(D_eu_0027DBC8[self->offersResume != 0]));     // new game or resume
        AppendStringToWide(text, D_eu_0024E358);   // the line break
        AppendWideString(text, GetTextTableEntry(D_eu_0027DBC8[PROMPT_TEXT_MENU]));
        if (D_eu_002636EC >= 2) {
            AppendStringToWide(text, D_eu_0024E358);
            AppendWideString(text, GetTextTableEntry(5));
        }
    } else {
        c.r = 0x6F;
        c.g = 0x1F;
        c.b = 0x1F;
        c.a = 0xFF;
        *(Rgba4*)&self->rgba = c;
        CopyWideString(text, GetTextTableEntry(4));     // "No Controller" [inference]
    }
    self->vt->setText((ScreenElement*)self, (const char*)text);
}
