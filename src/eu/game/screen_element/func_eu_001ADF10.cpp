// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: formats up to three counts of the episode's record (its keys, vaults and sprints, by
// CountEpisodeLevelFlags) into an 8-bit buffer with US SetEpisodeSummaryText's three formats,
// appends it to the episode's name from the text table widened to 16 bits, and hands that to the
// element's setText (slot 8).
void CountEpisodeLevelFlags(s32 episode, s32* keys, s32* vaults, s32* sprints);
s32 FormatToString(char* dst, const char* fmt, ...);
const char* GetTextTableEntry(s32 id);
void* CopyWideString(void* dst, const u16* src);

void SetEpisodeSummaryWideText(ScreenElement* self, s32 episode)
{
    char counts[0x80];
    u16 text[0x80];
    s32 keys, vaults, sprints;
    CountEpisodeLevelFlags(episode, &keys, &vaults, &sprints);
    EpisodeRecord* record = &g_saveData->episodes[episode];
    char* end = counts;
    counts[0] = 0;
    if (keys != 0) {
        end += FormatToString(end, " &1%d^10~b2a83d/%d~.^.&.&3k&.", record->keysFound, keys);
    }
    if (vaults != 0) {
        end += FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.&.&3v&.", keys != 0 ? " " : "", record->vaultsOpened, vaults);
    }
    if (sprints != 0) {
        FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.h&.", (keys != 0 || vaults != 0) ? " " : "", record->sprintsBeaten, sprints);
    }
    CopyWideString(text, (const u16*)GetTextTableEntry((s32)g_episodeTitles[episode]));
    AppendStringToWide(text, (const u8*)counts);
    self->vt->setText((ScreenElement*)self, (const char*)text);
}
