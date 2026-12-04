// SPDX-License-Identifier: CC0-1.0
// The 0x4F50-byte record at D_00264A40 (memory_card.cpp defines it as zeros): the state of the
// memory-card functions of memory_card.cpp (func_0018B670 .. func_0018D0A0), which take it as their
// first parameter, and of func_001943E8, func_00195958 and func_001E9108, which name it.
// Written for this project from what retail's code does (build/swarm/st3/groups.tsv, g2213).
//
// The size is the label's (0x4F50 to the next one), which memory_card.cpp's definition spans.
//
// func_0018BDC8 runs every frame: when its job thread is idle it polls the card
// (func_0018D0A0) at nextPollTime, or moves `state` to `targetState` (func_0018C028).
#ifndef MEMORY_CARD_H
#define MEMORY_CARD_H

#include "common.h"
#include "game_progress.h"

// One save file as the card keeps it: the image and its file information (0x5C bytes).
struct CardSlot {
    union {
        GameProgress data;  // 0x0000
        struct {
            u8 pad0[0xC];
            f32 totalTime;  // 0x000C: data.totalTime, read here: 0.0 for an empty slot (func_0018C028, the
                            // pause menu's slot pages)
        };
    };
    u8 info[0x5C];          // 0x1A00
};

typedef char check_CardSlot[sizeof(CardSlot) == 0x1A5C ? 1 : -1];

struct MemoryCard {
    s32 f00;                // 0x00: func_0018D0A0
    s32 port;               // 0x04: func_0018C250, func_0018D0A0 (first argument of the card query)
    s32 slot;               // 0x08: func_0018C250, func_0018D0A0 (second argument of the card query)
    s32 state;              // 0x0C: func_0018BDC8, func_0018C028, func_001E9108
    f32 stateTime;          // 0x10: func_0018BDC8, func_0018C028 (the clock when state was set)
    s32 targetState;        // 0x14: func_0018BDC8, func_0018C1A8, func_0018C250, func_0018D0A0
    s32 displayMode;        // 0x18: func_0018BDC8, func_0018C178, func_001E9108
    f32 displayModeTime;    // 0x1C: func_0018BDC8, func_0018C178
    f32 nextPollTime;       // 0x20: func_0018BDC8, func_0018D0A0
    s32 f24;                // 0x24: func_0018D0A0
    s32 freeBlocks;         // 0x28: func_0018C250 (compared with the blocks a save needs), func_0018D0A0
    s32 formatted;          // 0x2C: func_0018D0A0
    CardSlot slots[3];      // 0x30: the three save files read from the card (func_0018C420)
    union {
        GameProgress* image; // 0x4F44: the save slot's image, which ApplyMemoryCardImage loads
        u8* saveSlotBytes;  // 0x4F44: the save slot, which SaveGameToMemoryCardSlot fills from the save
                            // data and writes (its number from its place in slots)
        void* saveSlot;     // 0x4F44: the slot the game in play is saved to: set by the pause menu
                            // when a slot is loaded or a new game started in it (func_001943E8,
                            // func_00195958); a save happens only while it is set
        s32 i4F44;          // 0x4F44: func_0018BDC8, func_0018C178, func_0018C7F8, func_001E9108
    };
    union {
        void* newestSlot;   // 0x4F48: the used slot with the latest time, picked by SetMemoryCardState
                            // in state 5 and cleared on leaving it; func_001E9108 loads it as the
                            // save slot
        s32 i4F48;          // 0x4F48: func_001E9108
    };
    union {
        void* pickedSlot;   // 0x4F4C: the slot picked on the pause menu's save page (func_00195958),
                            // made the save slot once an overwrite is confirmed; the erase job
                            // writes it (WriteSelectedMemoryCardSlot)
        s32 i4F4C;          // 0x4F4C: func_0018C770
    };
};

typedef char check_MemoryCard[sizeof(MemoryCard) == 0x4F50 ? 1 : -1];

extern MemoryCard g_memoryCard;      // memory_card.cpp

#endif
