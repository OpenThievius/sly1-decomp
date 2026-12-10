// SPDX-License-Identifier: CC0-1.0
// PAL: the 14 key records LoadWorld (0x1DDDD4) reads from the world's stream follow, data only PAL
// has; GetLoadedKeyRecord (0x1DE018) returns record i.
s32 g_bufferedBlockStart = 0;
const char* g_loadedKeyRecords[14] = { 0 };
