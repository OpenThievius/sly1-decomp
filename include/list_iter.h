// SPDX-License-Identifier: CC0-1.0
// The frame of a list walk (list_walk.h), kept on the stack of the function that walks.
// g_activeListFrames points to the innermost one, so that RemoveFromList can move every walk that
// stands on the element it removes.
#ifndef LIST_ITER_H
#define LIST_ITER_H

#include "common.h"

struct ObjectList;      // base_object.h

struct ListFrame {
    ObjectList* list;
    u8* link;               // the link holding the next element; at the start, the list's head
    s32 offset;             // ObjectList::offset
    ListFrame* prev;        // the walk this one interrupts
};

#endif
