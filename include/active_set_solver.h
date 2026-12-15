// SPDX-License-Identifier: CC0-1.0
// The 0x50-byte solver state InitActiveSetSolver(solver, n) sets up: it clears the 0x50 bytes, allocates 2n
// items of 0x60 bytes (AllocateBackMemory) and makes four lists (SetListLinkOffset, link at 0x4C).
// PivotActiveSet pivots items between the lists, solving the linear system of the active ones
// each round; RunActiveSetSolver feeds the pending items to it; SolveActiveSetSystem keeps one on its
// stack. Written for this project from what the game's code does.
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
    BodyContact* contact;   // 0x00: the contact it solves, whose groupIndex picks its entry of `responses` (AddActiveSetItem)
    u8 reserved0[0x10 - 0x04];
    f32 axis[4];            // 0x10: the item's direction (a contact's normal, a friction item's sliding direction), dotted with each item's responses (AddActiveSetItem)
    ImpulseRow* rows[2];    // 0x20: one array of rows for each end of the contact: each part's change of velocity and spin per unit x (BuildContactItemRows)
    s32 kind;               // 0x28: an ActiveSetItemKind
    s32 bounded;            // 0x2C: nonzero, x stops at `limit` (PivotActiveSet)
    f32 limit;              // 0x30
    f32 x;                  // 0x34: the unknown (SolveActiveSetSystem returns it)
    f32 residual;           // 0x38: what is left to cancel; a pending item below -0.01 is pivoted in
    f32 rate;               // 0x3C: how fast residual changes with the active items' step
    u8 (*responses)[16];    // 0x40: per contact of the group (BodyContact::groupIndex), the change of its relative velocity per unit x (BuildContactItemRows)
    f32* row;               // 0x44: the item's row of the matrix; 0 until BuildContactItemRows builds it
    ActiveSetItem* twin;    // 0x48: a contact's normal item and the friction item added for it point at each other; the friction item's limit is its twin's x times the friction (AddFrictionItemsAndSolve)
    ActiveSetItem* next;    // 0x4C: the list link (ResetActiveSetSolver clears it and the word after)
    s32 afterNext;          // 0x50: cleared with next by ResetActiveSetSolver, never read
    u8 reserved1[0x60 - 0x54];
};

typedef char check_ActiveSetItem[sizeof(ActiveSetItem) == 0x60 ? 1 : -1];

struct ActiveSetSolver {
    union {
        s32 slots;          // 0x00: 2n, the number of items allocated (InitActiveSetSolver)
        u32 hdr;            // 0x00: SolveActiveSetSystem
    };
    s32 count;              // 0x04: PivotActiveSet
    u8* items;              // 0x08: the 2n items of 0x60 bytes (InitActiveSetSolver)
    ObjectList active;      // 0x0C: InitActiveSetSolver, PivotActiveSet; RunActiveSetSolver reads its head as a word
    ObjectList atLow;       // 0x18: items PivotActiveSet moves to and from the active list when one's value reaches zero
    ObjectList atHigh;      // 0x24: the same when it reaches its upper bound
    ObjectList pending;     // 0x30: RunActiveSetSolver walks it
    s32 activeCount;        // 0x3C: the active list's length (PivotActiveSet, RunActiveSetSolver)
    f32* matrix;            // 0x40: the active items' square matrix (PivotActiveSet)
    f32* factor;            // 0x44: what FactorMatrixLU makes of the matrix
    f32* rhs;               // 0x48: the negated values of the active items
    f32* solution;          // 0x4C: SolveTransposedLU's result
};

typedef char check_ActiveSetSolver[sizeof(ActiveSetSolver) == 0x50 ? 1 : -1];

#endif
