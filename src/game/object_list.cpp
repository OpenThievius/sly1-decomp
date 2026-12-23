// SPDX-License-Identifier: CC0-1.0
// The intrusive lists (ObjectList): each item holds its own links, at the list's offset into it.
#include "common.h"
#include "base_object.h"
#include "list_iter.h"

// The innermost of the list walks in progress.
ListFrame* g_activeListFrames;

// Sets where in an item the list's links sit.
void SetListLinkOffset(ObjectList* self, s32 offset)
{
    self->offset = offset;
}

// Empties the list; the items keep their links.
void ClearList(ObjectList* self)
{
    self->tail = NULL;
    self->head = NULL;
}

// Clears an item's links.
void ClearListLinks(ListLink* links)
{
    links->prev = NULL;
    links->next = NULL;
}

// Returns an item's links in the list.
ListLink* GetListLinks(ObjectList* self, void* item)
{
    return (ListLink*)((u8*)item + self->offset);
}

// Puts an item at the end of the list.
void AppendToList(ObjectList* self, void* item)
{
    ListLink* links = GetListLinks(self, item);
    if (!self->tail) {
        self->head = item;
    } else {
        ListLink* oldTail = GetListLinks(self, self->tail);
        links->prev = self->tail;
        oldTail->next = item;
    }
    self->tail = item;
}

// Puts an item at the start of the list.
void PrependToList(ObjectList* self, void* item)
{
    ListLink* links = GetListLinks(self, item);
    if (!self->head) {
        self->tail = item;
        self->head = item;
        return;
    }
    ListLink* oldHead = GetListLinks(self, self->head);
    links->next = self->head;
    oldHead->prev = item;
    self->head = item;
}

// Puts an item into the list in front of another one, or at the end when that is null.
void InsertBeforeInList(ObjectList* self, void* before, void* item)
{
    if (!before) {
        AppendToList(self, item);
        return;
    }
    if (before == self->head) {
        PrependToList(self, item);
        return;
    }
    ListLink* itemLinks = GetListLinks(self, item);
    ListLink* beforeLinks = GetListLinks(self, before);
    void* previous = beforeLinks->prev;
    ListLink* previousLinks = GetListLinks(self, previous);
    itemLinks->next = before;
    itemLinks->prev = previous;
    beforeLinks->prev = item;
    previousLinks->next = item;
}

// Takes an item out of the list. A walk that stands on it steps back to the item before, so it can go on.
void RemoveFromList(ObjectList* self, void* item)
{
    ListLink* links = GetListLinks(self, item);
    ListFrame* frame = g_activeListFrames;
    for (; frame; frame = frame->prev) {
        if (frame->link == (u8*)links) {
            if (links->prev) {
                frame->link = (u8*)GetListLinks(self, links->prev);
            } else {
                frame->link = (u8*)self;
            }
        }
    }
    if (links->prev) {
        GetListLinks(self, links->prev)->next = links->next;
    } else {
        self->head = links->next;
    }
    if (links->next) {
        GetListLinks(self, links->next)->prev = links->prev;
    } else {
        self->tail = links->prev;
    }
    links->next = NULL;
    links->prev = NULL;
}

// Whether an item is in the list: it has one after it, or is the last.
s32 IsInList(ObjectList* self, void* item)
{
    ListLink* links = GetListLinks(self, item);
    return links->next || self->tail == item;
}

// Whether the list has no items.
s32 IsListEmpty(ObjectList* self)
{
    return self->head == NULL;
}

// Moves every item of src to the end of dst.
void SpliceListToEnd(ObjectList* dst, ObjectList* src)
{
    if (src->head) {
        if (!dst->head) {
            *dst = *src;
            ClearList(src);
        } else {
            ListLink* dstTail = GetListLinks(dst, dst->tail);
            ListLink* srcHead = GetListLinks(src, src->head);
            dstTail->next = src->head;
            srcHead->prev = dst->tail;
            dst->tail = src->tail;
            ClearList(src);
        }
    }
}

// Returns how many items the list has.
s32 CountListItems(ObjectList* self)
{
    s32 count = 0;
    u8* item = (u8*)self->head;
    if (item) {
        s32 linkOffset = self->offset;
        do {
            item = (u8*)((ListLink*)(item + linkOffset))->next;
            count++;
        } while (item);
    }
    return count;
}
