// SPDX-License-Identifier: CC0-1.0
// The game's disc access, 0x140790 to 0x140D90: the drive's status, the check that the disc in the
// drive is still the game's (a CRC-32 of one sector, after a disc change that leaves the drive not
// ready), the disc paths of the few files the game opens by name (the IOP image and modules,
// LoadIopModules) and the sector reads that retry until the drive takes them. Every other read is
// by sector: a key record names the data (its sector and size hidden by XOR, docs/DISC.md), and the
// buffered stream reads it through StartDiscReadUntilAccepted or
// StartLowLevelDiscReadUntilAccepted. The name is ours, after its role.
#include "common.h"
#include "pause_menu_page.h"
#include "asm_func.h"
#include "key_id.h"
#include "screen_element.h"
#include "disc_read_mode.h"
#include "functions/iop_commands.h"
#include "functions/text_format.h"

// The sector check's state, the word just before this file's .data.
extern s32 g_discSectorCheckState;

// In another stretch of .rodata (global_tables.cpp defines them): the read mode every read here
// passes, the checked sector and its CRC-32.
extern const u32 g_discReadMode;
extern const u32 g_discCheckSector;
extern const u32 g_discCheckExpectedCrc[2];
extern s32 g_pauseMenuMode;
extern u8 g_discCheckSectorBuffer[];
extern u32 g_crc32Table[];

extern "C" s32 CheckDiscChanged(s32 value, s32* out);
extern "C" u32 SendDiscSCommand22(u32 value);
extern "C" s32 ReadDiscSectors(s32 lsn, s32 sectors, void* buffer, DiscReadMode* mode);
extern "C" s32 SyncDiscNCommand(s32 mode);
extern "C" s32 GetDiscError();
extern "C" s32 GetDiscStatus();
s32 TestDiscReadDone(s32 value);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);

// The file's .data: the drive's state, the last result of a read request and the read errors (only
// word 0 is ever written, with the error after a refused read, and nothing reads them).
s32 g_discStatus = -1;
s32 g_lastDiscReadResult = 0;
s32 g_discReadErrors[6] = { 0, 0, 0, 0, 0, 0 };

// The drive status RefreshDiscStatus waits for: a disc in place and ready to read [inference].
#define DISC_STATUS_READY 0x14

// The states of StepDiscSectorCheck (g_discSectorCheckState).
enum DiscSectorCheckState {
    DISC_CHECK_STATE_READ_SECTOR = 1,   // a new disc is in: start reading the check sector
    DISC_CHECK_STATE_VERIFY_SECTOR = 2, // the read is under way: compare its CRC-32 when done
    DISC_CHECK_STATE_WAIT_CHANGE = 3    // the disc is good: wait for it to be changed
};

// The sector size the check's CRC-32 covers.
#define DISC_SECTOR_SIZE 0x800

// The type NormalizeDiscPath reads the path's characters as: PAL reads them unsigned. (The path
// stays an s8* parameter in both, so PAL's reads need the casts to it.)
#ifdef VERSION_EU
typedef u8 DiscPathChar;
#else
typedef s8 DiscPathChar;
#endif

// Restarts the disc sector check from its first state (waiting for a disc change).
void ResetDiscSectorCheck(void)
{
    g_discSectorCheckState = DISC_CHECK_STATE_WAIT_CHANGE;
}

// The second word of a key (GetKeyedDataSize, hands it one).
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
    // Upper-case the path and give a file name the version suffix ";1"
    UppercaseString((char*)path);
    s32 len = GetStringLength((const char*)path);
    if (len != 0) {
        DiscPathChar last = path[len - 1];
        if (last != '\\' && last != '/') {
            AppendString(path, ";1");
            len = GetStringLength((const char*)path);
        }
    }
    DiscPathChar* end = (DiscPathChar*)path + len;
    DiscPathChar* out = (DiscPathChar*)path;
    DiscPathChar* in = (DiscPathChar*)path;
    s32 count = 0;
    s32 componentLength = 0;
    s32 componentLimit = 8;
    // Copy each component back in place, cut to 8 characters before its dot and 3 after it
    while (in < end) {
        switch (*in) {
        // A separator ends a component that has characters
        case '/':
        case '\\':
            if (componentLength != 0) {
                *out++ = 0;
                componentLength = 0;
                componentLimit = 8;
                count++;
            }
            break;
        // The first dot of a component starts its extension
        case '.':
            if (componentLength != 0 && componentLimit == 8) {
                *out++ = *in;
                componentLength = 0;
                componentLimit = 3;
            }
            break;
        // The ";1" at the very end is copied whole; any other ';' falls through to be replaced
        case ';':
            if (componentLength != 0 && in == end - 2 && in[1] == '1') {
                *out++ = *in++;
                *out++ = *in;
                componentLength += 2;
                break;
            }
        // Any other character counts toward the limit, as '_' when not a letter or a digit
        default:
            if (componentLength < componentLimit) {
                if ((u8)(*in - 'A') < 26 || (u8)(*in - '0') < 10) {
                    *out++ = *in;
                } else {
                    *out++ = '_';
                }
                componentLength++;
            }
            break;
        }
        in++;
    }
    // End the last component
    if (componentLength != 0) {
        *out = 0;
        count++;
    }
    return count;
}

// Takes the drive's status into g_discStatus and says whether it is DISC_STATUS_READY. The store
// is repeated until the word reads back as the status.
s32 RefreshDiscStatus(void)
{
    s32 status = GetDiscStatus();
    if (g_discStatus != status) {
again:
        g_discStatus = status;
        if (g_discStatus != status) goto again;
    }
    return g_discStatus == DISC_STATUS_READY;
}

