// SPDX-License-Identifier: CC0-1.0
// PAL's own definition of IsWarpEntryAvailable: whether a map entry is open on the page, with the
// episode and level it looked at (both -1 when not looked at).
s32 IsWarpEntryAvailable(WarpPage* self, s32 entry, s32* outEpisode, s32* outLevel)
{
    s32 episode = -1;   // PAL starts both at -1
    s32 level = -1;
    s32 available = 0;
    if (entry == WARP_ENTRY_HIDEOUT) {
        episode = 0;
        level = 4;   // the hideout's level in episode 0
        available = 1;
    } else {
        s32 slot = self->slot;
        s32 allowed = 1;
        if (slot == 5 && (entry == 1 || entry == 7)) {
            allowed = 0;
        }
        if (entry == WARP_ENTRY_BOSS) {
            if (allowed != 0) {
                if (g_saveData->episodes[slot].levels[WARP_ENTRY_HUB].flags & 1) {
                    s32 episodeFlags = g_saveData->episodes[slot].flags;
                    available = (episodeFlags & g_warpSlotKindMasks[slot]) != 0;
                }
            }
        } else {
            s32 isLevel = entry < WARP_ENTRY_LEVEL_COUNT;
            level = -1;
            if (isLevel) {
                level = entry;
            }
            episode = slot;
            available = 0;
            if (allowed != 0) {
                available = g_saveData->episodes[episode].levels[level].flags & 1;
            }
        }
    }
    if (outEpisode != 0) {
        *outEpisode = episode;
    }
    if (outLevel != 0) {
        *outLevel = level;
    }
    return available;
}
