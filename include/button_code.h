// SPDX-License-Identifier: CC0-1.0
// The button codes: the debug codes a player enters on the pad during play (pad_input.cpp).
#ifndef BUTTON_CODE_H
#define BUTTON_CODE_H

#include "common.h"

// The effects the codes turn on (g_buttonCodeFlags). The codes share a ten-button prefix (Down, L2,
// R2, Cross, Down, L2, R2, Cross, Left, Circle) and end with the button given here.
enum ButtonCodeFlag {
    BUTTON_CODE_FLAG_INVINCIBLE = 0x1,          // whoever the player controls takes no hits; no code sets it
    BUTTON_CODE_FLAG_INFINITE_CHARMS = 0x2,     // ends in Circle, "Infinite Lucky Charms": hits never cost a life
    BUTTON_CODE_FLAG_LOW_GRAVITY = 0x4,         // ends in Left: world gravity -900 instead of -1500 (InitWorldPools), though
                                                // not for Sly himself; lighter bodies also grip less
    BUTTON_CODE_FLAG_SLIPPERY_OBJECTS = 0x8,    // ends in Right, "Slippery Objects": surface friction a fifth
    BUTTON_CODE_FLAG_RELOAD = 0x4000,           // not kept: SetButtonCodeFlags reloads the level instead
};

typedef void (*ButtonCodeFn)(s32 arg);

// One code: the buttons to press in order, and what to do when they have been.
struct ButtonCode {
    const u16* buttons;     // the sequence, as masks of PadButton
    s32 length;             // how many buttons
    ButtonCodeFn fn;        // run when the whole sequence has been pressed
    s32 arg;                // its argument
    s32 pos;                // how many buttons of the sequence matched so far
    s32 drop;               // set to have RunCompletedButtonCode unlink the record
    ButtonCode* next;       // the next record in g_buttonCodes
};

typedef char check_ButtonCode[sizeof(ButtonCode) == 0x1C ? 1 : -1];

#endif
