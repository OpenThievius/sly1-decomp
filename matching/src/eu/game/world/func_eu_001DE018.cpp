// SPDX-License-Identifier: CC0-1.0
// Returns loaded key record i (one of the 14 LoadWorld reads) for i below 14, else an empty record.
extern const char* g_loadedKeyRecords[];
extern KeyRecord g_emptyKeyRecord;

const char* GetLoadedKeyRecord(u32 i)
{
    if (i < 0xE) {
        return g_loadedKeyRecords[i];
    }
    return (const char*)&g_emptyKeyRecord;
}
