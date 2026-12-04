// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "pause_menu_page.h"
#include "asm_func.h"
#include "key_id.h"
#include "functions/iop_commands.h"
#include "functions/text_format.h"

// Types other files define, named by the parameters of their functions declared here.
struct PauseMenu;

// The sector check's state, the word before this file's .data: GCC aligns the read errors
// (24 bytes) to 8, so a .data that started at 0x2613EC would put them at 0x261400.
extern s32 g_discSectorCheckState;

// The file's .data, in retail's order: the drive's state, the last result of a read request
// and the read errors.
s32 g_discStatus = -1;
s32 g_lastDiscReadResult = 0;
s32 g_discReadErrors[6] = { 0, 0, 0, 0, 0, 0 };

// In another stretch of .rodata (global_tables.cpp defines them): the read mode, the checked sector
// and its CRC-32.
extern const u32 g_discCheckReadMode;
extern const u32 g_discCheckSector;
extern const u32 g_discCheckExpectedCrc[2];
extern u8 D_002701B8[];
extern u8 g_discCheckSectorBuffer[];
extern u32 g_crc32Table[];
extern u8 g_pauseMenuElement[];

struct ReadMode;
s32 StartDiscRead(s32 a0, s32 a1, void* a2, ReadMode* a3);
extern "C" s32 CheckDiscChanged(s32 value, s32* out);
extern "C" u32 SendDiscSCommand22(u32 value);
extern "C" s32 ReadDiscSectors(s32 lsn, s32 sectors, void* buffer, ReadMode* mode);
extern "C" s32 SyncDiscNCommand(s32 mode);
extern "C" s32 GetDiscError();
s32 RefreshDiscStatus(void);
s32 TestDiscReadDone(s32 value);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);

// Restarts the disc sector check from its first state (waiting for a disc change).
void ResetDiscSectorCheck(void)
{
    g_discSectorCheckState = 3;
}

// The second word of a key (GetKeyedDataSize, func_0018C1E8, hands it one).
s32 GetKeyIdSecond(KeyId* key)
{
    return key->second;
}

// Rewrites a disc path in place into the 8.3 form the disc's file system wants: upper case, ";1"
// appended unless it ends in a separator, components cut to 8 characters and extensions to 3,
// characters outside A-Z and 0-9 replaced by '_' and the separators replaced by zeros. Gives the
// number of components.
s32 NormalizeDiscPath(s8* path)
{
    UppercaseString((char*)path);
    s32 len = GetStringLength((const char*)path);
    if (len != 0) {
        s8 last = path[len - 1];
        if (last != '\\' && last != '/') {
            AppendString(path, ";1");
            len = GetStringLength((const char*)path);
        }
    }
    s8* end = path + len;
    s8* out = path;
    s8* in = path;
    s32 count = 0;
    s32 n = 0;
    s32 max = 8;
    while (in < end) {
        switch (*in) {
        case '/':
        case '\\':
            if (n != 0) {
                *out++ = 0;
                n = 0;
                max = 8;
                count++;
            }
            break;
        case '.':
            if (n != 0 && max == 8) {
                *out++ = *in;
                n = 0;
                max = 3;
            }
            break;
        case ';':
            if (n != 0 && in == end - 2 && in[1] == '1') {
                *out++ = *in++;
                *out++ = *in;
                n += 2;
                break;
            }
        default:
            if (n < max) {
                if ((u8)(*in - 'A') < 26 || (u8)(*in - '0') < 10) {
                    *out++ = *in;
                } else {
                    *out++ = '_';
                }
                n++;
            }
            break;
        }
        in++;
    }
    if (n != 0) {
        *out = 0;
        count++;
    }
    return count;
}

extern "C" s32 GetDiscStatus();

// Takes the drive's status into g_discStatus and says whether it is 0x14. The store is
// repeated until the word reads back as the status: a back edge made by hand, so no loop notes
// (a `while` gives the same code with the loop's aligned label and its weighted references;
// docs/toolchain/gcse.md, "A %hi copied into a second register").
s32 RefreshDiscStatus(void)
{
    s32 status = GetDiscStatus();
    if (g_discStatus != status) {
again:
        g_discStatus = status;
        if (g_discStatus != status) goto again;
    }
    return g_discStatus == 0x14;
}

// When the disc status is 0x14, sends the second disc client's command 0x22; LoadIopModules calls
// it between its disc status waits.
void SendDiscCommand22WhenReady(void)
{
    if (g_discStatus == 0x14) {
        SendDiscSCommand22(2);
    }
}

