// SPDX-License-Identifier: CC0-1.0
// The globals many files read whose type is a class or a type of the existing headers: the
// world, the camera, the player, the constant vectors, the packet streams, the list heads.
// Written for this project from what the game's code does.
//
// One declaration each; a global defined in C stays defined where it is (the file named), and
// takes this type there. The records that have a type of their own are declared with it, in
// its header (game_progress.h, pad_record.h, memory_card.h, screen_fade.h, ...). g_activeListFrames is list_iter.h's and
// the ScreenElement objects (g_gaugeBarElement, g_binocucomScreen, ...) are screen_element.h's.
#ifndef GLOBALS_H
#define GLOBALS_H

#include "base_object.h"
#include "common.h"
#include "font.h"

class GifWriter;
class VifWriter;
struct Player;
struct Vec4;

// A list head (SetListLinkOffset(g_climbables, 0x38) sets it up, climbable.cpp defines it): 0xC
// bytes like every other.
struct ClimbableList {
    ObjectList list;            // 0x00
};

#endif
