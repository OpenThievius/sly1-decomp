// SPDX-License-Identifier: CC0-1.0
// The element stack, one object at g_elementStack (0x34 bytes, to 0x275BF4): the menus push and pop
// screen elements on it, and the world load reads its resume state. Split out of screen_element.h so
// that the files that only set or test its state need not take the whole element header.
#ifndef ELEMENT_STACK_H
#define ELEMENT_STACK_H

#include "common.h"

struct ScreenElement;

// ElementStack::state, set by SetElementStackState (element_stack.cpp).
enum ElementStackState {
    ELEMENT_STACK_NO_RESUME = -1,       // resumeState: state 3 stands for itself
    ELEMENT_STACK_MEMORY_CARD = 0,      // the boot memory card check: the front end's level enters it at boot (ANIM_EVENT_ENTER_MEMORY_CARD_CHECK)
    ELEMENT_STACK_TITLE = 1,            // the title screen
    ELEMENT_STACK_HIDEOUT = 2,          // the hideout's episode choice is current (StartHideout); warps count from the hideout
    ELEMENT_STACK_PLAY = 3,             // play, or the resume state when one is set
    ELEMENT_STACK_PAUSING = 4,          // the game slows to a stop
    ELEMENT_STACK_PAUSED = 5,
    ELEMENT_STACK_UNPAUSING = 6,        // the game speeds back up after the pause menu
    ELEMENT_STACK_WARP_MENU = 7,        // the warp menu is open (SetWarpMenuOpen); the game stands still
    ELEMENT_STACK_SCREEN_FADE = 8,      // a level fade (SetScreenFadeMode); the counter captions hide
};

// The stack of screen elements the menus push and pop (g_elementStack): its state
// (SetElementStackState), and the elements, whose top gets the pad each frame
// (UpdateElementStack, element_stack.cpp).
struct ElementStack {
    u8 pad00[4];
    s32 state;              // 0x04: 0 .. 8 (SetElementStackState)
    f32 stateTime;          // 0x08: the clock when the state was set
    ScreenElement* items[8]; // 0x0C: items[count - 1] is the top
    s32 count;              // 0x2C: 1 for the base element alone
    s32 resumeState;        // 0x30: the state that state 3 stands for, -1 for 3 itself
};

// The one stack, g_elementStack (0x34 bytes, to 0x275BF4), defined whole in element_stack.cpp.
extern ElementStack g_elementStack;

#endif
