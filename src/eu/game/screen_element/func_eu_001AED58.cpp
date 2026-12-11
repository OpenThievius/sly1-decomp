// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL (US RebuildPromptText): builds the prompt's 16-bit text on the stack from PAL's text
// table (a line, a separator, an optional third), sets the color at +0x518 (gray with a
// controller, red without) and passes the text to the element's setText (slot 8).
#include "pal_language.h"
const char* GetTextTableEntry(s32 id);
void* CopyWideString(void* dst, const u16* src);
u16* AppendStringToWide(u16* dst, const u8* src);
u16* AppendWideString(u16* dst, u16* src);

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
        CopyWideString(text, (const u16*)GetTextTableEntry((s32)g_promptTexts[self->offersResume != 0]));     // new game or resume
        AppendStringToWide(text, (const u8*)"\n");
        AppendWideString(text, (u16*)GetTextTableEntry((s32)g_promptTexts[PROMPT_TEXT_MENU]));
        if (g_languageCount >= 2) {
            AppendStringToWide(text, (const u8*)"\n");
            AppendWideString(text, (u16*)GetTextTableEntry(5));
        }
    } else {
        c.r = 0x6F;
        c.g = 0x1F;
        c.b = 0x1F;
        c.a = 0xFF;
        *(Rgba4*)&self->rgba = c;
        CopyWideString(text, (const u16*)GetTextTableEntry(4));     // "No Controller" [inference]
    }
    self->vt->setText((ScreenElement*)self, (const char*)text);
}
