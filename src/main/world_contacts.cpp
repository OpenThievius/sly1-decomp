// SPDX-License-Identifier: CC0-1.0
// The world's contact pairs, 0x1385A0 to 0x138FF0 (no .rodata, .data or .bss of its own):
// SetContactPairFlags and the contact rows, the three sweep axes (add, remove, sort) and
// UpdateWorldContacts. The edges are not proved by retail, only by the change of role: the
// buffered stream reader ends before it (buffered_stream.cpp) and the blend animations begin
// after it (blend_animation.cpp), and none of the three reads .rodata or .data of its own, so
// a cut anywhere between their functions links to the same bytes. The cut before could lie
// from 0x138550 to 0x1385A0, the one after from 0x138F28 to 0x139038 (LoopOverMinCountNoOp,
// which BuildCombinedBlendAnimation calls, goes with the blend animations). The name is ours,
// after its role.
#include "common.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "list_iter.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "world_listed_object.h"
#include "effect_spawner.h"
#include "world.h"
#include "child_group_object.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "owned_record.h"
#include "object_message.h"
#include "globals.h"
#include "anim_curve.h"
#include "attachment.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "vu0.h"
#include "placed_object.h"
#include "collider.h"
#include "common.h"
#include "list_iter.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "common.h"
#include "list_iter.h"
#include "world_listed_object.h"
#include "effect_spawner.h"
#include "world.h"
#include "child_group_object.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "owned_record.h"
#include "object_message.h"
#include "globals.h"
#include "list_iter.h"
#include "functions/collider_contact.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/world_contacts.h"

struct ContactPairLink { BodyContact* f0; s32 f4; ContactPairLink* f8; Collider* fC; };

struct ContactRowNode;
struct ContactRowList;
struct ContactRowSource;

// Sets and clears flag bits (set, clr) of a pair of objects in the world's pair table (kept
// symmetric for both orders). When the pair becomes active (all four low bits set, or bit 0x40) it
// is linked in both objects' contact rows; when it stops being active the rows are unlinked, the
// pair's contacts freed, the objects' root tries cleared and the row slots returned.
void SetContactPairFlags(World* w, BodyContactTable* a, BodyContactTable* b, u8 set, u8 clr)
{
    ContactPairLink* n1;
    ContactPairLink* n2;
    s32 ia = a - w->tables;
    s32 ib = b - w->tables;
    u8* p = (u8*)w->tablePairFlags + (ia << 8) + ib;
    u8* q = (u8*)w->tablePairFlags + (ib << 8) + ia;
    u8 v = (set | *p) & ~clr;
    *q = v;
    *p = v;
    if ((v & 0xF) == 0xF || (v & 0x40)) {
        if (v & 0x80) return;
        u8 flags = v | 0x80;
        *p = flags;
        *q = flags;
        n1 = (ContactPairLink*)PushContactRow(w, (ContactRowList*)a, (ContactRowSource*)b);
        n2 = (ContactPairLink*)PushContactRow(w, (ContactRowList*)b, (ContactRowSource*)a);
        n1->f8 = n2;
        n2->f8 = n1;
    } else if (v & 0x80) {
        u8 flags = v & 0x7F;
        *p = flags;
        *q = flags;
        n1 = (ContactPairLink*)UnlinkContactRow(w, &a->head, b);
        n2 = (ContactPairLink*)UnlinkContactRow(w, &b->head, a);
        if (n1->f0) {
            u64 m = (u64)0x8000 << 40;
            FreePooledContactChain(w, n1->f0);
            if (!(n1->fC->colliderFlags & m)) ClearRootTries(n1->fC);
            if (!(n2->fC->colliderFlags & m)) ClearRootTries(n2->fC);
        }
        PushFreeSlot(&w->contactRowPool, n1);
        PushFreeSlot(&w->contactRowPool, n2);
    }
}

struct ContactRowNode { s32 a0; ContactRowNode* next; void* a8; s32 value; };
struct ContactRowList { ContactRowNode* head; };
struct ContactRowSource { u8 pad0[4]; s32 value4; };

// Takes a row from the world's pool, fills it from the source's value and pushes it on the
// front of the list.
ContactRowNode* PushContactRow(World* self, ContactRowList* list, ContactRowSource* src)
{
    ContactRowNode* n = (ContactRowNode*)TakePoolSlot(&self->contactRowPool);
    n->a0 = 0;
    n->value = src->value4;
    n->next = list->head;
    list->head = n;
    return n;
}

// Removes from the singly linked list the row whose other collider is the table's owner and
// gives it back, or 0 when there is none.
ContactRow03* UnlinkContactRow(void* context, ContactRow03** head, BodyContactTable* key)
{
    ContactRow03* node = *head;
    Collider* wanted = key->owner;
    while (node) {
        if (node->other == wanted) {
            *head = node->next;
            break;
        }
        head = &node->next;
        node = node->next;
    }
    return node;
}

