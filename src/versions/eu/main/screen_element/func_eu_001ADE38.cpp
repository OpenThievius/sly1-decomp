// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL (US SetElementTextFromEntry): looks up a level's record and name by two keys, builds
// the 16-bit name followed by the record's flag glyphs, and passes it to the element's setText
// (slot 8). D_eu_002636F0 is PAL's g_saveData.
extern GameProgress* D_eu_002636F0;
extern char D_eu_0024E2E0[];

// The two buffers the text is built in.
struct LevelEntryText {
    u16 name[0x80];             // 0x00: the level's name, then the glyphs
    u8 glyphs[0x40];            // 0x100: the flag glyphs (FormatFlagGlyphs)
};

void* CopyWideString(void* out, const void* v);
void FormatFlagGlyphs(void* dest, u8* rec, s32 c);
extern "C" s32 GetStringLength(const char* s);
void AppendStringToWide(void* dest, const void* src);

void SetElementWideTextFromEntry(PalScreenElement* self, s32 level, s32 entry)
{
    LevelEntryText f;
    s32 key = (level << 8) | entry;
    u8* rec = ((u8*)D_eu_002636F0 + (level * 0x44C + 0x10)) + entry * 0x78;
    s32 flags = GetLevelFlags(key);
    char* name = GetLevelName(key);
    CopyWideString(f.name, name);
    u8* text = f.glyphs;
    FormatFlagGlyphs(text, rec, flags);
    if (GetStringLength((const char*)text) != 0) {
        AppendStringToWide(f.name, D_eu_0024E2E0);
        AppendStringToWide(f.name, text);
    }
    self->vt->setText((ScreenElement*)self, (const char*)f.name);
}
