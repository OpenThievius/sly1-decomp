// SPDX-License-Identifier: CC0-1.0
// Which bodies touch which. The ends of the bodies' boxes are kept sorted along three axes, and a
// pair of bodies whose boxes overlap on all of them gets a contact row in each body's contact table
// (the broad phase); UpdateWorldContacts then finds the contacts of each pair that has rows.
#include "common.h"
#include "world.h"
#include "placed_object.h"
#include "collider.h"
#include "functions/collider_contact.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/world_contacts.h"
#include "functions/memory_move.h"

// Sets and clears ContactPairFlag bits of a pair of bodies. A pair that becomes active gets its
// contact rows; one that no longer is loses them and their contacts, and both bodies wake.
void SetContactPairFlags(World* self, BodyContactTable* a, BodyContactTable* b, u8 set, u8 clear)
{
    ContactRow* rowA;
    ContactRow* rowB;
    // The pair's flags, at both orders in the table.
    s32 indexA = a - self->contactTables;
    s32 indexB = b - self->contactTables;
    u8* flagsAB = self->contactPairFlags + indexA * WORLD_CONTACT_TABLE_COUNT + indexB;
    u8* flagsBA = self->contactPairFlags + indexB * WORLD_CONTACT_TABLE_COUNT + indexA;
    u8 pairFlags = (set | *flagsAB) & ~clear;
    *flagsBA = pairFlags;
    *flagsAB = pairFlags;
    if ((pairFlags & CONTACT_PAIR_ACTIVE) == CONTACT_PAIR_ACTIVE || (pairFlags & CONTACT_PAIR_FORCED)) {
        if (pairFlags & CONTACT_PAIR_LINKED) {
            return;
        }
        u8 linked = pairFlags | CONTACT_PAIR_LINKED;
        *flagsAB = linked;
        *flagsBA = linked;
        rowA = PushContactRow(self, a, b);
        rowB = PushContactRow(self, b, a);
        rowA->mirrorHead = &rowB->head;
        rowB->mirrorHead = &rowA->head;
    } else if (pairFlags & CONTACT_PAIR_LINKED) {
        u8 unlinked = pairFlags & ~CONTACT_PAIR_LINKED;
        *flagsAB = unlinked;
        *flagsBA = unlinked;
        rowA = UnlinkContactRow(self, &a->head, b);
        rowB = UnlinkContactRow(self, &b->head, a);
        if (rowA->head) {
            FreePooledContactChain(self, rowA->head);
            if (!(rowA->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                ResetRootRestFrames(rowA->other);
            }
            if (!(rowB->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                ResetRootRestFrames(rowB->other);
            }
        }
        PushFreeSlot(&self->contactRowPool, rowA);
        PushFreeSlot(&self->contactRowPool, rowB);
    }
}

// Adds an empty row about the other table's body to a table and returns it.
ContactRow* PushContactRow(World* self, BodyContactTable* table, BodyContactTable* other)
{
    ContactRow* row = (ContactRow*)TakePoolSlot(&self->contactRowPool);
    row->head = NULL;
    row->other = other->owner;
    row->next = table->head;
    table->head = row;
    return row;
}

// Takes the row about the other table's body out of the rows at *head. Returns the row, or null when there is
// none.
ContactRow* UnlinkContactRow(void* unused, ContactRow** head, BodyContactTable* other)
{
    ContactRow* row = *head;
    Collider* wanted = other->owner;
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

// Returns the contact row of a collider's body about the other collider's body, or null.
ContactRow* FindContactRow(Collider* self, Collider* other)
{
    ContactRow* row = self->body()->contacts->head;
    PlacedObject* wanted = other->root;
    for (; row; row = row->next) {
        if (row->other == wanted) {
            return row;
        }
    }
    return NULL;
}

// Returns the first contact between the two colliders' bodies, or null when they have none.
BodyContact* GetContactsBetween(Collider* self, Collider* other)
{
    ContactRow* row = FindContactRow(self, other);
    BodyContact* head = NULL;
    if (row) {
        head = row->head;
    }
    return head;
}

// Adds the two ends of a body's box to each sweep axis, as the body joins the world.
void AddColliderToSweepAxes(World* self, Collider* body)
{
    for (s32 axis = 0; axis < SWEEP_AXIS_COUNT; axis++) {
        SweepEntry* entry = &self->sweepAxes[axis].entries[self->bodyCount * 2];
        entry->bound = &(&body->boundsMin.x)[axis];
        entry->end = 0;
        entry->body = body;
        entry++;
        entry->bound = &(&body->boundsMax.x)[axis];
        entry->body = body;
        entry->end = 1;
    }
    MarkSweepAxesUnsorted(self);
}

// Takes the two ends of a body's box out of each sweep axis, as the body leaves the world.
void RemoveColliderFromSweepAxes(World* self, Collider* body)
{
    SweepEntry* entries;
    SweepEntry* cur;
    SweepEntry* start;

    for (s32 axis = 0; axis < SWEEP_AXIS_COUNT; axis++) {
        entries = self->sweepAxes[axis].entries;
        cur = entries;
        for (;;) {
            if (cur->body != body) {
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
        // Close the gap of the low end, then (one entry further down) that of the high end.
        s32 between = cur - start;
        MoveMemory(start, start + 1, between * sizeof(SweepEntry) - sizeof(SweepEntry));
        MoveMemory(cur - 1, cur + 1, (self->bodyCount * 2 - (cur - entries)) * sizeof(SweepEntry) - sizeof(SweepEntry));
    }
}

// Marks the sweep axes for sorting, after a body has moved or one has joined the world.
void MarkSweepAxesUnsorted(World* self)
{
    self->sweepAxesSorted = 0;
}

// Sorts the sweep axes by insertion, since they change little from one frame to the next. Two boxes
// overlap on an axis while the low end of each lies below the high end of the other, so each time
// a low and a high end pass each other the pair's overlap flag for the axis changes.
void SortSweepAxes(World* self)
{
    if (self->bodyCount == 0 || self->sweepAxesSorted != 0) {
        return;
    }
    s32 axisSize = sizeof(SweepAxis);
    s32 axis = 0;
    u8 overlapBit = CONTACT_PAIR_OVERLAP_AXIS0;
    for (; axis < SWEEP_AXIS_COUNT; axis++) {
        SweepEntry* entries = (SweepEntry*)((u8*)self->sweepAxes + axis * axisSize);
        SweepEntry* entry = entries;
        f32 highest = *entry->bound;
        entry++;
        for (s32 left = self->bodyCount * 2; --left > 0; entry++) {
            f32 bound = *entry->bound;
            if (highest <= bound) {
                highest = bound;
            } else {
                // Out of order: walk it back past the larger bounds.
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
    self->sweepAxesSorted = 1;
}

// Clears ContactStateBit bits of a collider's body, so that the next contact pass redoes what they
// stand for: the collider has moved or changed.
void InvalidateContactState(void* unused, Collider* collider, u32 bits)
{
    Collider* body = collider->body();
    if (body) {
        body->stateBits &= ~bits;
    }
}

// A contact of the pass, as a list of one for ComputeContactVelocities.
struct ContactCursor {
    BodyContact* prev;
    BodyContact* it;
};

// The world's contact pass, before the objects' updates (sweep 0) and after them (sweep 1, which also
// sweeps the bodies along their motion). For each awake body that has changed, and each pair it has
// contact rows for, finds the pair's contacts again when either body has moved, else only tells
// both of the ones they have. Then the parts of the bodies let go of contacts out of date and
// collect their new ones, and every body is settled until it changes again.
void UpdateWorldContacts(World* self, s32 sweep)
{
    Collider* pair[2];
    Collider* body;
    Collider* part;
    SortSweepAxes(self);
    for (body = (Collider*)self->updatedObjects.head; body; body = (Collider*)body->updatedLink.next) {
        pair[0] = body;
        if (body->stateBits == CONTACT_STATE_SETTLED) {
            continue;
        }
        if (body->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
            continue;
        }
        body->colliderFlags |= COLLIDER_FLAG_CONTACTS_TOUCHED;
        ContactRow* row = pair[0]->contacts->head;
        for (; row; row = row->next) {
            s32 settled = CONTACT_STATE_SETTLED;
            u64 inActiveLists = PLACED_FLAG_IN_ACTIVE_LISTS;
            u64 untouchable = COLLIDER_FLAG_BODY_UNTOUCHABLE;
            u64 touched = COLLIDER_FLAG_CONTACTS_TOUCHED;
            pair[1] = row->other;
            // Of two bodies that have both changed, the one at the lower address handles the pair.
            if (pair[1] < pair[0] && pair[1]->stateBits != settled && (pair[1]->flags & inActiveLists)) {
                continue;
            }
            if (pair[1]->colliderFlags & untouchable) {
                continue;
            }
            pair[1]->colliderFlags |= touched;
            if (!(pair[0]->stateBits & CONTACT_STATE_CONTACTS_CURRENT)
                || !(pair[1]->stateBits & CONTACT_STATE_CONTACTS_CURRENT)) {
                // Replace the pair's contacts, in both rows.
                BodyContact* oldContacts = row->head;
                if (oldContacts) {
                    FreePooledContactChain(self, oldContacts);
                }
                *row->mirrorHead = row->head = BuildObjectPairContacts(self, pair, sweep);
                if ((oldContacts == NULL) != (row->head == NULL)) {
                    if (!(pair[0]->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                        ResetRootRestFrames(pair[0]);
                    }
                    if (!(pair[1]->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                        ResetRootRestFrames(pair[1]);
                    }
                }
            } else {
                ContactCursor cursor;
                for (cursor.it = row->head; cursor.it; cursor.it = cursor.it->next) {
                    ComputeContactVelocities(self, 1, &cursor.it);
                }
            }
        }
    }
    for (body = (Collider*)self->updatedObjects.head; body; body = (Collider*)body->updatedLink.next) {
        if (body->stateBits & CONTACT_STATE_PARTS_CURRENT) {
            continue;
        }
        for (part = (Collider*)body->parts.head; part; part = (Collider*)part->partLink.next) {
            if (part->descriptor()->releaseContacts) {
                part->descriptor()->releaseContacts(part);
            }
        }
        body->colliderFlags |= COLLIDER_FLAG_CONTACTS_TOUCHED;
    }
    for (body = (Collider*)self->updatedObjects.head; body; body = (Collider*)body->updatedLink.next) {
        if (body->colliderFlags & COLLIDER_FLAG_CONTACTS_TOUCHED) {
            for (part = (Collider*)body->parts.head; part; part = (Collider*)part->partLink.next) {
                if (part->descriptor()->collectContacts) {
                    part->descriptor()->collectContacts(part);
                }
            }
            body->colliderFlags &= ~COLLIDER_FLAG_CONTACTS_TOUCHED;
        }
        body->stateBits = CONTACT_STATE_SETTLED;
    }
}

// Sets which of the world's other bodies a body can touch at all, as it joins the world or changes
// what it ignores.
void InitContactPairFlags(World* self, Collider* body)
{
    body->stateBits = 0;
    BodyContactTable* table = self->usedContactTables;
    while (table) {
        if (table->owner != body) {
            s32 excluded = 0;
            if (body->descriptor()->ignoresContact(body, table->owner)
                || table->owner->descriptor()->ignoresContact(table->owner, body)) {
                excluded = 1;
            }
            SetContactPairFlags(self, body->contacts, table, excluded == 0 ? CONTACT_PAIR_NOT_EXCLUDED : 0,
                                excluded ? CONTACT_PAIR_NOT_EXCLUDED : 0);
        }
        table = table->next;
    }
}
