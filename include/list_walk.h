// SPDX-License-Identifier: CC0-1.0
// The helpers that begin, step and end a list walk (list_iter.h's frame), and the walk as an object
// whose constructor pushes the frame and whose destructor pops it.
#ifndef LIST_WALK_H
#define LIST_WALK_H

#include "common.h"
#include "base_object.h"
#include "list_iter.h"
#include "functions/object_list.h"

// Begins a walk of the list: pushes its frame on g_activeListFrames, at the list's head.
inline void BeginListWalk(ListFrame* it, ObjectList* list)
{
    it->list = list;
    it->link = (u8*)list;
    it->offset = list->offset;
    it->prev = g_activeListFrames;
    g_activeListFrames = it;
}

// The walk's next element as a T, which RemoveFromList keeps valid while the frame is on
// g_activeListFrames; null at the end.
template <class T> inline T* NextInList(ListFrame* it)
{
    T* obj = *(T**)it->link;
    it->link = (u8*)obj + it->offset;
    return obj;
}

// Ends the walk: pops its frame.
inline void EndListWalk(ListFrame* it) { g_activeListFrames = it->prev; }

// A walk as an object: the frame, pushed by the constructor and popped by the destructor.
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
    // The list's first element, from the list's head.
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
