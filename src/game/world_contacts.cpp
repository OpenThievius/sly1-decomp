// SPDX-License-Identifier: CC0-1.0
// The world's contact pairs, 0x1385A0 to 0x138FF0 (no .rodata, .data or .bss of its own):
// SetContactPairFlags and the contact rows, the three sweep axes (add, remove, sort) and
// UpdateWorldContacts. Its edges follow the change of role: the buffered stream reader ends
// before it (buffered_stream.cpp) and the blend animations begin after it (blend_animation.cpp);
// LoopOverMinCountNoOp, which BuildCombinedBlendAnimation calls, goes with the blend animations.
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
#include "functions/collider_contact.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/world_contacts.h"
#include "contact_parts.h"

// Collider::stateBits of a body as the contact pass reads them: a clear bit says what changed
// since the last pass [inference: ClearRootObjectStateBits clears them when a body moves or
// changes shape]. The pass sets all of them again at its end.
enum ContactStateBit {
    CONTACT_STATE_CONTACTS_CURRENT = 1, // clear: the body's contacts with others are rebuilt
    CONTACT_STATE_PARTS_CURRENT = 4,    // clear: the body's parts release their contacts
    CONTACT_STATE_SETTLED = 7,          // all set: nothing to redo for the body
};

#define SWEEP_AXIS_COUNT 3
#define SWEEP_AXIS_ENTRIES 0x200    // entries of one axis: a start and an end for each of up to
                                    // 0x100 bodies, the world's contact tables; AddColliderToSweepAxes
                                    // does not check it, but zone spawns stop at 0xF7 bodies
                                    // (IsWorldBodyLimitReached)

// An entry of one of the three sweep axes (SWEEP_AXIS_ENTRIES of them each in sweepAxes): a
// body's start (0) or end (1) on the axis and the bound it reads.
struct SweepEntry {
    s32 end;                // 0x00
    Collider* body;         // 0x04
    f32* bound;             // 0x08
};

typedef char check_SweepEntry[sizeof(SweepEntry) == 12 ? 1 : -1];

