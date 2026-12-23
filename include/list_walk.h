// SPDX-License-Identifier: CC0-1.0
// Walks along an ObjectList that stay valid when an item is removed on the way: RemoveFromList moves every
// walk that stands on the item (g_activeListFrames) back to the one before it.
#ifndef LIST_WALK_H
#define LIST_WALK_H

#include "common.h"
#include "base_object.h"
#include "list_iter.h"
#include "functions/object_list.h"

inline void BeginListWalk(ListFrame* it, ObjectList* list)
{
    it->list = list;
    it->link = (u8*)list;
    it->offset = list->offset;
    it->prev = g_activeListFrames;
    g_activeListFrames = it;
}

// Returns the next item, null at the end.
template <class T> inline T* NextInList(ListFrame* it)
{
    T* item = *(T**)it->link;
    it->link = (u8*)item + it->offset;
    return item;
}

inline void EndListWalk(ListFrame* it)
{
    g_activeListFrames = it->prev;
}

// A walk that lasts as long as its scope.
struct ListWalk : ListFrame {
    ListWalk(ObjectList* l)
    {
        list = l;
        link = (u8*)l;
        offset = l->offset;
        prev = g_activeListFrames;
        g_activeListFrames = this;
    }
    ~ListWalk() { g_activeListFrames = prev; }
    void* First()
    {
        void* item = *(void**)list;
        link = (u8*)item + offset;
        return item;
    }
    void* Next()
    {
        void* item = *(void**)link;
        link = (u8*)item + offset;
        return item;
    }
};

#endif
