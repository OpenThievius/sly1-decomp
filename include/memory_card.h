// SPDX-License-Identifier: CC0-1.0
// The 0x4F50-byte record at g_memoryCard (memory_card.cpp defines it as zeros): the state of the
// memory-card functions of memory_card.cpp (StartBackgroundJob .. PollMemoryCard), which take it as their
// first parameter, and of UpdatePauseMenu, ActivatePauseMenuSelection and UpdateElementStack, which name it.
// Written for this project from what retail's code does (matching/build/swarm/st3/groups.tsv, g2213).
//
// The size is the label's (0x4F50 to the next one), which memory_card.cpp's definition spans.
//
// UpdateMemoryCard runs every frame: when its job thread is idle it polls the card
// (PollMemoryCard) at nextPollTime, or moves `state` to `targetState` (SetMemoryCardState).
#ifndef MEMORY_CARD_H
#define MEMORY_CARD_H

#include "common.h"
#include "game_progress.h"

// MemoryCard::state and targetState: what the last poll or job found on the card.
enum MemoryCardState {
    MEMORY_CARD_STATE_NONE = -1,        // InitMemoryCard: no state entered yet
    MEMORY_CARD_STATE_CHECKING = 0,     // a poll job is asking the card for its info
    MEMORY_CARD_STATE_NO_CARD = 1,      // no card in the slot
    MEMORY_CARD_STATE_UNFORMATTED = 2,  // a card that is not formatted
    MEMORY_CARD_STATE_FORMATTED = 3,    // a formatted card; entering it loads the save slots
    MEMORY_CARD_STATE_FULL = 4,         // no save directory and too little space to make one
    MEMORY_CARD_STATE_SLOTS_LOADED = 5  // the save directory's three slots are read
};

// MemoryCard::displayMode, as the pause menu sets it (SetMemoryCardDisplayMode).
enum MemoryCardDisplayMode {
    MEMORY_CARD_DISPLAY_OFF = 0,
    MEMORY_CARD_DISPLAY_REPORT = 1,     // UpdateMemoryCard opens the card dialog page for the card's state
    MEMORY_CARD_DISPLAY_DISMISSED = 2   // the player closed the dialog; the slot wanting a save is forgotten
};

// One save file as the card keeps it: the image and its file information (0x5C bytes).
struct CardSlot {
    union {
        GameProgress data;  // 0x0000
        struct {
            u8 pad0[0xC];
            f32 totalTime;  // 0x000C: data.totalTime, read here: 0.0 for an empty slot (SetMemoryCardState, the
                            // pause menu's slot pages)
        };
    };
    u8 info[0x5C];          // 0x1A00
};

typedef char check_CardSlot[sizeof(CardSlot) == 0x1A5C ? 1 : -1];

struct MemoryCard {
    s32 f00;                // 0x00: PollMemoryCard
    s32 port;               // 0x04: CreateMemoryCardSaveFiles, PollMemoryCard (first argument of the card query)
    s32 slot;               // 0x08: CreateMemoryCardSaveFiles, PollMemoryCard (second argument of the card query)
    s32 state;              // 0x0C: UpdateMemoryCard, SetMemoryCardState, UpdateElementStack
    f32 stateTime;          // 0x10: UpdateMemoryCard, SetMemoryCardState (the clock when state was set)
    s32 targetState;        // 0x14: UpdateMemoryCard, RunMemoryCardFormatJob, CreateMemoryCardSaveFiles, PollMemoryCard
    s32 displayMode;        // 0x18: UpdateMemoryCard, SetMemoryCardDisplayMode, UpdateElementStack
    f32 displayModeTime;    // 0x1C: UpdateMemoryCard, SetMemoryCardDisplayMode
    f32 nextPollTime;       // 0x20: UpdateMemoryCard, PollMemoryCard
    s32 cardType;           // 0x24: the card's type, GetCardInfo's first output (PollMemoryCard; PAL's tests it against 2)
    s32 freeBlocks;         // 0x28: CreateMemoryCardSaveFiles (compared with the blocks a save needs), PollMemoryCard
    s32 formatted;          // 0x2C: PollMemoryCard
    CardSlot slots[3];      // 0x30: the three save files read from the card (LoadMemoryCardSaveSlots)
    union {
        GameProgress* image; // 0x4F44: the save slot's image, which ApplyMemoryCardImage loads
        u8* saveSlotBytes;  // 0x4F44: the save slot, which SaveGameToMemoryCardSlot fills from the save
                            // data and writes (its number from its place in slots)
        CardSlot* saveSlot; // 0x4F44: the slot the game in play is saved to: set by the pause menu
                            // when a slot is loaded or a new game started in it (UpdatePauseMenu,
                            // ActivatePauseMenuSelection); a save happens only while it is set
        s32 saveSlotBits;   // 0x4F44: UpdateMemoryCard, SetMemoryCardDisplayMode, StartMemoryCardSave, UpdateElementStack
    };
    union {
        CardSlot* newestSlot; // 0x4F48: the used slot with the latest time, picked by SetMemoryCardState
                            // in state 5 and cleared on leaving it; UpdateElementStack loads it as the
                            // save slot
        s32 newestSlotBits; // 0x4F48: UpdateElementStack
    };
    union {
        CardSlot* pickedSlot; // 0x4F4C: the slot picked on the pause menu's save page (ActivatePauseMenuSelection),
                            // made the save slot once an overwrite is confirmed; the erase job
                            // writes it (WriteSelectedMemoryCardSlot)
        s32 pickedSlotBits; // 0x4F4C: WriteSelectedMemoryCardSlot
    };
};

typedef char check_MemoryCard[sizeof(MemoryCard) == 0x4F50 ? 1 : -1];

extern MemoryCard g_memoryCard;      // memory_card.cpp

#endif
