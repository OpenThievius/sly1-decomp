// SPDX-License-Identifier: CC0-1.0
// Only in PAL: on first use reads the 14 bytes of the ROM version file "rom0:ROMVER" into D_eu_00284650 (printing a message when it cannot open or read it) and returns the buffer.
extern char D_eu_00284650[];
extern const char D_eu_00251270[];
extern const char D_eu_00251280[];
extern const char D_eu_00251298[];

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
    if (D_eu_00284650[0] == 0) {
        s32 fd = func_001F8C30(D_eu_00251270, 1);
        if (fd == -1) {
            PrintFormatted(D_eu_00251280);
        }
        if (ReadFile(fd, D_eu_00284650, ROM_VERSION_LENGTH) == -1) {
            PrintFormatted(D_eu_00251298);
        }
        CloseFile(fd);
    }
    return D_eu_00284650;
}
