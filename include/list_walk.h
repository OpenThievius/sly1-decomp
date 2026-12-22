// SPDX-License-Identifier: CC0-1.0
// Walks along an ObjectList that stay valid when an element is removed on the way: RemoveFromList moves
// every walk begun and not ended (g_activeListFrames) past the element.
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

// The next element, NULL at the end.
template <class T> inline T* NextInList(ListFrame* it)
{
    T* obj = *(T**)it->link;
    it->link = (u8*)obj + it->offset;
    return obj;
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
        void* n = *(void**)list;
        link = (u8*)n + offset;
        return n;
    }
    void* Next()
    {
        void* n = *(void**)link;
        link = (u8*)n + offset;
        return n;
    }
};

#endif
