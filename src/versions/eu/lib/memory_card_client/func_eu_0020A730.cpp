// SPDX-License-Identifier: CC0-1.0
// Only in PAL: on first use reads the 14 bytes of the ROM version file "rom0:ROMVER" into g_romVersion (printing a message when it cannot open or read it) and returns the buffer.
// Its three strings lie before memory_card_client's .rodata in PAL, so they are reached by name.
extern char g_romVersion[];
extern const char g_romVersionPath[];
extern const char g_romVersionOpenError[];
extern const char g_romVersionReadError[];

s32 func_001F8C30(const char* name, s32 mode);
s32 ReadFile(s32 fd, void* buf, s32 size);
s32 CloseFile(s32 handle);
extern "C" s32 PrintFormatted(const char* fmt, ...);

// The bytes of the ROM version file read.
#define ROM_VERSION_LENGTH 14

char* ReadRomVersion(void)
{
    // An empty buffer: not read yet. Open the file read-only, read it and close it, reporting a
    // failure to open or read.
    if (g_romVersion[0] == 0) {
        s32 fd = func_001F8C30(g_romVersionPath, 1);
        if (fd == -1) {
            PrintFormatted(g_romVersionOpenError);
        }
        if (ReadFile(fd, g_romVersion, ROM_VERSION_LENGTH) == -1) {
            PrintFormatted(g_romVersionReadError);
        }
        CloseFile(fd);
    }
    return g_romVersion;
}
