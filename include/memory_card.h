// SPDX-License-Identifier: CC0-1.0
// The memory card in the console's first slot: what is on it, and the game's three save slots as read
// from it.
#ifndef MEMORY_CARD_H
#define MEMORY_CARD_H

#include "common.h"
#include "game_progress.h"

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
    GameProgress data;      // empty while its totalTime is 0
    CardFileInfo info;      // of the slot's file
};

typedef char check_CardSlot[sizeof(CardSlot) == 0x1A5C ? 1 : -1];

#define MEMORY_CARD_SLOT_COUNT 3

struct MemoryCard {
    u8 reserved[4];         // unused
    s32 port;               // the console's memory card slot, and the card's slot on a multitap
    s32 slot;
    s32 state;              // MemoryCardState
    f32 stateTime;          // when the state was entered
    s32 targetState;        // the state the last job found, entered at the next update
    s32 displayMode;        // MemoryCardDisplayMode
    f32 displayModeTime;    // when the mode was set
    f32 nextPollTime;
    s32 cardType;           // what GetCardInfo says of the card
    s32 freeBlocks;
    s32 formatted;
    CardSlot slots[MEMORY_CARD_SLOT_COUNT];
    CardSlot* saveSlot;     // the slot the game being played is saved to, or null
    CardSlot* newestSlot;   // the slot saved last, which the title screen offers to resume, or null
    CardSlot* pickedSlot;   // the slot chosen in the pause menu to be saved to or erased
};

typedef char check_MemoryCard[sizeof(MemoryCard) == 0x4F50 ? 1 : -1];

// g_memoryCard.newestSlot by a name of its own (link/aliases.ld).
extern CardSlot* g_memoryCardNewestSlot;

#endif
