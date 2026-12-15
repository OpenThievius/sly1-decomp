// SPDX-License-Identifier: CC0-1.0
// The 0x4F50-byte record at g_memoryCard (memory_card.cpp defines it as zeros): the state of the
// memory-card functions of memory_card.cpp (StartBackgroundJob .. PollMemoryCard), which take it as their
// first parameter, and of UpdatePauseMenu, ActivatePauseMenuSelection and UpdateElementStack, which name it.
// Written for this project from what the game's code does.
//
// The size is the label's (0x4F50 to the next one), which memory_card.cpp's definition spans.
//
// UpdateMemoryCard runs every frame: when its job thread is idle it polls the card
// (PollMemoryCard) at nextPollTime, or moves `state` to `targetState` (SetMemoryCardState).
#ifndef MEMORY_CARD_H
#define MEMORY_CARD_H

#include "common.h"
#include "game_progress.h"

// MemoryCard::state and targetState: what the last poll or job found on the card. A job only
// raises the target past MEMORY_CARD_STATE_FORMATTED (PollMemoryCard, LoadMemoryCardSaveSlots,
// CreateMemoryCardSaveFiles), so a poll of the same card keeps the loaded slots.
enum MemoryCardState {
    MEMORY_CARD_STATE_NONE = -1,        // InitMemoryCard: no state entered yet
    MEMORY_CARD_STATE_CHECKING = 0,     // a poll job is asking the card for its info
    MEMORY_CARD_STATE_NO_CARD = 1,      // no card in the slot
    MEMORY_CARD_STATE_UNFORMATTED = 2,  // a card that is not formatted
    MEMORY_CARD_STATE_FORMATTED = 3,    // a formatted card; entering it loads the save slots, and it
                                        // stays the state when the card has no save directory
    MEMORY_CARD_STATE_FULL = 4,         // no save directory and too little space to make one
    MEMORY_CARD_STATE_SLOTS_LOADED = 5  // the save directory's three slots are read
};

// MemoryCard::displayMode, as the pause menu sets it (SetMemoryCardDisplayMode).
enum MemoryCardDisplayMode {
    MEMORY_CARD_DISPLAY_OFF = 0,
    MEMORY_CARD_DISPLAY_REPORT = 1,     // UpdateMemoryCard opens the card dialog page for the card's state
    MEMORY_CARD_DISPLAY_DISMISSED = 2   // the player closed the dialog; the save slot is forgotten
};

// A card file's directory information as the game keeps it (0x5C bytes), made from the card's
// directory entry by ConvertMemoryCardDirEntry: the name, the size at 0x44, the flags at 0x48 and
// the two times.
struct CardFileInfo {
    u8 name[0x44];          // 0x00: the entry's name (CardDirEntry::name)
    s32 size;               // 0x44: the size
    union {
        s32 flags;          // 0x48: the attributes, rearranged
        struct {
            u8 flagsLow[2]; // 0x48: the bytes of flags the attribute bits are in
            u8 createdMonth; // 0x4A
            u8 createdDay;  // 0x4B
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

// One save slot: the image of its file "saveN" and that file's directory information.
struct CardSlot {
    GameProgress data;      // 0x0000: the slot's saved game; data.totalTime is 0.0 for an empty slot
                            // (SetMemoryCardState, the pause menu's slot pages)
    CardFileInfo info;      // 0x1A00: the file's information; its modification time orders the slots
                            // (CompareMemoryCardEntryTimes)
};

typedef char check_CardSlot[sizeof(CardSlot) == 0x1A5C ? 1 : -1];

struct MemoryCard {
    u8 reserved[4];         // 0x00: no code reads or writes it (InitMemoryCard's clear zeroes it)
    s32 port;               // 0x04: the card's port, the first argument of every card call
    s32 slot;               // 0x08: the card's slot on the port, the second argument
    s32 state;              // 0x0C: MemoryCardState (UpdateMemoryCard, SetMemoryCardState, UpdateElementStack)
    f32 stateTime;          // 0x10: the clock when state was set; UpdateMemoryCard opens a dialog
                            // page 0.3 seconds later
    s32 targetState;        // 0x14: the MemoryCardState the jobs ask for; UpdateMemoryCard enters it
    s32 displayMode;        // 0x18: MemoryCardDisplayMode (UpdateMemoryCard, SetMemoryCardDisplayMode, UpdateElementStack)
    f32 displayModeTime;    // 0x1C: the clock when displayMode was set
    f32 nextPollTime;       // 0x20: the clock at which UpdateMemoryCard polls the card again (PollMemoryCard)
    s32 cardType;           // 0x24: the card's type, GetCardInfo's first output (PAL's PollMemoryCard
                            // tests it against 2)
    s32 freeBlocks;         // 0x28: the card's free 1 KiB blocks (CreateMemoryCardSaveFiles,
                            // GetMemoryCardFreeBytes)
    s32 formatted;          // 0x2C: nonzero when the card is formatted (PollMemoryCard)
    CardSlot slots[3];      // 0x30: the three save files read from the card (LoadMemoryCardSaveSlots)
    CardSlot* saveSlot;     // 0x4F44: the slot the game in play is saved to and loaded from: set by
                            // the pause menu's new, load and save pages and, on the title screen, to
                            // newestSlot (UpdateElementStack); every save (SaveGameToMemoryCardSlot)
                            // and the "Save and Quit" label need it. Dismissing the card dialog
                            // (SetMemoryCardDisplayMode) and a new session (ResetGameSession) clear it
    CardSlot* newestSlot;   // 0x4F48: the slot whose file is newest, picked by SetMemoryCardState in
                            // MEMORY_CARD_STATE_SLOTS_LOADED from slot 0 and the used slots (so slot 0
                            // even when empty) and cleared on leaving that state; the title
                            // screen offers Resume Game for it and Start loads it (UpdateElementStack)
    CardSlot* pickedSlot;   // 0x4F4C: the slot picked on the pause menu's save page (made the save slot
                            // at once when free, once an overwrite is confirmed when used) or marked
                            // with Square for erasing, which the erase job writes
                            // (WriteSelectedMemoryCardSlot)
};

typedef char check_MemoryCard[sizeof(MemoryCard) == 0x4F50 ? 1 : -1];

// The memory card's newest slot (g_memoryCard.newestSlot) read as a variable of its own, a name
// the linker script gives (link/aliases.ld): InitPromptElement reads it so, offering Resume Game
// while that slot's image has time played.
extern CardSlot* g_memoryCardNewestSlot;

#endif
