// SPDX-License-Identifier: CC0-1.0
// The values the CD/DVD library (src/sdk/cdvd.c) and its callers share. C and C++.
#ifndef DISC_SYNC_H
#define DISC_SYNC_H

/* InitDiscLibrary's modes: set the library up, set it up without checking the disc, close it. */
#define DISC_INIT_MODE_INIT 0
#define DISC_INIT_MODE_NO_CHECK 1
#define DISC_INIT_MODE_EXIT 5

/* The modes of SyncDiscNCommand, SyncDiscSCommand and SyncDiscRead: wait for the running command to
 * end, or only tell whether one is still running. */
#define DISC_SYNC_WAIT 0
#define DISC_SYNC_POLL 1

/* Whether the drive can take a command (WaitDiscReady, PollDiscReady). */
#define DISC_READY 2
#define DISC_NOT_READY 6

/* A disc type (GetDiscType): a PlayStation 2 DVD. */
#define DISC_TYPE_PS2_DVD 0x14

/* A medium the drive is set up to read (SetDiscMediaMode): a DVD. */
#define DISC_MEDIA_DVD 2

/* The bytes of a data sector. */
#define DISC_SECTOR_SIZE 2048

/* The states of the disc check (StepDiscSectorCheck, g_discSectorCheckState). */
enum DiscSectorCheckState {
    DISC_CHECK_STATE_READ_SECTOR = 1,   /* a new disc is in: start reading the check sector */
    DISC_CHECK_STATE_VERIFY_SECTOR = 2, /* the read is under way: compare its CRC-32 when done */
    DISC_CHECK_STATE_WAIT_CHANGE = 3,   /* the disc is good: wait for it to be taken out */
};

/* A request of RequestDiscTray: only tell whether the tray has been opened. */
#define DISC_TRAY_CHECK 2

#endif
