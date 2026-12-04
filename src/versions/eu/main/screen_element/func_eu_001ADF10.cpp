// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: formats up to three counts of the episode's record (its keys, vaults and sprints, by
// CountEpisodeLevelFlags) into an 8-bit buffer, appends it to the episode's name from the text
// table (D_eu_0027DB80) widened to 16 bits, and hands that to the element's setText (slot 8).
extern u8 D_eu_0024E2E8[];
extern u8 D_eu_0024E308[];
extern u8 D_eu_0024E238[];
extern u8 D_eu_0024E328[];
extern s32 D_eu_0027DB80[];

void CountEpisodeLevelFlags(s32 id, s32* a, s32* b, s32* c);
s32 FormatToString(char* dst, const char* fmt, ...);
const char* GetTextTableEntry(s32 id);
u16* CopyWideString(u16* dst, const char* src);

void SetEpisodeSummaryWideText(PalScreenElement* self, s32 id)
{
    char buf1[0x80];
    u16 buf2[0x80];
    s32 a, b, c;
    CountEpisodeLevelFlags(id, &a, &b, &c);
    EpisodeRecord* r = (EpisodeRecord*)((u8*)g_saveData + 0x10 + id * 0x44C);
    char* s0 = buf1;
    buf1[0] = 0;
    if (a != 0) {
        s0 += FormatToString(s0, (const char*)D_eu_0024E2E8, r->keysFound, a);
    }
    if (b != 0) {
        s0 += FormatToString(s0, (const char*)D_eu_0024E308, (s32)(a != 0 ? (const char*)D_eu_0024E2E0 : (const char*)D_eu_0024E238), r->vaultsOpened, b);
    }
    if (c != 0) {
        FormatToString(s0, (const char*)D_eu_0024E328, (s32)((a != 0 || b != 0) ? (const char*)D_eu_0024E2E0 : (const char*)D_eu_0024E238), r->sprintsBeaten, c);
    }
    CopyWideString(buf2, GetTextTableEntry(D_eu_0027DB80[id]));
    AppendStringToWide(buf2, buf1);
    self->vt->setText((ScreenElement*)self, (const char*)buf2);
}
