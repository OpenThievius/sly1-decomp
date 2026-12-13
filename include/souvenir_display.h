// SPDX-License-Identifier: CC0-1.0
// Class 0x6A (descriptor g_souvenirDisplayClass, 0x300 bytes), a placed object (class 0x02)
// with nine objects of its own, found through the table g_souvenirDisplayLinks after loading:
// an episode's souvenirs in the hideout, the objects that appear in front of its map, one for
// each of its levels done and one for its boss beaten [inference: from that progress test and
// the hideout's look; retail names none]. Written for this project from what retail's code
// does (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x2D0 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef SOUVENIR_DISPLAY_H
#define SOUVENIR_DISPLAY_H

#include "placed_object.h"

typedef void (*SouvenirFn)(void* self);

// One of its souvenirs, seen as its class descriptor read as words; StartSouvenirDisplay calls only
// word 6 (+0x18), the descriptor's addToParent (BaseObjectDescriptor).
struct Souvenir { SouvenirFn* descriptor; };

// 0x6A: in its start method (after loading, StartSouvenirDisplay), the displays 0x515..0x519
// (episodes 1 to 5) add to the world each of their souvenirs whose progress is done: souvenir i for
// level i of the episode (its key found, or for a level without a key, visited), the ninth
// for the boss.
struct SouvenirDisplay : PlacedObject {
    Souvenir* souvenirs[9];  // 0x2D0: objects 0x51A to 0x522
    u8 pad2F4[0x300 - 0x2F4];
};

typedef char check_SouvenirDisplay[sizeof(SouvenirDisplay) == 0x300 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void StartSouvenirDisplay(SouvenirDisplay* self);                       // 0x6A's start

#endif
