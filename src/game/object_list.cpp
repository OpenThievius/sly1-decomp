// SPDX-License-Identifier: CC0-1.0
// 0x152438 to 0x152810: the intrusive object lists (ObjectList, base_object.h): items linked
// through a pair of pointers at the list's offset into each, appended, prepended, inserted,
// removed, tested, spliced and counted. It has no .rodata and no .data.
// Choice: cut by role out of pooled_object.cpp on 2026-12-10 (pooled_object.cpp says why no signal
// shows the cuts). Both its ends could be any function start from 0x151D28 to 0x152810
// (assist_controller.cpp says why); they are where the list functions begin and end.
// Its name is ours, after the type.
#include "common.h"
#include "asm_func.h"
#include "base_object.h"
#include "list_iter.h"


// Sets where in an item the list's links sit.
void SetListLinkOffset(ObjectList* self, s32 offset)
{
    self->offset = offset;
}

// Empties the list (head and tail cleared).
void ClearList(ObjectList* self)
{
    self->tail = NULL;
    self->head = NULL;
}

// Clears an item's next and previous links.
void ClearListLinks(ListLink* links)
{
    links->prev = NULL;
    links->next = NULL;
}

// An item's links in the list.
ListLink* GetListLinks(ObjectList* list, void* item)
{
    return (ListLink*)((u8*)item + list->offset);
}

// Puts item at the tail of the list.
void AppendToList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    if (self->tail == NULL) {
        self->head = item;
    } else {
        ListLink* oldTail = GetListLinks(self, self->tail);
        slot->prev = self->tail;
        oldTail->next = item;
    }
    self->tail = item;
}

// Puts item at the head of the list.
void PrependToList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    if (self->head == NULL) {
        self->tail = item;
        self->head = item;
        return;
    }
    ListLink* oldHead = GetListLinks(self, self->head);
    slot->next = self->head;
    oldHead->prev = item;
    self->head = item;
}

// Inserts item into the list just before the item before; a null before appends, the head prepends.
void InsertBeforeInList(ObjectList* self, void* before, void* item)
{
    if (before == NULL) {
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

LINKER_REMNANT(func_001525F8);

// Unlinks item from the intrusive list. Any live list walk (ListFrame) that stands on it is first
// stepped back to the previous item, so the walk can go on safely; the item's links are cleared.
void RemoveFromList(ObjectList* list, void* item)
{
    ListLink* link = GetListLinks(list, item);
    ListFrame* frame = g_activeListFrames;
    while (frame != NULL) {
        if (frame->link != (u8*)link) {
            frame = frame->prev;
            continue;
        }
        if (link->prev != NULL) frame->link = (u8*)GetListLinks(list, link->prev);
        else frame->link = (u8*)list;
        frame = frame->prev;
    }
    if (link->prev != NULL) {
        GetListLinks(list, link->prev)->next = link->next;
    } else {
        list->head = link->next;
    }
    if (link->next != NULL) {
        GetListLinks(list, link->next)->prev = link->prev;
    } else {
        list->tail = link->prev;
    }
    link->next = NULL;
    link->prev = NULL;
}

// True when item is linked in the list: it has a next link or is the tail.
s32 IsInList(ObjectList* self, void* item)
{
    ListLink* links = GetListLinks(self, item);
    return links->next != NULL || self->tail == item;
}

// Whether the list has no items.
s32 IsListEmpty(ObjectList* self)
{
    return self->head == NULL;
}

// Moves every item of src onto the end of dst and empties src.
void SpliceListToEnd(ObjectList* dst, ObjectList* src)
{
    if (src->head != NULL) {
        if (dst->head == NULL) {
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

// Counts the items by walking the list's next links.
s32 CountListItems(ObjectList* list)
{
    s32 count = 0;
    u8* item = (u8*)list->head;
    if (item != NULL) {
        s32 linkOffset = list->offset;
        do {
            item = (u8*)((ListLink*)(item + linkOffset))->next;
            count++;
        } while (item != NULL);
    }
    return count;
}
