// SPDX-License-Identifier: CC0-1.0
// The game's disc access: the type of the disc in the drive, the check that it is still the game's
// (a CRC-32 of one sector, after the tray has been opened), the disc paths of the few files the
// game opens by name (the IOP image and modules, LoadIopModules) and the sector reads that retry
// until the drive takes them. Every other read is by sector: a disc file key names the data
// (disc_file_key.h), and the buffered stream reads it through
// StartDiscReadUntilAccepted or StartLowLevelDiscReadUntilAccepted.
#include "common.h"
#include "crc32.h"
#include "pause_menu_page.h"
#include "disc_file_range.h"
#include "libc.h"
#include "screen_element.h"
#include "disc_sync.h"
#include "functions/iop_commands.h"
#include "functions/text_format.h"
#include "functions/pause_menu.h"
#include "functions/cdvd.h"
#include "functions/disc_access.h"
#include "functions/global_tables.h"
#include "functions/screen_element_set.h"
#include "functions/switch.h"

// The size of a data sector.
#define DISC_SECTOR_SIZE 2048

// The sector the disc check reads.
u8 g_discCheckSectorBuffer[DISC_SECTOR_SIZE] __attribute__((aligned(64)));

s32 g_discType = -1;            // the type of the disc in the drive (GetDiscType)
s32 g_lastDiscReadResult = 0;   // what the last read request returned: 1 when the drive took it
s32 g_discReadErrors[6] = { 0 }; // the first is the error of the last read the drive refused; the rest are unused

// The characters NormalizeDiscPath keeps of a path component: before its dot, and after it.
#define DISC_NAME_LENGTH 8
#define DISC_EXTENSION_LENGTH 3

// The type NormalizeDiscPath reads the path's characters as: PAL reads them unsigned.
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

// The size in bytes of a file of the disc.
s32 GetDiscFileRangeSize(DiscFileRange* range)
{
    return range->size;
}

