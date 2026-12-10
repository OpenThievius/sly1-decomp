// SPDX-License-Identifier: CC0-1.0
// The button codes (kind t262a of matching/config/us/tables.tsv): the nine static records in .data
// (g_reloadButtonCode .. g_passwordMessageButtonCode). Written for this project from what retail's code does
// (matching/config/us/tables.tsv, src/game/pad_input.cpp); the names are ours (docs/NAMING.md).
//
// Each record holds a sequence of pad button masks (its data block precedes it in .data), the
// callback to run when the player has pressed them in order, and the record's place in the list
// g_buttonCodes. RegisterButtonCodes registers all nine through AddButtonCode, AdvanceButtonCodes advances
// every record's position on a button change (a match moves it on, a miss back to 0), and
// RunCompletedButtonCode runs the callback of the completed record with the longest sequence.
//
// The records are 0x1C bytes; in .data they are 4 bytes apart from their neighbors (the next
// data block starts 8-aligned), which ButtonCodeSlot adds for the eight that are followed by one.
#ifndef BUTTON_CODE_H
#define BUTTON_CODE_H

#include "common.h"

// The bits of g_buttonCodeFlags (pad_input.cpp). The codes share a ten-button prefix (Down, L2,
// R2, Cross, Down, L2, R2, Cross, Left, Circle); the button each ends with is from its sequence.
// What players call each code is from public guides to the game.
enum ButtonCodeFlag {
    BUTTON_CODE_FLAG_BLOCK_REQUESTS = 0x1,      // the request-blocked tests refuse every request; no code in retail sets it
    BUTTON_CODE_FLAG_INFINITE_CHARMS = 0x2,     // ends in Circle, "Infinite Lucky Charms": hits never cost a life
    BUTTON_CODE_FLAG_LOW_GRAVITY = 0x4,         // ends in Left: world gravity -900 instead of -1500 (InitWorldPools), which InitCollider gives each collider; InitPlayer replaces Sly's and class 0x3D zeroes its own, and the level's gravity property can override any; players call it slippery movement [inference: friction is bounded by the normal force, so lighter bodies slide more]
    BUTTON_CODE_FLAG_SLIPPERY_OBJECTS = 0x8,    // ends in Right, "Slippery Objects": surface friction a fifth
    BUTTON_CODE_FLAG_RELOAD = 0x4000,           // not kept: SetButtonCodeFlags reloads the level instead
};

extern s32 g_buttonCodeFlags;      // the ButtonCodeFlag bits on (pad_input.cpp)

typedef void (*ButtonCodeFn)(s32 arg);

struct ButtonCode {
    const u16* buttons;     // 0x00: the sequence
    s32 length;             // 0x04: how many masks (11 or 13)
    ButtonCodeFn fn;        // 0x08: run when the whole sequence has been pressed
    s32 arg;                // 0x0C: its argument
    s32 pos;                // 0x10: how many masks of the sequence matched so far
    s32 drop;               // 0x14: set to have RunCompletedButtonCode unlink the record
    ButtonCode* next;       // 0x18: the next record in g_buttonCodes
};

// A record followed by the 4 bytes that keep the next data block 8-aligned.
struct ButtonCodeSlot {
    ButtonCode rec;         // 0x00
    u8 pad1C[4];            // 0x1C
};

typedef char check_ButtonCode[sizeof(ButtonCode) == 0x1C ? 1 : -1];
typedef char check_ButtonCodeSlot[sizeof(ButtonCodeSlot) == 0x20 ? 1 : -1];

#endif
