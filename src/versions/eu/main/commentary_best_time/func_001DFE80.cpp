// SPDX-License-Identifier: CC0-1.0
// PAL: the slots are 12 bytes apart (US 44) and the table ends at +0x18C (US +0x5AC).
struct PalLevelEntry { s32 key; s32 rest[2]; };

void* FindLevelEntry(s32 key)
{
    PalLevelEntry* p = (PalLevelEntry*)g_levelEntries;
    PalLevelEntry* end = (PalLevelEntry*)((u8*)g_levelEntries + 0x18C);
    do {
        if (key != p->key) {
            p++;
        } else {
            return p;
        }
    } while (p < end);
    return 0;
}
