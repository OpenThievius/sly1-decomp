// SPDX-License-Identifier: CC0-1.0
// The game's list walk, as every file that walks a list shares it. Written for this project.
// A walk keeps a frame on the stack: the list, the slot holding the next element, the offset of
// the link inside an element, and the frame of the walk it interrupts. g_activeListFrames points to the
// innermost frame; a walk pushes its frame there and pops it when done.
#ifndef LIST_ITER_H
#define LIST_ITER_H

#include "common.h"

struct ObjectList;      // base_object.h

struct ListFrame {
    ObjectList* list;
    u8* link;
    s32 offset;
    ListFrame* prev;
};

extern ListFrame* g_activeListFrames;

// The same frame as some walks keep it: four words, each pointer handled as an int.
struct WordListFrame {
    sptr list;              // set by the walks; never read (RemoveFromList reads only link and prev)
    sptr link;
    s32 offset;
    sptr prev;
};

#endif
