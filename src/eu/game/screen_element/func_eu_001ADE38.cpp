// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL (US SetElementTextFromEntry): looks up a level's record and name by its episode and
// level, builds the 16-bit name followed by a space and the glyphs of its goals, if any, and
// passes it to the element's setText (slot 8).
// The two buffers the text is built in.
struct LevelEntryText {
    u16 name[0x80];             // 0x00: the level's name, then the glyphs
    char glyphs[0x40];          // 0x100: the goals' glyphs (FormatFlagGlyphs)
};

void* CopyWideString(void* dst, const u16* src);
void FormatFlagGlyphs(char* text, const LevelRecord* record, u32 levelHas);
extern "C" s32 GetStringLength(const char* s);
u16* AppendStringToWide(u16* dst, const u8* src);

void SetElementWideTextFromEntry(ScreenElement* self, s32 episode, s32 level)
{
    LevelEntryText buffers;
    s32 levelId = (episode << 8) | level;
    LevelRecord* record = &g_saveData->episodes[episode].levels[level];
    u32 levelHas = GetLevelFlags(levelId);
    CopyWideString(buffers.name, (const u16*)GetLevelName(levelId));
    char* glyphs = buffers.glyphs;
    FormatFlagGlyphs(glyphs, record, levelHas);
    if (GetStringLength(glyphs) != 0) {
        AppendStringToWide(buffers.name, (const u8*)" ");
        AppendStringToWide(buffers.name, (const u8*)glyphs);
    }
    self->vt->setText((ScreenElement*)self, (const char*)buffers.name);
}
