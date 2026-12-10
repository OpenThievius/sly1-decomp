// SPDX-License-Identifier: CC0-1.0
// Returns entry i of the text table when i is in range, otherwise PAL's empty string.
extern s32 g_textTableCount;
extern s32* g_textTableEntries;
extern char g_emptyText[];

const char* GetTextTableEntry(s32 i)
{
    if (i >= 0 && i < g_textTableCount) {
        return (const char*)g_textTableEntries[i];
    }
    return g_emptyText;
}