// Does nothing.
void InitDiscAccessModule(void) {}

// A small state machine that checks the disc is still the right one: state 3 waits for a disc
// change and then pauses the game on a message page, state 1 waits for the drive to be ready and
// starts reading a fixed sector, and state 2 compares the CRC-32 of that sector with the expected
// value (a mismatch goes back to state 1, a match clears the message and returns to state 3).
void StepDiscSectorCheck(void)
{
    s32 tmp[1];
    s32 s1;
    switch (g_discSectorCheckState) {
    case 3:
        if (CheckDiscChanged(2, tmp) != 0) {
            if (tmp[0] != 0) {
                if (RefreshDiscStatus() == 0) {
                    SetPauseMenuLayerPage((PauseMenu*)g_pauseMenuElement, 2, PAUSE_MENU_PAGE_DISC_REMOVED);
                    g_discSectorCheckState = 1;
                }
            }
        }
        break;
    case 1:
        s1 = *(s32*)D_002701B8;
        if (s1 == 2) {
            if (RefreshDiscStatus() != 0) {
                if (StartDiscRead((s32)g_discCheckSector, 1, g_discCheckSectorBuffer, (ReadMode*)&g_discCheckReadMode) == 1) {
                    g_discSectorCheckState = s1;
                }
            }
        }
        break;
    case 2:
        if (TestDiscReadDone(0) != 0) {
            u8* p = g_discCheckSectorBuffer;
            u32* tbl = g_crc32Table;
            u32 crc = 0xFFFFFFFF;
            s32 n = 0x7FF;
            do {
                crc = *(u32*)((u8*)tbl + (((crc ^ *p) & 0xFF) << 2)) ^ (crc >> 8);
                p++;
                n--;
            } while (n != -1);
            if ((s32)crc != (s32)g_discCheckExpectedCrc[0]) {
                g_discSectorCheckState = 1;
            } else {
                SetPauseMenuLayerPage((PauseMenu*)g_pauseMenuElement, 2, PAUSE_MENU_PAGE_NONE);
                g_discSectorCheckState = 3;
            }
        }
        break;
    }
}

// The path pieces func_00140B60 formats with, after func_001407A8's ";1" in .rodata.
extern const u16 g_discPathRootPrefix[4] = { 0x5C, 0, 0, 0 };
extern const char g_discPathFormat[8] = "%s\\%s";
extern const char g_discDevicePrefix[8] = "cdrom0:";
extern const char g_emptyPathPrefix[4] = "";

// Builds the full disc path of a file name into self: normalised, with backslash separators, behind
// the "cdrom0:" device prefix when flag is set.
void FormatDiscPath(void* self, const char* name, s32 flag)
{
    char buf[256];
    *(u16*)buf = g_discPathRootPrefix[0];
    AppendString((s8*)buf, name);
    s32 n = NormalizeDiscPath((s8*)buf);
    char* p = buf;
    for (s32 i = 1; i < n; i++) {
        p[GetStringLength((const char*)p)] = 0x5C;
    }
    FormatToString((char*)self, g_discPathFormat,
                  flag ? (void*)g_discDevicePrefix : (void*)g_emptyPathPrefix, buf);
}

// Starts a read of count sectors at a sector, retrying until the drive accepts it; after each
// refusal it syncs and records the read error.
void StartDiscReadUntilAccepted(s32 sector, s32 count, void* buffer)
{
    s32 result;
    do {
        result = StartDiscRead(sector, count, buffer, (ReadMode*)&g_discCheckReadMode);
        g_lastDiscReadResult = result;
        if (result != 1) { SyncDiscRead(0); g_discReadErrors[0] = GetDiscReadError(); }
    } while (result != 1);
}

// The same retry loop as StartDiscReadUntilAccepted, through the direct (non-IOP) read functions.
void StartLowLevelDiscReadUntilAccepted(s32 sector, s32 count, void* buffer)
{
    s32 result;
    do {
        result = ReadDiscSectors(sector, count, buffer, (ReadMode*)&g_discCheckReadMode);
        g_lastDiscReadResult = result;
        if (result != 1) { SyncDiscNCommand(0); g_discReadErrors[0] = GetDiscError(); }
    } while (result != 1);
}

// True when the disc read has finished; with 0 it waits for the read, with a positive value it only
// polls.
s32 TestDiscReadDone(s32 value) { s32 result = SyncDiscRead((u32)value < 1u); return result == 0; }

LINKER_REMNANT(func_00140D88);