// Rewrites a disc path in place into the 8.3 form the disc's file system wants: upper case, ";1"
// appended unless it ends in a separator, components cut to 8 characters and extensions to 3,
// characters outside A-Z and 0-9 replaced by '_' and the separators replaced by zeros. Returns
// the number of components.
s32 NormalizeDiscPath(char* path)
{
    // Upper-case the path and give a file name the version suffix ";1".
#ifdef VERSION_EU
    UppercaseByteString(path);
#else
    UppercaseString(path);
#endif
    s32 len = GetStringLength(path);
    if (len != 0) {
        DiscPathChar last = path[len - 1];
        if (last != '\\' && last != '/') {
            AppendString(path, ";1");
            len = GetStringLength(path);
        }
    }
    DiscPathChar* end = (DiscPathChar*)path + len;
    DiscPathChar* out = (DiscPathChar*)path;
    DiscPathChar* in = (DiscPathChar*)path;
    s32 count = 0;
    s32 componentLength = 0;
    s32 componentLimit = DISC_NAME_LENGTH;
    // Copy each component back in place, cut to 8 characters before its dot and 3 after it.
    while (in < end) {
        switch (*in) {
        // A separator ends a component that has characters
        case '/':
        case '\\':
            if (componentLength != 0) {
                *out++ = 0;
                componentLength = 0;
                componentLimit = DISC_NAME_LENGTH;
                count++;
            }
            break;
        // The first dot of a component starts its extension
        case '.':
            if (componentLength != 0 && componentLimit == DISC_NAME_LENGTH) {
                *out++ = *in;
                componentLength = 0;
                componentLimit = DISC_EXTENSION_LENGTH;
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
    // End the last component.
    if (componentLength != 0) {
        *out = 0;
        count++;
    }
    return count;
}

// Records the type of the disc in the drive, and returns it.
static inline s32 SetDiscType(s32 type)
{
    if (g_discType == type) {
        return g_discType;
    }
    g_discType = type;
    return g_discType;
}

// Asks the drive which type of disc it holds, records it in g_discType and returns whether it is a PS2
// DVD, as the game's disc is.
s32 RefreshDiscType(void)
{
    SetDiscType(GetDiscType());
    return g_discType == DISC_TYPE_PS2_DVD;
}

// Sets the drive up to read DVDs when it holds a PS2 DVD.
void SetMediaModeForGameDisc(void)
{
    if (g_discType == DISC_TYPE_PS2_DVD) {
        SetDiscMediaMode(DISC_MEDIA_DVD);
    }
}

// The disc access's startup initializer. There is nothing to set up.
void InitDiscAccessModule(void) {}

// Checks that the disc is still the game's, one step a frame: once the tray has been opened and the
// disc is gone, pauses the game on the disc-removed page, waits for a PS2 DVD, reads a fixed sector
// and compares its CRC-32 with the expected one. A mismatch reads again; a match closes the page
// and waits for the tray to be opened again.
void StepDiscSectorCheck(void)
{
    s32 trayOpened;
    switch (g_discSectorCheckState) {
    // The tray was opened and the game's disc is gone: show the disc-removed page
    case DISC_CHECK_STATE_WAIT_CHANGE:
        if (RequestDiscTray(DISC_TRAY_CHECK, &trayOpened) && trayOpened != 0 && !RefreshDiscType()) {
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_DISC_ERROR, PAUSE_MENU_PAGE_DISC_REMOVED);
            g_discSectorCheckState = DISC_CHECK_STATE_READ_SECTOR;
        }
        break;
    // A PS2 DVD is in: read the check sector
    case DISC_CHECK_STATE_READ_SECTOR:
        if (g_pauseMenuElement.mode == SCREEN_ELEMENT_MODE_SHOWN && RefreshDiscType()) {
            if (StartDiscRead(g_discCheckSector, 1, g_discCheckSectorBuffer, &g_discReadMode) == 1) {
                g_discSectorCheckState = DISC_CHECK_STATE_VERIFY_SECTOR;
            }
        }
        break;
    // The sector is read: compare its CRC-32 with the expected one
    case DISC_CHECK_STATE_VERIFY_SECTOR:
        if (TestDiscReadDone(0)) {
            u8* byte = g_discCheckSectorBuffer;
            const u8* table = (const u8*)g_crc32Table;
            u32 crc = CRC32_INITIAL;
            for (s32 remaining = DISC_SECTOR_SIZE; --remaining != -1;) {
                crc = Crc32AddByte(table, crc, *byte++);
            }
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

// Builds the full disc path of a file name into out: normalized, with backslash separators, behind
// the "cdrom0:" device prefix when withDevice is set.
void FormatDiscPath(void* out, const char* name, s32 withDevice)
{
    char path[256];
    strcpy(path, "\\");
    AppendString(path, name);
    s32 componentCount = NormalizeDiscPath(path);
    // NormalizeDiscPath ended each component with a zero: turn all but the last back into '\\'.
    char* joined = path;
    for (s32 i = 1; i < componentCount; i++) {
        joined[GetStringLength(joined)] = '\\';
    }
    FormatToString((char*)out, "%s\\%s", withDevice ? "cdrom0:" : "", path);
}

// Starts a read of count sectors at a sector, retrying without limit until the drive accepts it:
// after each refusal it waits for the drive's current command and records the error. An error found
// when a read ends is the caller's own to retry (RefillBufferedStreamFromSectors).
void StartDiscReadUntilAccepted(s32 sector, s32 count, void* buffer)
{
    s32 result;
    do {
        result = StartDiscRead(sector, count, buffer, &g_discReadMode);
        g_lastDiscReadResult = result;
        if (result != 1) {
            SyncDiscRead(DISC_SYNC_WAIT);
            g_discReadErrors[0] = GetDiscReadError();
        }
    } while (result != 1);
}

// Like StartDiscReadUntilAccepted, but straight through the CD/DVD library.
void StartLowLevelDiscReadUntilAccepted(s32 sector, s32 count, void* buffer)
{
    s32 result;
    do {
        result = ReadDiscSectors(sector, count, buffer, &g_discReadMode);
        g_lastDiscReadResult = result;
        if (result != 1) {
            SyncDiscNCommand(DISC_SYNC_WAIT);
            g_discReadErrors[0] = GetDiscError();
        }
    } while (result != 1);
}

// Whether the disc read has finished, waiting for it to end when wait is set.
s32 TestDiscReadDone(s32 wait)
{
    s32 busy = SyncDiscRead(wait ? DISC_SYNC_WAIT : DISC_SYNC_POLL);
    return busy == 0;
}
