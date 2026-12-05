// SPDX-License-Identifier: CC0-1.0
// PAL: reads the text table (LoadWorld, after SkipBufferedBlocks): a count from the stream into D_eu_0027EE8C, a word per entry allocated into
// D_eu_0027ED80, and each entry read as a wide string (ReadBufferedWideString).
extern s32 D_eu_0027EE8C;
extern s32* D_eu_0027ED80;
u16 ReadBufferedU16(BufferedStream* self);
void ReadBufferedWideString(BufferedStream* a0, void** a1);
void LoadTextTable(void* stream)
{
    D_eu_0027EE8C = ReadBufferedU16((BufferedStream*)stream);
    D_eu_0027ED80 = (s32*)AllocateFrontMemory(D_eu_0027EE8C * 4);
    for (s32 i = 0; i < D_eu_0027EE8C; i++) {
        ReadBufferedWideString((BufferedStream*)stream, (void**)&D_eu_0027ED80[i]);
    }
}
