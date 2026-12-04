// SPDX-License-Identifier: CC0-1.0
// Returns the text id 0xA4 of the object FindLevelInfo gives (passing its key through), or PAL's empty string D_eu_0027F0B0 when there is none.
extern char D_eu_0027F0B0[];
struct Obj_eu_00160750 { u8 pad[0xA4]; s32 fA4; };
void* FindLevelInfo(s32 key);
char* GetTextTableEntry(s32 id);

char* GetLevelName(s32 key)
{
    Obj_eu_00160750* o = (Obj_eu_00160750*)FindLevelInfo(key);
    if (o != 0) {
        return GetTextTableEntry(o->fA4);
    }
    return D_eu_0027F0B0;
}
