// SPDX-License-Identifier: CC0-1.0
// The element stack (g_elementStack): what the game is doing (showing the title screen, playing, paused),
// and the menus open one over the other, of which the top one gets the pad.
#ifndef ELEMENT_STACK_H
#define ELEMENT_STACK_H

#include "common.h"

struct ElementStack;
struct ScreenElement;

// The one element stack (element_stack.cpp).
extern ElementStack g_elementStack;

// What the game is doing (SetElementStackState).
enum ElementStackState {
    ELEMENT_STACK_NONE = -1,        // no stand-in for play (resumeState), or no state entered yet (state)
    ELEMENT_STACK_MEMORY_CARD = 0,  // the memory card check at boot
    ELEMENT_STACK_TITLE = 1,
    ELEMENT_STACK_HIDEOUT = 2,      // choosing an episode in the hideout
    ELEMENT_STACK_PLAY = 3,
    ELEMENT_STACK_PAUSING = 4,      // time slows to a stop
    ELEMENT_STACK_PAUSED = 5,
    ELEMENT_STACK_UNPAUSING = 6,    // time picks up again
    ELEMENT_STACK_WARP_MENU = 7,    // the map is open; time stands still
    ELEMENT_STACK_SCREEN_FADE = 8   // fading from one level to the next; the counters hide
};

// The most elements the stack holds.
#define ELEMENT_STACK_CAPACITY 8

struct ElementStack {
    u8 reserved[4];
    s32 state;              // an ElementStackState
    f32 stateTime;          // the elapsed time when the state was set
    ScreenElement* items[ELEMENT_STACK_CAPACITY];   // the first is always null, for the game itself
    s32 count;
    s32 resumeState;        // the state entered in place of play (such as the title's), or ELEMENT_STACK_NONE
};

#endif
