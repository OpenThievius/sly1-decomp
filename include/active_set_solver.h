// SPDX-License-Identifier: CC0-1.0
// The 0x50-byte solver state InitActiveSetSolver(solver, n) sets up: it clears the 0x50 bytes,
// allocates 2n items of 0x60 bytes (AllocateBackMemory) and makes four lists (SetListLinkOffset,
// link at 0x4C). PivotActiveSet pivots items between the lists, solving the linear system of the
// active ones each round; RunActiveSetSolver feeds the pending items to it; SolveActiveSetSystem
// keeps one on its stack.
#ifndef ACTIVE_SET_SOLVER_H
#define ACTIVE_SET_SOLVER_H

#include "base_object.h"

struct BodyContact;
struct ImpulseRow;      // collider.h

// ActiveSetItem::kind: a contact's non-negative item, a friction item AddFrictionItemsAndSolve adds,
// or an equality item RunActiveSetSolver activates at once and PivotActiveSet never drops.
enum ActiveSetItemKind {
    ACTIVE_SET_KIND_CONTACT = 0,
    ACTIVE_SET_KIND_FRICTION = 1,
    ACTIVE_SET_KIND_EQUALITY = 2,
};

// The offset of an item's list link (ActiveSetItem::next).
#define ACTIVE_SET_ITEM_LINK offsetof(ActiveSetItem, next)

// An item (0x60 bytes) of the solver: an unknown x in [0, limit] (no upper bound unless
// `bounded`), its residual and the rate that changes it, its row of the matrix, and the link
// (+0x4C) of the list it is in. For a contact item x is the impulse (in the depth pass a
// displacement) along axis, and the residual the contact's relative speed or depth along it: the solve
// looks for residual + A x >= 0 with x >= 0, one of the two zero (BuildContactItemRows).
// PivotActiveSet moves items between the lists. A body's clamp-contact-limit method
// (ClampTurningColliderContactLimit, ClampPlayerContactLimit, ClampAgentContactLimit) may lower
// the limit of an item of its contacts: the player lowers it when hurt, an agent clears it for a
// contact facing up (its normal.z above 0.7).
struct ActiveSetItem {
    BodyContact* contact;   // the contact it solves, whose groupIndex picks its entry of `responses` (AddActiveSetItem)
    u8 reserved0[12];
    f32 axis[4];            // the item's direction (a contact's normal, a friction item's sliding direction), dotted with each item's responses (AddActiveSetItem)
    ImpulseRow* rows[2];    // one array of rows for each end of the contact: each part's change of velocity and spin per unit x (BuildContactItemRows)
    s32 kind;               // an ActiveSetItemKind
    s32 bounded;            // nonzero, x stops at `limit` (PivotActiveSet)
    f32 limit;
    f32 x;                  // the unknown (SolveActiveSetSystem returns it)
    f32 residual;           // what is left to cancel; a pending item below -0.01 is pivoted in
    f32 rate;               // how fast residual changes with the active items' step
    u8 (*responses)[16];    // per contact of the group (BodyContact::groupIndex), the change of its relative velocity per unit x (BuildContactItemRows)
    f32* row;               // the item's row of the matrix; 0 until BuildContactItemRows builds it
    ActiveSetItem* twin;    // a contact's normal item and the friction item added for it point at each other; the friction item's limit is its twin's x times the friction (AddFrictionItemsAndSolve)
    ActiveSetItem* next;    // the list link (ResetActiveSetSolver clears it and the word after)
    s32 afterNext;          // cleared with next by ResetActiveSetSolver, never read
    u8 reserved1[12];
};

typedef char check_ActiveSetItem[sizeof(ActiveSetItem) == 0x60 ? 1 : -1];

struct ActiveSetSolver {
    union {
        s32 slots;          // 2n, the number of items allocated (InitActiveSetSolver)
        u32 hdr;            // SolveActiveSetSystem
    };
    s32 count;              // PivotActiveSet
    u8* items;              // the 2n items of 0x60 bytes (InitActiveSetSolver)
    ObjectList active;      // InitActiveSetSolver, PivotActiveSet; RunActiveSetSolver reads its head as a word
    ObjectList atLow;       // items PivotActiveSet moves to and from the active list when one's value reaches zero
    ObjectList atHigh;      // the same when it reaches its upper bound
    ObjectList pending;     // RunActiveSetSolver walks it
    s32 activeCount;        // the active list's length (PivotActiveSet, RunActiveSetSolver)
    f32* matrix;            // the active items' square matrix (PivotActiveSet)
    f32* factor;            // what FactorMatrixLU makes of the matrix
    f32* rhs;               // the negated values of the active items
    f32* solution;          // SolveTransposedLU's result
};

typedef char check_ActiveSetSolver[sizeof(ActiveSetSolver) == 0x50 ? 1 : -1];

// The solver's item at index.
inline ActiveSetItem* SolverItem(ActiveSetSolver* self, s32 index)
{
    return (ActiveSetItem*)self->items + index;
}

#endif