// The contact row of this collider's root that is about the other collider's root, or 0.
void* FindContactRow(Collider* self, Collider* other)
{
    ContactRow03* cur = self->root03()->contacts->head;
    PlacedObject* key = other->root;
    if (cur != 0) {
        do {
            if (cur->other != key) {
                cur = cur->next;
            } else {
                return cur;
            }
        } while (cur != 0);
    }
    return 0;
}

// The first word of the contact row between the two colliders, or 0 when there is none.
s32 GetContactRowHead(Collider* self, Collider* other)
{
    s32* p = (s32*)FindContactRow(self, other);
    s32 r = 0;
    if (p != 0) {
        r = *p;
    }
    return r;
}

struct SweepAxisSlot {
    s32 flag;
    void* owner;
    void* link;
};

// Adds two entries (the collider's start and end links) to each of the three sweep axes' tables
// and marks the axes unsorted.
void AddColliderToSweepAxes(World* self, void* collider)
{
    World* t = self;
    s32 stride = 24;
    s32 one = 1;
    u8* maxLink = (u8*)&((Collider*)collider)->boundsMax;
    u8* minLink = (u8*)&((Collider*)collider)->boundsMin;
    s32 off = 0;
    s32 n = 2;
    do {
        n--;
        SweepAxisSlot* e = (SweepAxisSlot*)((u8*)t->sweepAxes + off + t->bodyCount * stride);
        off += 0x1800;
        e->link = minLink;
        e->flag = 0;
        e->owner = collider;
        minLink += 4;
        e++;
        e->link = maxLink;
        e->owner = collider;
        e->flag = one;
        maxLink += 4;
    } while (n >= 0);
    MarkSweepAxesUnsorted(self);
}

// Takes the collider's two entries out of each of the three axes: the scan passes the other
// colliders' entries, remembers the collider's start entry (flag 0) and stops at its end entry,
// and MoveMemory closes the two gaps. The pass over another collider's entry is its own
// `continue`: g++ rolls the loop's tests to its end with that label among them, so jump.c does
// not copy them in front of the loop, the owner is compared once at this loop's depth, and its
// few references put it after self in global-alloc's order (docs/TOOLCHAIN.md, "Loops").
void RemoveColliderFromSweepAxes(World* self, void* owner)
{
    s32 i;
    SweepAxisSlot* base;
    SweepAxisSlot* cur;
    SweepAxisSlot* start;

    for (i = 0; i < 3; i++) {
        base = (SweepAxisSlot*)((u8*)self->sweepAxes + i * 0x1800);
        cur = base;
        for (;;) {
            if (cur->owner != owner) {
                cur++;
                continue;
            }
            if (cur->flag == 0) {
                start = cur;
            } else {
                break;
            }
            cur++;
        }
        s32 n = cur - start;
        MoveMemory(start, start + 1, n * 12 - 12);
        MoveMemory(cur - 1, cur + 1, (self->bodyCount * 2 - (cur - base)) * 12 - 12);
    }
}

#include "common.h"
#include "list_iter.h"
#include "world_listed_object.h"
#include "effect_spawner.h"
#include "world.h"
#include "child_group_object.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "owned_record.h"
#include "object_message.h"
#include "globals.h"

// Marks the world's sweep axes as needing a new sort.
void MarkSweepAxesUnsorted(World* self)
{
    self->sweepSorted = 0;
}

// An entry of one of the three sweep axes (0x200 of them each in sweepAxes): a body's start (0)
// or end (1) on the axis and the bound it reads.
struct SweepEntry {
    s32 end;                // 0x00
    Collider* body;         // 0x04
    f32* bound;             // 0x08
};

// The axes' size (0x1800 bytes) is a named local, as AddColliderToSweepAxes names its stride:
// a pseudo live over the loop that gets no saved register, so reload rematerialises it before
// the multiply and the product takes its own register (docs/TOOLCHAIN.md, "Loops").
void SortSweepAxes(World* self)
{
    if (self->bodyCount == 0 || self->sweepSorted != 0) {
        return;
    }
    s32 axisSize = 0x1800; // one axis: 0x200 entries
    s32 axis = 0;
    u8 bit = 1;
    for (; axis < 3; axis++) {
        SweepEntry* list = (SweepEntry*)((u8*)self->sweepAxes + axis * axisSize);
        SweepEntry* p = list;
        f32 top = *p->bound;
        p++;
        for (s32 k = self->bodyCount * 2; --k > 0; p++) {
            f32 v = *p->bound;
            if (top <= v) {
                top = v;
            } else {
                SweepEntry* q = p - 1;
                while (q >= list) {
                    if (*q->bound <= v) {
                        break;
                    }
                    if (p->end != q->end) {
                        if (p->end == 0) {
                            SetContactPairFlags(self, p->body->contacts, q->body->contacts, bit, 0);
                        } else {
                            SetContactPairFlags(self, p->body->contacts, q->body->contacts, 0, bit);
                        }
                    }
                    q--;
                }
                q++;
                SweepEntry held = *p;
                MoveMemory(q + 1, q, (p - q) * sizeof(SweepEntry));
                *q = held;
            }
        }
        bit <<= 1;
    }
    self->sweepSorted = 1;
}

