// SPDX-License-Identifier: CC0-1.0
// The memory card in the console's first slot: what is on it, and the game's three save slots as read
// from it.
#ifndef MEMORY_CARD_H
#define MEMORY_CARD_H

#include "common.h"
#include "game_progress.h"

struct MemoryCard;

// The one memory card (memory_card.cpp).
extern MemoryCard g_memoryCard;

// What a poll or a job found out about the card (MemoryCard::state).
enum MemoryCardState {
    MEMORY_CARD_STATE_NONE = -1,
    MEMORY_CARD_STATE_CHECKING = 0,
    MEMORY_CARD_STATE_NO_CARD = 1,
    MEMORY_CARD_STATE_UNFORMATTED = 2,
    MEMORY_CARD_STATE_FORMATTED = 3,    // and no save on it, unless it is still to be loaded
    MEMORY_CARD_STATE_FULL = 4,         // no save on it and no room for one
    MEMORY_CARD_STATE_SLOTS_LOADED = 5  // the save's three slots are in memory
};

// Whether the player hears about the card's state (MemoryCard::displayMode).
enum MemoryCardDisplayMode {
    MEMORY_CARD_DISPLAY_OFF = 0,
    MEMORY_CARD_DISPLAY_REPORT = 1,     // the pause menu opens a dialog about it
    MEMORY_CARD_DISPLAY_DISMISSED = 2   // the player closed the dialog
};

// What the memory card's functions and the background job return (BackgroundJob::result).
enum MemoryCardResult {
    MEMORY_CARD_OK = 0,
    MEMORY_CARD_NO_SPACE = 1,
    MEMORY_CARD_FORMAT_FAILED = 4,
    MEMORY_CARD_SHORT_WRITE = 7,            // fewer bytes written than asked
    MEMORY_CARD_SHORT_READ = 8,             // fewer bytes read than asked
    MEMORY_CARD_CHANGED_FORMATTED = 9,      // another card, formatted
    MEMORY_CARD_CHANGED_UNFORMATTED = 10,   // another card, unformatted
    MEMORY_CARD_NO_CARD = 11,
    MEMORY_CARD_UNFORMATTED = 12,
    MEMORY_CARD_BAD_PATH = 13,
    MEMORY_CARD_NOT_FOUND = 14,
    MEMORY_CARD_NOT_A_SAVE = 20,            // a directory, a hidden file, a PS1 save or a file not marked executable
    MEMORY_CARD_ALREADY_EXISTS = 24,
    MEMORY_CARD_BAD_CHECKSUM = 27,
    MEMORY_CARD_BAD_SAVE = 28,              // a slot file of the wrong size or format
    MEMORY_CARD_PENDING = 29,               // the call runs: SyncMemoryCardResult waits for it
    MEMORY_CARD_IMMEDIATE = 30,             // the call returned a result at once; also an error of call 21, which is never made
    MEMORY_CARD_ERROR = 31,
    MEMORY_CARD_SYNC_RUNNING = 32,          // the call, or the background job, still runs
    MEMORY_CARD_SYNC_DONE = 33,             // the call has ended
    MEMORY_CARD_SYNC_NO_REQUEST = 34,       // no call was made, or no job was started
    MEMORY_CARD_TOO_MANY_ENTRIES = 37,
    MEMORY_CARD_KEY_NOT_OPENED = 39,        // the disc file to copy could not be opened
    MEMORY_CARD_NO_SLOT = 44                // no save slot is in use, or none is picked
};

// A file of the card, as its directory describes it.
struct CardFileInfo {
    char name[68];
    s32 size;
    union {
        s32 flags;          // CardFileFlag bits
        struct {
            u8 flagsLow[2];
            u8 createdMonth;
            u8 createdDay;
        };
    };
    u16 createdYear;
    u8 createdHour;
    u8 createdMinute;
    u8 createdSecond;
    u8 reserved;
    u8 modifiedMonth;
    u8 modifiedDay;
    u16 modifiedYear;
    u8 modifiedHour;
    u8 modifiedMinute;
    u8 modifiedSecond;
};

typedef char check_CardFileInfo[sizeof(CardFileInfo) == 0x5C ? 1 : -1];

struct CardSlot {
    GameProgress data;      // of the saved game, if there is one (IS_CARD_SLOT_EMPTY)
    CardFileInfo info;      // of the slot's file
};

typedef char check_CardSlot[sizeof(CardSlot) == 0x1A5C ? 1 : -1];

// Whether no game is saved in a slot: every saved one has been played for some time.
#define IS_CARD_SLOT_EMPTY(slot) ((slot)->data.totalTime == 0.0f)

#define MEMORY_CARD_SLOT_COUNT 3

struct MemoryCard {
    u8 reserved[4];         // unused
    s32 port;               // the console's memory card slot, and the card's slot on a multitap
    s32 slot;
    s32 state;              // MemoryCardState
    f32 stateTime;          // when the state was entered
    s32 targetState;        // the state the last job found, entered at the next update
    s32 displayMode;        // MemoryCardDisplayMode
    f32 displayModeTime;    // when displayMode was set
    f32 nextPollTime;
    s32 cardType;           // the card's kind, its free space and whether it is formatted, as GetCardInfo
    s32 freeBlocks;         // last found them
    s32 formatted;
    CardSlot slots[MEMORY_CARD_SLOT_COUNT];
    CardSlot* saveSlot;     // the slot the game being played is saved to, or null
    CardSlot* newestSlot;   // the slot saved last, which the title screen offers to resume, or null
    CardSlot* pickedSlot;   // the slot chosen in the pause menu to be saved to or erased
};

typedef char check_MemoryCard[sizeof(MemoryCard) == 0x4F50 ? 1 : -1];

#endif
