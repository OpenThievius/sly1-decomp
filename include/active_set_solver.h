// SPDX-License-Identifier: CC0-1.0
// The active-set solver: finds the impulses that hold a group of contacts apart. Each contact is an item, an
// unknown x >= 0 that changes the residual of every item, and the solve looks for residual + A x >= 0
// with one of the two 0 for each item (or x at its limit). An item is pending until the solve needs it,
// then active (its residual held at 0) or at rest at 0 or at its limit.
#ifndef ACTIVE_SET_SOLVER_H
#define ACTIVE_SET_SOLVER_H

#include "base_object.h"
#include "placed_object.h"

struct BodyContact;
struct ImpulseRow;      // collider.h

enum ActiveSetItemKind {
    ACTIVE_SET_KIND_CONTACT = 0,
    ACTIVE_SET_KIND_FRICTION = 1,   // a contact's friction (AddFrictionItemsAndSolve)
    ACTIVE_SET_KIND_EQUALITY = 2,   // a two-sided contact: always active, and x may be negative
};

// The offset of an item's list link.
#define ACTIVE_SET_ITEM_LINK offsetof(ActiveSetItem, next)

// An unknown of the solver.
struct ActiveSetItem {
    BodyContact* contact;
    Vec4 axis;              // the way it pushes end 0: the contact's normal, or against its sliding
    ImpulseRow* rows[2];    // for the body at each end of the contact, what a unit x does to each of its parts
    s32 kind;               // an ActiveSetItemKind
    s32 bounded;            // nonzero, x stops at limit
    f32 limit;
    f32 x;                  // the impulse, or in a depth pass the displacement
    f32 residual;           // the contact's speed along axis with its bounce, or in a depth pass its depth, plus what x has done
    f32 rate;               // how fast residual changes along the step being taken
    Vec4* responses;        // for each contact of the solve, what a unit x does to its relative velocity
    f32* row;               // for each item, what a unit x does to its residual; null until it is needed
    ActiveSetItem* twin;    // a contact's item and its friction's point at each other
    ActiveSetItem* next;    // in the list it is in
    s32 linkReserved;
};

typedef char check_ActiveSetItem[sizeof(ActiveSetItem) == 0x60 ? 1 : -1];

struct ActiveSetSolver {
    s32 capacity;           // the room for items: two for each contact
    s32 count;
    ActiveSetItem* items;
    ObjectList active;
    ObjectList atLow;       // the items at rest at 0
    ObjectList atHigh;      // and at their limit
    ObjectList pending;
    s32 activeCount;
    f32* matrix;            // the active items' rows, square
    f32* factor;            // its factors (FactorMatrixLU)
    f32* rhs;               // the active items' residuals, negated
    f32* solution;          // the change of x that brings them to 0
};

typedef char check_ActiveSetSolver[sizeof(ActiveSetSolver) == 0x50 ? 1 : -1];

// The solver's item at index.
inline ActiveSetItem* GetSolverItem(ActiveSetSolver* self, s32 index)
{
    return self->items + index;
}

#endif