// Clears the given state bits (f4B8) of the owner's root collider.
void ClearRootObjectStateBits(void* world, Collider* owner, u32 mask)
{
    Collider* n = owner->root03();
    if (n) {
        n->stateBits &= ~mask;
    }
}

#include "contact_parts.h"

struct ContactCursor
{
    BodyContact* prev;
    BodyContact* it;
};

struct ColliderPair;

// The world's contact pass for a frame: sorts the objects (sweep axes) and, for each linked pair
// not yet visited, frees the old contacts and builds new ones (BuildObjectPairContacts), clearing
// the objects' root tries when a pair gains or loses them; other pairs only get their contacts'
// ends notified. Then the touched objects' per-part methods 0x110 and 0x10C run.
void UpdateWorldContacts(World* w, s32 pass)
{
    ContactBody* pair[2];
    ContactBody* o;
    ContactPart* ch;
    SortSweepAxes(w);
    for (o = (ContactBody*)w->updatedObjects.head; o; o = o->next)
    {
        pair[0] = o;
        if (o->kind == 7)
        {
            continue;
        }
        if (o->colliderFlags & (0x8000ull << 27))
        {
            continue;
        }
        o->colliderFlags |= 0x8000ull << 46;
        ContactNode* node = pair[0]->list->head;
        for (; node; node = node->nextNode)
        {
            s32 dead = 7;
            u64 linked = 0x8000ull << 22;
            u64 visited = 0x8000ull << 27;
            u64 marked = 0x8000ull << 46;
            pair[1] = node->body;
            if (pair[1] < pair[0] && pair[1]->kind != dead && (pair[1]->bits2C8 & linked))
            {
                continue;
            }
            if (pair[1]->colliderFlags & visited)
            {
                continue;
            }
            pair[1]->colliderFlags |= marked;
            if (((pair[0]->kind ^ 1) & 1) || ((pair[1]->kind ^ 1) & 1))
            {
                BodyContact* old = node->contacts;
                if (old)
                {
                    FreePooledContactChain(w, old);
                }
                BodyContact* nw = (BodyContact*)BuildObjectPairContacts(w, (ColliderPair*)pair, pass);
                node->contacts = nw;
                node->slot->contacts = nw;
                if ((old == 0) != (node->contacts == 0))
                {
                    if (!(pair[0]->colliderFlags & (0x8000ull << 40)))
                    {
                        ClearRootTries((PlacedObject*)pair[0]);
                    }
                    if (!(pair[1]->colliderFlags & (0x8000ull << 40)))
                    {
                        ClearRootTries((PlacedObject*)pair[1]);
                    }
                }
            }
            else
            {
                ContactCursor p;
                for (p.it = node->contacts; p.it; p.it = p.it->next)
                {
                    NotifyContactEnds(w, 1, &p.it);
                }
            }
        }
    }
    for (o = (ContactBody*)w->updatedObjects.head; o; o = o->next)
    {
        if (o->kind & 4)
        {
            continue;
        }
        for (ch = o->children; ch; ch = ch->next)
        {
            if (ch->vt->releaseContacts)
            {
                ch->vt->releaseContacts(ch);
            }
        }
        o->colliderFlags |= 0x8000ull << 46;
    }
    for (o = (ContactBody*)w->updatedObjects.head; o; o = o->next)
    {
        if (o->colliderFlags & (0x8000ull << 46))
        {
            for (ch = o->children; ch; ch = ch->next)
            {
                if (ch->vt->collectContacts)
                {
                    ch->vt->collectContacts(ch);
                }
            }
            o->colliderFlags &= ~(0x8000ull << 46);
        }
        o->kind = 7;
    }
}

// Clears the collider's state bits and sets contact pair flags against every collider that has
// a contact table in use; flag 8 goes on one side or the other depending on whether either of
// the two classes' method 38 says the pair is to be handled.
void InitContactPairFlags(World* self, Collider* obj)
{
    obj->stateBits = 0;
    BodyContactTable* n = self->usedTables;
    while (n != 0) {
        if (n->owner != obj) {
            s32 mayContact = 0;
            if (obj->desc03()->testMayContact(obj, n->owner) || n->owner->desc03()->testMayContact(n->owner, obj)) {
                mayContact = 1;
            }
            SetContactPairFlags(self, obj->contacts, n, mayContact == 0 ? 8 : 0, mayContact ? 8 : 0);
        }
        n = n->next;
    }
}
