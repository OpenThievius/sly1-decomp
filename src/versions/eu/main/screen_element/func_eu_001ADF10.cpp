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

void CountEpisodeLevelFlags(s32 episode, s32* keys, s32* vaults, s32* sprints);
s32 FormatToString(char* dst, const char* fmt, ...);
const char* GetTextTableEntry(s32 id);
u16* CopyWideString(u16* dst, const char* src);

// D_eu_0024E2E8, D_eu_0024E308 and D_eu_0024E328 are US SetEpisodeSummaryText's three formats
// (keys, vaults, sprints); D_eu_0024E2E0 is " " and D_eu_0024E238 "".
void SetEpisodeSummaryWideText(PalScreenElement* self, s32 episode)
{
    char counts[0x80];
    u16 text[0x80];
    s32 keys, vaults, sprints;
    CountEpisodeLevelFlags(episode, &keys, &vaults, &sprints);
    EpisodeRecord* record = &g_saveData->episodes[episode];
    char* end = counts;
    counts[0] = 0;
    if (keys != 0) {
        end += FormatToString(end, (const char*)D_eu_0024E2E8, record->keysFound, keys);
    }
    if (vaults != 0) {
        end += FormatToString(end, (const char*)D_eu_0024E308, keys != 0 ? (const char*)D_eu_0024E2E0 : (const char*)D_eu_0024E238, record->vaultsOpened, vaults);
    }
    if (sprints != 0) {
        FormatToString(end, (const char*)D_eu_0024E328, (keys != 0 || vaults != 0) ? (const char*)D_eu_0024E2E0 : (const char*)D_eu_0024E238, record->sprintsBeaten, sprints);
    }
    CopyWideString(text, GetTextTableEntry(D_eu_0027DB80[episode]));
    AppendStringToWide(text, counts);
    self->vt->setText((ScreenElement*)self, (const char*)text);
}