// When the disc is ready, sends the second disc client's command 0x22; LoadIopModules calls
// it between its disc status waits.
void SendDiscCommand22WhenReady(void)
{
    if (g_discStatus == DISC_STATUS_READY) {
        SendDiscSCommand22(2);
    }
}

// Does nothing.
void InitDiscAccessModule(void) {}

// A small state machine that checks the disc is still the right one, stepped once a frame: it
// waits for a disc change and then pauses the game on the disc-removed page, waits for the drive
// to be ready and starts reading a fixed sector, and compares the CRC-32 of that sector with the
// expected value (a mismatch reads again, a match closes the page and waits for the next change).
void StepDiscSectorCheck(void)
{
    s32 changed[1];
    switch (g_discSectorCheckState) {
    // Waiting for a disc change; a drive no longer ready shows the disc-removed page
    case DISC_CHECK_STATE_WAIT_CHANGE:
        if (CheckDiscChanged(2, changed) != 0) {
            if (changed[0] != 0) {
                if (RefreshDiscStatus() == 0) {
                    SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_DISC_ERROR, PAUSE_MENU_PAGE_DISC_REMOVED);
                    g_discSectorCheckState = DISC_CHECK_STATE_READ_SECTOR;
                }
            }
        }
        break;
    // The drive is back: read the check sector
    case DISC_CHECK_STATE_READ_SECTOR:
        if (g_pauseMenuMode == SCREEN_ELEMENT_MODE_SHOWN) {
            if (RefreshDiscStatus() != 0) {
                if (StartDiscRead((s32)g_discCheckSector, 1, g_discCheckSectorBuffer, (DiscReadMode*)&g_discReadMode) == 1) {
                    g_discSectorCheckState = DISC_CHECK_STATE_VERIFY_SECTOR;
                }
            }
        }
        break;
    // The sector is read: compare its CRC-32 (table-driven, reflected) with the expected one
    case DISC_CHECK_STATE_VERIFY_SECTOR:
        if (TestDiscReadDone(0) != 0) {
            u8* byte = g_discCheckSectorBuffer;
            u32* table = g_crc32Table;
            u32 crc = 0xFFFFFFFF;
            s32 remaining = DISC_SECTOR_SIZE - 1;
            do {
                // The table's entry for the low byte of crc ^ *byte.
                crc = *(u32*)((u8*)table + (((crc ^ *byte) & 0xFF) << 2)) ^ (crc >> 8);
                byte++;
                remaining--;
            } while (remaining != -1);
            if (crc != g_discCheckExpectedCrc[0]) {
                g_discSectorCheckState = DISC_CHECK_STATE_READ_SECTOR;
            } else {
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_DISC_ERROR, PAUSE_MENU_PAGE_NONE);
                g_discSectorCheckState = DISC_CHECK_STATE_WAIT_CHANGE;
            }
        }
        break;
    }
}

// The path pieces FormatDiscPath formats with, after NormalizeDiscPath's ";1" in .rodata.
extern const u16 g_discPathRootPrefix[4] = { 0x5C, 0, 0, 0 };
extern const char g_discPathFormat[8] = "%s\\%s";
extern const char g_discDevicePrefix[8] = "cdrom0:";
extern const char g_emptyPathPrefix[4] = "";

// Builds the full disc path of a file name into self: normalized, with backslash separators, behind
// the "cdrom0:" device prefix when withDevice is set.
void FormatDiscPath(void* self, const char* name, s32 withDevice)
{
    char buf[256];
    // Start with a root separator ("\\" and its terminator, copied as one halfword)
    *(u16*)buf = g_discPathRootPrefix[0];
    AppendString((s8*)buf, name);
    s32 parts = NormalizeDiscPath((s8*)buf);
    // NormalizeDiscPath ended each component with a zero: turn all but the last back into '\\'
    char* path = buf;
    for (s32 i = 1; i < parts; i++) {
        path[GetStringLength((const char*)path)] = '\\';
    }
    FormatToString((char*)self, g_discPathFormat,
                  withDevice ? (void*)g_discDevicePrefix : (void*)g_emptyPathPrefix, buf);
}

// Starts a read of count sectors at a sector, retrying until the drive accepts it, with no limit:
// after each refusal it waits for the drive's current command and records the read error, and
// nothing else reacts to it. The stream's reads (SectorReadIssue) come here; an error found when a
// read ends is the stream's own to retry (RefillBufferedStreamFromSectors).
void StartDiscReadUntilAccepted(s32 sector, s32 count, void* buffer)
{
    s32 result;
    do {
        result = StartDiscRead(sector, count, buffer, (DiscReadMode*)&g_discReadMode);
        g_lastDiscReadResult = result;
        if (result != 1) { SyncDiscRead(0); g_discReadErrors[0] = GetDiscReadError(); }
    } while (result != 1);
}

// The same retry loop as StartDiscReadUntilAccepted, through the direct (non-IOP) read functions.
void StartLowLevelDiscReadUntilAccepted(s32 sector, s32 count, void* buffer)
{
    s32 result;
    do {
        result = ReadDiscSectors(sector, count, buffer, (DiscReadMode*)&g_discReadMode);
        g_lastDiscReadResult = result;
        if (result != 1) { SyncDiscNCommand(0); g_discReadErrors[0] = GetDiscError(); }
    } while (result != 1);
}

// True when the disc read has finished: with 0 it only polls (StepDiscSectorCheck, once a frame),
// with any other value it waits for the read to end.
s32 TestDiscReadDone(s32 value)
{
    s32 result = SyncDiscRead((u32)value < 1u);
    return result == 0;
}

LINKER_REMNANT(func_00140D88);
