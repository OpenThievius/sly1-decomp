// SPDX-License-Identifier: CC0-1.0
// PAL: reads the text table (LoadWorld, after SkipBufferedBlocks): a count from the stream, a word
// per entry allocated, and each entry read as a wide string (ReadBufferedWideString).
extern s32 g_textTableCount;
extern s32* g_textTableEntries;
u16 ReadBufferedU16(BufferedStream* self);
void ReadBufferedWideString(BufferedStream* a0, void** a1);
void LoadTextTable(void* stream)
{
    g_textTableCount = ReadBufferedU16((BufferedStream*)stream);
    g_textTableEntries = (s32*)AllocateFrontMemory(g_textTableCount * 4);
    for (s32 i = 0; i < g_textTableCount; i++) {
        ReadBufferedWideString((BufferedStream*)stream, (void**)&g_textTableEntries[i]);
    }
}