// Sets and clears flag bits (ContactPairFlag) of a pair of bodies' contact tables in the world's
// pair table, kept the same at both orders. When the pair becomes active (all of
// CONTACT_PAIR_ACTIVE, or CONTACT_PAIR_FORCED) a contact row is linked into each table, each
// keeping the other's head; when it stops being active the rows are unlinked, their contacts
// freed, the bodies' roots' rest counts cleared and the rows returned to the pool.
void SetContactPairFlags(World* w, BodyContactTable* a, BodyContactTable* b, u8 set, u8 clr)
{
    ContactRow* rowA;
    ContactRow* rowB;
    // The pair's flag byte, at both orders in the table
    s32 indexA = a - w->tables;
    s32 indexB = b - w->tables;
    u8* flagsAB = w->tablePairFlags + (indexA << 8) + indexB;
    u8* flagsBA = w->tablePairFlags + (indexB << 8) + indexA;
    u8 pairFlags = (set | *flagsAB) & ~clr;
    *flagsBA = pairFlags;
    *flagsAB = pairFlags;
    if ((pairFlags & CONTACT_PAIR_ACTIVE) == CONTACT_PAIR_ACTIVE || (pairFlags & CONTACT_PAIR_FORCED)) {
        // Active: link a contact row into each table, once
        if (pairFlags & CONTACT_PAIR_LINKED) return;
        u8 linked = pairFlags | CONTACT_PAIR_LINKED;
        *flagsAB = linked;
        *flagsBA = linked;
        rowA = PushContactRow(w, a, b);
        rowB = PushContactRow(w, b, a);
        rowA->link = &rowB->head;
        rowB->link = &rowA->head;
    } else if (pairFlags & CONTACT_PAIR_LINKED) {
        // No longer active: unlink the rows, free their contacts and wake the bodies
        u8 unlinked = pairFlags & ~CONTACT_PAIR_LINKED;
        *flagsAB = unlinked;
        *flagsBA = unlinked;
        rowA = UnlinkContactRow(w, &a->head, b);
        rowB = UnlinkContactRow(w, &b->head, a);
        if (rowA->head) {
            FreePooledContactChain(w, rowA->head);
            if (!(rowA->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) ResetRootRestFrames(rowA->other);
            if (!(rowB->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) ResetRootRestFrames(rowB->other);
        }
        PushFreeSlot(&w->contactRowPool, rowA);
        PushFreeSlot(&w->contactRowPool, rowB);
    }
}

// Takes a row from the world's pool for the other table's body and pushes it, empty, on the
// front of the table's rows.
ContactRow* PushContactRow(World* self, BodyContactTable* table, BodyContactTable* other)
{
    ContactRow* row = (ContactRow*)TakePoolSlot(&self->contactRowPool);
    row->head = 0;
    row->other = other->owner;
    row->next = table->head;
    table->head = row;
    return row;
}

// Takes out of a table's rows the row about the key table's body and returns it, or 0 when
// there is none (SetContactPairFlags, ReleaseContactTable).
ContactRow* UnlinkContactRow(void* context, ContactRow** head, BodyContactTable* key)
{
    ContactRow* row = *head;
    Collider* wanted = key->owner;
    while (row) {
        if (row->other == wanted) {
            *head = row->next;
            break;
        }
        head = &row->next;
        row = row->next;
    }
    return row;
}

// The contact row of this collider's body about the other collider's body, or 0.
ContactRow* FindContactRow(Collider* self, Collider* other)
{
    ContactRow* row = self->root03()->contacts->head;
    PlacedObject* wanted = other->root;
    for (; row != 0; row = row->next) {
        if (row->other == wanted) {
            return row;
        }
    }
    return 0;
}

// The first contact between the two colliders' bodies, or 0 when they have none.
s32 GetContactRowHead(Collider* self, Collider* other)
{
    ContactRow* row = FindContactRow(self, other);
    s32 head = 0;
    if (row != 0) {
        head = (s32)row->head;
    }
    return head;
}

// Adds the collider's start and end entries (its box's low and high bound on the axis) at the
// end of each of the three sweep axes and marks the axes unsorted (a body joining the world).
void AddColliderToSweepAxes(World* self, void* collider)
{
    s32 bodyEntriesSize = 2 * sizeof(SweepEntry);
    s32 endEntry = 1;
    f32* maxBound = (f32*)&((Collider*)collider)->boundsMax;
    f32* minBound = (f32*)&((Collider*)collider)->boundsMin;
    s32 axisOffset = 0;
    s32 axesLeft = SWEEP_AXIS_COUNT - 1;
    do {
        axesLeft--;
        SweepEntry* entry = (SweepEntry*)(self->sweepAxes + axisOffset + self->bodyCount * bodyEntriesSize);
        axisOffset += SWEEP_AXIS_ENTRIES * sizeof(SweepEntry);
        entry->bound = minBound;
        entry->end = 0;
        entry->body = (Collider*)collider;
        minBound++;
        entry++;
        entry->bound = maxBound;
        entry->body = (Collider*)collider;
        entry->end = endEntry;
        maxBound++;
    } while (axesLeft >= 0);
    MarkSweepAxesUnsorted(self);
}

// Takes the collider's two entries out of each of the three axes (a body leaving the world):
// the scan passes the other colliders' entries, remembers the collider's start entry and stops
// at its end entry, and MoveMemory closes the two gaps.
void RemoveColliderFromSweepAxes(World* self, void* owner)
{
    s32 axis;
    SweepEntry* entries;
    SweepEntry* cur;
    SweepEntry* start;

    for (axis = 0; axis < SWEEP_AXIS_COUNT; axis++) {
        entries = (SweepEntry*)(self->sweepAxes + axis * (SWEEP_AXIS_ENTRIES * sizeof(SweepEntry)));
        cur = entries;
        for (;;) {
            if (cur->body != owner) {
                cur++;
                continue;
            }
            if (cur->end == 0) {
                start = cur;
            } else {
                break;
            }
            cur++;
        }
        // Close the gap of the start entry, then (one entry further down) that of the end entry.
        s32 between = cur - start;
        MoveMemory(start, start + 1, between * (s32)sizeof(SweepEntry) - (s32)sizeof(SweepEntry));
        MoveMemory(cur - 1, cur + 1, (self->bodyCount * 2 - (cur - entries)) * (s32)sizeof(SweepEntry) - (s32)sizeof(SweepEntry));
    }
}

// Marks the world's sweep axes as needing a new sort.
void MarkSweepAxesUnsorted(World* self)
{
    self->sweepSorted = 0;
}

// Sorts the three sweep axes' entries by their bounds (insertion sort, as they change little from
// one frame to the next) and, for each start passing an end, sets or clears the pair's overlap
// bit for the axis (CONTACT_PAIR_OVERLAP_AXIS0 shifted by the axis): the pair overlaps on the
// axis while the start lies below the end. Runs at the start of UpdateWorldContacts.
void SortSweepAxes(World* self)
{
    if (self->bodyCount == 0 || self->sweepSorted != 0) {
        return;
    }
    s32 axisSize = SWEEP_AXIS_ENTRIES * sizeof(SweepEntry);
    s32 axis = 0;
    u8 overlapBit = CONTACT_PAIR_OVERLAP_AXIS0;
    for (; axis < SWEEP_AXIS_COUNT; axis++) {
        SweepEntry* entries = (SweepEntry*)(self->sweepAxes + axis * axisSize);
        SweepEntry* entry = entries;
        f32 highest = *entry->bound;
        entry++;
        for (s32 left = self->bodyCount * 2; --left > 0; entry++) {
            f32 bound = *entry->bound;
            if (highest <= bound) {
                highest = bound;
            } else {
                // Out of order: walk it back past the larger bounds, setting (a start) or
                // clearing (an end) the axis bit of each pair it passes the other end of
                SweepEntry* before = entry - 1;
                while (before >= entries) {
                    if (*before->bound <= bound) {
                        break;
                    }
                    if (entry->end != before->end) {
                        if (entry->end == 0) {
                            SetContactPairFlags(self, entry->body->contacts, before->body->contacts, overlapBit, 0);
                        } else {
                            SetContactPairFlags(self, entry->body->contacts, before->body->contacts, 0, overlapBit);
                        }
                    }
                    before--;
                }
                before++;
                SweepEntry held = *entry;
                MoveMemory(before + 1, before, (entry - before) * sizeof(SweepEntry));
                *before = held;
            }
        }
        overlapBit <<= 1;
    }
    self->sweepSorted = 1;
}

// Clears the given state bits (ContactStateBit) of the owner's body, so that the next contact
// pass redoes what they stand for (a collider that moved or changed).
void ClearRootObjectStateBits(void* world, Collider* owner, u32 mask)
{
    Collider* body = owner->root03();
    if (body) {
        body->stateBits &= ~mask;
    }
}

// NotifyContactEnds' list of one contact, as the pass passes it.
struct ContactCursor
{
    BodyContact* prev;
    BodyContact* it;
};

// The world's contact pass (UpdateWorld runs it with pass 0 before the objects' updates and 1
// after; PlaceColliderClearOfContacts with 0): sorts the sweep axes (the broad phase: only pairs
// whose boxes overlap on all three axes and that neither side ignores, ContactPairFlag, have
// contact rows, besides CONTACT_PAIR_FORCED pairs, which have them whatever the boxes do), then
// for each updated body not settled and each of its contact rows: rebuilds the pair's contacts
// when either body's contacts are out of date (BuildObjectPairContacts, with pass as its sweep
// flag, clearing the bodies' roots' rest counts when the pair gains or loses contacts), else
// notifies the ends of its contacts again (their velocities refreshed). Then every body whose
// parts are out of date has them release their contacts (slot 64), every touched body has them
// collect theirs (slot 63), and all bodies are settled again.
void UpdateWorldContacts(World* w, s32 pass)
{
    ContactBody* pair[2];
    ContactBody* body;
    ContactPart* part;
    SortSweepAxes(w);
    for (body = (ContactBody*)w->updatedObjects.head; body; body = body->next)
    {
        pair[0] = body;
        if (body->stateBits == CONTACT_STATE_SETTLED)
        {
            continue;
        }
        if (body->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE)
        {
            continue;
        }
        body->colliderFlags |= COLLIDER_FLAG_CONTACTS_TOUCHED;
        ContactNode* row = pair[0]->contacts->head;
        for (; row; row = row->next)
        {
            s32 settled = CONTACT_STATE_SETTLED;
            u64 inActiveLists = PLACED_FLAG_IN_ACTIVE_LISTS;
            u64 untouchable = COLLIDER_FLAG_BODY_UNTOUCHABLE;
            u64 touched = COLLIDER_FLAG_CONTACTS_TOUCHED;
            pair[1] = row->other;
            // A lower body that is itself unsettled in the pass handles the pair [inference]
            if (pair[1] < pair[0] && pair[1]->stateBits != settled && (pair[1]->placedFlags & inActiveLists))
            {
                continue;
            }
            if (pair[1]->colliderFlags & untouchable)
            {
                continue;
            }
            pair[1]->colliderFlags |= touched;
            if (((pair[0]->stateBits ^ CONTACT_STATE_CONTACTS_CURRENT) & CONTACT_STATE_CONTACTS_CURRENT)
                || ((pair[1]->stateBits ^ CONTACT_STATE_CONTACTS_CURRENT) & CONTACT_STATE_CONTACTS_CURRENT))
            {
                // Out of date: replace the pair's contacts, in both rows
                BodyContact* oldContacts = row->head;
                if (oldContacts)
                {
                    FreePooledContactChain(w, oldContacts);
                }
                BodyContact* newContacts = BuildObjectPairContacts(w, (ColliderPair*)pair, pass);
                row->head = newContacts;
                *row->mirrorHead = newContacts;
                if ((oldContacts == 0) != (row->head == 0))
                {
                    if (!(pair[0]->colliderFlags & COLLIDER_FLAG_TREE_LOCKED))
                    {
                        ResetRootRestFrames((PlacedObject*)pair[0]);
                    }
                    if (!(pair[1]->colliderFlags & COLLIDER_FLAG_TREE_LOCKED))
                    {
                        ResetRootRestFrames((PlacedObject*)pair[1]);
                    }
                }
            }
            else
            {
                ContactCursor cursor;
                for (cursor.it = row->head; cursor.it; cursor.it = cursor.it->next)
                {
                    NotifyContactEnds(w, 1, &cursor.it);
                }
            }
        }
    }
    // Parts out of date release their contacts
    for (body = (ContactBody*)w->updatedObjects.head; body; body = body->next)
    {
        if (body->stateBits & CONTACT_STATE_PARTS_CURRENT)
        {
            continue;
        }
        for (part = body->parts; part; part = part->next)
        {
            if (part->vt->releaseContacts)
            {
                part->vt->releaseContacts(part);
            }
        }
        body->colliderFlags |= COLLIDER_FLAG_CONTACTS_TOUCHED;
    }
    // Touched bodies' parts collect their contacts; every body is settled again
    for (body = (ContactBody*)w->updatedObjects.head; body; body = body->next)
    {
        if (body->colliderFlags & COLLIDER_FLAG_CONTACTS_TOUCHED)
        {
            for (part = body->parts; part; part = part->next)
            {
                if (part->vt->collectContacts)
                {
                    part->vt->collectContacts(part);
                }
            }
            body->colliderFlags &= ~COLLIDER_FLAG_CONTACTS_TOUCHED;
        }
        body->stateBits = CONTACT_STATE_SETTLED;
    }
}

// Sets a body's pair flags against every other body with a contact table in use (a body joining
// the world): clears its state bits, then sets CONTACT_PAIR_NOT_EXCLUDED when neither class's
// ignoresContact (slot 56) ignores the other and clears it otherwise.
void InitContactPairFlags(World* self, Collider* obj)
{
    obj->stateBits = 0;
    BodyContactTable* table = self->usedTables;
    while (table != 0) {
        if (table->owner != obj) {
            s32 excluded = 0;
            if (obj->desc03()->ignoresContact(obj, table->owner) || table->owner->desc03()->ignoresContact(table->owner, obj)) {
                excluded = 1;
            }
            SetContactPairFlags(self, obj->contacts, table, excluded == 0 ? CONTACT_PAIR_NOT_EXCLUDED : 0, excluded ? CONTACT_PAIR_NOT_EXCLUDED : 0);
        }
        table = table->next;
    }
}
