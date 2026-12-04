// SPDX-License-Identifier: CC0-1.0
// PAL's ComputeCompletedGoals: the same rule as US's (src/main/game_progress.cpp), over PAL's level
// table, whose entries are 0xAC bytes (the id at +0xA0, the LevelFlag bits at +0xA8).

struct Ent_eu_001608C8 { u8 pad[0xA0]; s32 key; u8 pad2[4]; s32 flags; };
struct Row_eu_001608C8 { s32 f0; u8 pad[0x448]; };

s32 ComputeCompletedGoals(void)
{
    Ent_eu_001608C8* e = (Ent_eu_001608C8*)g_levelInfos;
    Ent_eu_001608C8* end = (Ent_eu_001608C8*)((u8*)g_levelInfos + 0x1EE8);
    s32 mask = 0xE;
    do {
        s32* p = (s32*)GetLevelRecord(e->key);
        mask &= (~e->flags | *p);
        e++;
    } while (e < end);
    s32 keep = ~2;
    u8* base = (u8*)g_saveData;
    Row_eu_001608C8* r = (Row_eu_001608C8*)(base + 0x8A4);
    for (s32 i = 4; i >= 0; i--) {
        if ((r->f0 & 0x20) == 0) {
            mask &= keep;
        }
        r++;
    }
    return mask;
}
