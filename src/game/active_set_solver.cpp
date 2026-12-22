// SPDX-License-Identifier: CC0-1.0
// The active-set solver, the bounded linear solve that gives the contacts' impulses, and the drawing of an
// object into a texture (DrawPlacedObjectParts).
#include "common.h"
#include "shapes.h"
#include "list_walk.h"
#include "shadow_caster.h"
#include "packet_writer.h"
#include "collider.h"
#include "active_set_solver.h"
#include "texture_projector.h"
#include "deferred_request.h"
#include "model_part_request.h"
#include "model_part.h"
#include "vu0.h"
#include "fpu.h"
#include "vu_programs.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/placed_object_model.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/symmetric_solve.h"
#include "functions/vif_writer.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "functions/matrix.h"

// The draw group a texture's parts count as, that of the scene's plain parts.
#define TEXTURE_PART_DRAW_GROUP 3

// What cut a pivot step short.
enum ActiveSetStepStop {
    ACTIVE_SET_STOP_NONE = 0,               // nothing: a full step
    ACTIVE_SET_STOP_LOW_RESIDUAL = 1,       // the residual of an item resting at 0 reached 0
    ACTIVE_SET_STOP_ACTIVE_AT_ZERO = 2,     // an active item reached 0
    ACTIVE_SET_STOP_HIGH_RESIDUAL = 3,      // the residual of an item resting at its limit reached 0
    ACTIVE_SET_STOP_ACTIVE_AT_LIMIT = 4,    // an active item reached its limit
};

#define ACTIVE_SET_MAX_PIVOTS 10            // pivot rounds of one PivotActiveSet call
#define ACTIVE_SET_EPSILON 0.0001f          // changes and values smaller than this count as 0
#define ACTIVE_SET_ENTER_RESIDUAL (-0.01f)  // a pending item's residual must be below this to enter
#define FRICTION_MIN_SLIDE_SQ 0.01f         // squared sliding speed a contact needs to get friction

// Carries the unit square to the clip space, so that a texture's 0 to 1 fills the target.
Mat4A g_unitSquareToClipMatrix = { {
    { 2.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 2.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 0.0f, 0.0f },
    { -1.0f, -1.0f, 0.0f, 1.0f },
} };

// Deferred draw callback of a texture render object (QueueShadowCasterDraw): draws the object's parts, as
// its draw range projects them, between the packets that set up its texture as the target and set the
// screen back.
void DrawPlacedObjectParts(DeferredRequest* self)
{
    ModelPartRequest request;
    Mat4A matrix;
    ShadowCaster* object = self->shadowCaster;
    AddDmaRefTag(&g_vifPacketWriter, object->beginPacketQwc, object->beginPacket);
    FillMemory(&request, 0, sizeof(request));
    request.kind = TEXTURE_PART_DRAW_GROUP;
    request.fn = DrawModelPart;
    request.block = self->block;
    request.obj = object;
    request.model = &object->model;
    matrix = MultiplyMatrices(g_unitSquareToClipMatrix, object->targetProjector->viewProjection);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifBaseOffset(&g_vifPacketWriter, 0, 0);
    WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, &matrix, VU1_VIEW_PROJECTION);
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 partIndex = 0; partIndex < object->model.count; partIndex++) {
        request.part = &object->model.parts[partIndex];
        DrawModelPart(&request);
    }
    AddDmaRefTag(&g_vifPacketWriter, object->softenPacketQwc, object->softenPacket);
}

// Sets up the solver for count contacts, in back memory: room for an item and a friction item each, and
// the matrices the pivoting uses.
void InitActiveSetSolver(ActiveSetSolver* self, s32 count)
{
    FillMemory(self, 0, sizeof(ActiveSetSolver));
    s32 capacity = count * 2;
    self->capacity = capacity;
    s32 itemBytes = sizeof(ActiveSetItem) * capacity;
    self->items = (ActiveSetItem*)AllocateBackMemory(itemBytes);
    FillMemory(self->items, 0, itemBytes);
    SetListLinkOffset(&self->active, ACTIVE_SET_ITEM_LINK);
    SetListLinkOffset(&self->atLow, ACTIVE_SET_ITEM_LINK);
    SetListLinkOffset(&self->atHigh, ACTIVE_SET_ITEM_LINK);
    SetListLinkOffset(&self->pending, ACTIVE_SET_ITEM_LINK);
    s32 matrixBytes = capacity * capacity * sizeof(f32);
    self->matrix = (f32*)AllocateBackMemory(matrixBytes);
    self->factor = (f32*)AllocateBackMemory(matrixBytes);
    self->rhs = (f32*)AllocateBackMemory(count * 2 * sizeof(f32));
    self->solution = (f32*)AllocateBackMemory(count * 2 * sizeof(f32));
}

// Puts all items back in the pending list, with no value, for another solve of the same contacts.
void ResetActiveSetSolver(ActiveSetSolver* self)
{
    self->activeCount = 0;
    ClearList(&self->active);
    ClearList(&self->atLow);
    ClearList(&self->atHigh);
    ClearList(&self->pending);
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* item = SolverItem(self, i);
        item->x = item->residual = 0.0f;
        FillMemory(&item->next, 0, sizeof(ListLink));
        AppendToList(&self->pending, item);
    }
}

// Adds an item to the solver, with its column in the rows already built.
void AddActiveSetItem(ActiveSetSolver* self, ActiveSetItem* item)
{
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* other = SolverItem(self, i);
        f32* row = other->row;
        if (row) {
            Vu0::Vec dot = Vu0::Dot(Vu0::Vec::Of(item->axis), Vu0::Vec::Of(other->responses[item->contact->groupIndex]));
            Vu0::StoreX(row[self->count], dot.q);
        }
    }
    AppendToList(&self->pending, item);
    self->count++;
}

// Works out what a unit impulse of an item does, the first time the item is needed: to each part of the two
// bodies (rows), to the relative velocity of each contact of the solve (responses), and so to the
// residual of each item (row). parts lists each body's parts, partCounts of them, by its solverIndex.
void BuildContactItemRows(ActiveSetSolver* self, s32 passFlags, ActiveSetItem* item, s32 contactCount,
                          BodyContact** contacts, s32* partCounts, Collider*** parts)
{
    BodyContact* contact = item->contact;
    for (s32 i = 0; i < 2; i++) {
        Collider* body = contact->end[i].body;
        if (body && body->solverIndex >= 0) {
            s32 index = body->solverIndex;
            ImpulseRow* rows = (ImpulseRow*)AllocateZeroedBackMemory(partCounts[index] * sizeof(ImpulseRow));
            item->rows[i] = rows;
            body->descriptor()->computeImpulseResponse(body, passFlags, contact, i, item, rows);
            body->descriptor()->addParentVelocityToChildRows(body, passFlags, partCounts[index], parts[index], rows);
        }
    }
    Vec4* responses = (Vec4*)AllocateBackMemory(contactCount * sizeof(Vec4));
    item->responses = responses;
    Vec4 endVelocity[2];
    for (s32 i = 0; i < contactCount; i++, responses++) {
        ContactEnd* ends = contacts[i]->end;
        for (s32 endIndex = 0; endIndex < 2; endIndex++) {
            Collider* body = ends[endIndex].body;
            if (!body || body->solverIndex < 0) {
                Vu0::Q(endVelocity[endIndex]) = Vu0::Zero();
            } else if (body == contact->end[0].body) {
                Collider* part = ends[endIndex].part;
                ComputeColliderPointVelocity(part, &ends[endIndex].point, &item->rows[0][part->partIndex],
                                             &endVelocity[endIndex]);
            } else if (body == contact->end[1].body) {
                Collider* part = ends[endIndex].part;
                ComputeColliderPointVelocity(part, &ends[endIndex].point, &item->rows[1][part->partIndex],
                                             &endVelocity[endIndex]);
            } else {
                Vu0::Q(endVelocity[endIndex]) = Vu0::Zero();
            }
        }
        Vu0::Q(*responses) = Vu0::Sub(Vu0::Vec::Of(endVelocity[0]), Vu0::Vec::Of(endVelocity[1])).q;
    }
    f32* row = (f32*)AllocateBackMemory(self->capacity * sizeof(f32));
    item->row = row;
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* other = SolverItem(self, i);
        Vu0::StoreX(*row, Vu0::Dot(Vu0::Vec::Of(other->axis), Vu0::Vec::Of(item->responses[other->contact->groupIndex])).q);
        row++;
    }
}

// Makes entering (if any) active, then solves for the active items and steps toward the solution until an
// item gets in the way: an active one that reaches 0 or its limit comes to rest there, and one resting
// there whose residual turns the other way becomes active again. Ends with a full step, when entering
// itself comes to rest, or after ACTIVE_SET_MAX_PIVOTS rounds.
void PivotActiveSet(ActiveSetSolver* self, ActiveSetItem* entering)
{
    ActiveSetItem* rowItem;
    ActiveSetItem* columnItem;
    f32* solved;
    s32 i;
    if (entering) {
        RemoveFromList(&self->pending, entering);
        AppendToList(&self->active, entering);
        self->activeCount++;
    }
    s32 pivots = 0;
    do {
        {
            f32* out = self->matrix;
            for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
                for (columnItem = (ActiveSetItem*)self->active.head; columnItem; columnItem = columnItem->next) {
                    *out = rowItem->row[columnItem - self->items];
                    out++;
                }
            }
        }
        FactorMatrixLU(self->activeCount, self->matrix, self->factor);
        // Solve for the change of each active item's value that brings its residual to 0
        f32* out = self->rhs;
        for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
            *out = -rowItem->residual;
            out++;
        }
        SolveTransposedLU(self->activeCount, self->factor, self->rhs, self->solution);
        // Each item's residual rate along that change
        for (i = 0; i < self->count; i++) {
            f32 sum = 0.0f;
            solved = self->solution;
            for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
                sum += *solved * rowItem->row[i];
                solved++;
            }
            self->items[i].rate = sum;
        }

        // The longest step (at most 1) before an active item's value reaches 0 or its limit, or
        // the residual of an item resting at a bound reaches 0
        ActiveSetItem* best = NULL;
        f32 bestStep = 1.0f;
        s32 stop = ACTIVE_SET_STOP_NONE;
        solved = self->solution;
        for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
            f32 change = *solved;
            solved++;
            if (rowItem->kind != ACTIVE_SET_KIND_EQUALITY) {
                if (change > ACTIVE_SET_EPSILON) {
                    if (rowItem->bounded != 0) {
                        f32 step = (rowItem->limit - rowItem->x) / change;
                        if (step < bestStep) {
                            bestStep = step;
                            best = rowItem;
                            stop = ACTIVE_SET_STOP_ACTIVE_AT_LIMIT;
                        }
                    }
                } else if (change < -ACTIVE_SET_EPSILON) {
                    f32 step = -rowItem->x / change;
                    if (step < bestStep) {
                        bestStep = step;
                        best = rowItem;
                        stop = ACTIVE_SET_STOP_ACTIVE_AT_ZERO;
                    }
                }
            }
        }
        for (ActiveSetItem* resting = (ActiveSetItem*)self->atLow.head; resting; resting = resting->next) {
            f32 change = resting->rate;
            if (!(change > -ACTIVE_SET_EPSILON)) {
                f32 step = -resting->residual / change;
                if (step < bestStep) {
                    bestStep = step;
                    best = resting;
                    stop = ACTIVE_SET_STOP_LOW_RESIDUAL;
                }
            }
        }
        for (ActiveSetItem* resting = (ActiveSetItem*)self->atHigh.head; resting; resting = resting->next) {
            f32 change = resting->rate;
            if (!(change < ACTIVE_SET_EPSILON)) {
                f32 step = -resting->residual / change;
                if (step < bestStep) {
                    bestStep = step;
                    best = resting;
                    stop = ACTIVE_SET_STOP_HIGH_RESIDUAL;
                }
            }
        }
        // Take the step
        for (i = 0; i < self->count; i++) {
            ActiveSetItem* item = SolverItem(self, i);
            item->residual += bestStep * item->rate;
        }
        solved = self->solution;
        for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
            rowItem->x += bestStep * *solved;
            solved++;
        }
        // Move the item that cut the step short between the lists; a full step ends the pivot
        switch (stop) {
        case ACTIVE_SET_STOP_NONE:
            return;
        case ACTIVE_SET_STOP_ACTIVE_AT_ZERO:
            self->activeCount--;
            RemoveFromList(&self->active, best);
            AppendToList(&self->atLow, best);
            if (best == entering) {
                return;
            }
            break;
        case ACTIVE_SET_STOP_LOW_RESIDUAL:
            self->activeCount++;
            RemoveFromList(&self->atLow, best);
            AppendToList(&self->active, best);
            break;
        case ACTIVE_SET_STOP_ACTIVE_AT_LIMIT:
            self->activeCount--;
            RemoveFromList(&self->active, best);
            AppendToList(&self->atHigh, best);
            if (best == entering) {
                return;
            }
            break;
        case ACTIVE_SET_STOP_HIGH_RESIDUAL:
            self->activeCount++;
            RemoveFromList(&self->atHigh, best);
            AppendToList(&self->active, best);
            break;
        }
        pivots++;
    } while (pivots < ACTIVE_SET_MAX_PIVOTS);
}

// Solves the pending items: all the equality items first, then the one whose residual is most negative,
// until none is below ACTIVE_SET_ENTER_RESIDUAL.
void RunActiveSetSolver(ActiveSetSolver* self, s32 passFlags, s32 contactCount, BodyContact** contacts,
                        s32* partCounts, Collider*** parts)
{
    ListFrame walk;
    BeginListWalk(&walk, &self->pending);
    ActiveSetItem* node;
    while ((node = NextInList<ActiveSetItem>(&walk))) {
        if (node->kind == ACTIVE_SET_KIND_EQUALITY) {
            if (!node->row) {
                BuildContactItemRows(self, passFlags, node, contactCount, contacts, partCounts, parts);
            }
            RemoveFromList(&self->pending, node);
            AppendToList(&self->active, node);
            self->activeCount++;
        }
    }
    PivotActiveSet(self, NULL);
    EndListWalk(&walk);
    for (;;) {
        ListFrame frame;
        f32 lowest = ACTIVE_SET_ENTER_RESIDUAL;
        ActiveSetItem* entering = NULL;
        for (ActiveSetItem* item = (ActiveSetItem*)self->pending.head; item; item = item->next) {
            if (item->residual < lowest) {
                lowest = item->residual;
                entering = item;
            }
        }
        if (!entering) {
            break;
        }
        if (!entering->row) {
            BuildContactItemRows(self, passFlags, entering, contactCount, contacts, partCounts, parts);
        }
        PivotActiveSet(self, entering);
    }
}

// Solves the contacts, then again and again with a friction item added for the one that slides fastest,
// until none slides.
void AddFrictionItemsAndSolve(ActiveSetSolver* self, s32 passFlags, s32 contactCount, BodyContact** contacts,
                              s32* partCounts, Collider*** parts, f32 dt)
{
    Vec4 best;
    for (;;) {
        RunActiveSetSolver(self, passFlags, contactCount, contacts, partCounts, parts);
        // Find the pushing contact whose relative velocity, after the solved impulses, slides
        // fastest along its surface
        s32 bestIndex = -1;
        Vu0::Q(best) = Vu0::Zero();
        f32 bestSlideSq = FRICTION_MIN_SLIDE_SQ;
        BodyContact* bestContact = NULL;
        for (s32 i = 0; i < contactCount; i++) {
            ActiveSetItem* item = SolverItem(self, i);
            if (item->twin || item->x < ACTIVE_SET_EPSILON || item->kind == ACTIVE_SET_KIND_EQUALITY) {
                continue;
            }
            BodyContact* contact = contacts[i];
            if (contact->friction < ACTIVE_SET_EPSILON) {
                continue;
            }
            // The contact's relative velocity plus every solved item's effect on it
            Vec4 velocity = contact->relativeVelocity;
            for (s32 otherIndex = 0; otherIndex < self->count; otherIndex++) {
                ActiveSetItem* other = SolverItem(self, otherIndex);
                if (other->x != 0.0f) {
                    Vu0::Q(velocity) = Vu0::MulAddX(Vu0::Q(velocity), Vu0::Q(other->responses[i]), Vu0::Scalar(other->x));
                }
            }
            // Its part along the surface (the normal component removed)
            u128 relative = Vu0::Q(velocity);
            u128 normal = Vu0::Q(contact->normal);
            u128 tangent = Vu0::Sub(relative, Vu0::MulX(normal, Vu0::Dot(relative, normal)));
            u128 tangentDot = Vu0::Dot(tangent, tangent);
            Vu0::Q(velocity) = tangent;
            f32 slideSq = Vu0::ToFloat(tangentDot);
            if (bestSlideSq < slideSq) {
                Vu0::Q(best) = tangent;
                bestSlideSq = slideSq;
                bestIndex = i;
                bestContact = contact;
            }
        }
        if (!bestContact) {
            return;
        }
        // Add a friction item against that sliding, bounded by the normal force times the
        // friction, paired with the contact's normal item
        ActiveSetItem* frictionItem = SolverItem(self, self->count);
        ActiveSetItem* twin = SolverItem(self, bestIndex);
        frictionItem->twin = twin;
        twin->twin = frictionItem;
        f32 negSlideSpeed = -Fpu::Sqrt(bestSlideSq);
        frictionItem->contact = bestContact;
        ContactEnd* end = bestContact->end;
        frictionItem->residual = negSlideSpeed;
        Vu0::Q(frictionItem->axis) = Vu0::MulX(Vu0::Q(best), Vu0::Scalar(1.0f / negSlideSpeed));
        frictionItem->kind = ACTIVE_SET_KIND_FRICTION;
        frictionItem->bounded = 1;
        frictionItem->limit = frictionItem->twin->x * bestContact->friction;
        for (s32 endIndex = 0; endIndex < 2; endIndex++) {
            Collider* handler = FindContactHandler(end[endIndex].part, offsetof(ColliderDescriptor, clampContactLimit));
            if (handler && handler->descriptor()->clampContactLimit) {
                handler->descriptor()->clampContactLimit(handler, passFlags | SOLVE_ITEM_FRICTION, frictionItem, endIndex, dt);
            }
        }
        AddActiveSetItem(self, frictionItem);
    }
}

// Adds v to sum, cut to length limit when it is longer (limitSq is limit squared).
static inline void AddLimited(Vec4* sum, Vec4* v, f32 limitSq, f32 limit)
{
    f32 lengthSq = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*v), Vu0::Vec::Of(*v)));
    if (limitSq < lengthSq) {
        Vu0::Vec start = Vu0::Vec::Of(*sum);
        Vu0::Vec scale = Vu0::Vec::Scalar(limit / Fpu::Sqrt(lengthSq));
        Vu0::Q(*sum) = Vu0::MulAddX(start, Vu0::Vec::Of(*v), scale).q;
    } else {
        Vu0::Q(*sum) = Vu0::Add(Vu0::Vec::Of(*sum), Vu0::Vec::Of(*v)).q;
    }
}

// Queues what the solved items do to each part on the part (pendingLinear, pendingAngular): the motion of
// its own that adds to its parent's, in the parent's frame, as its anchors allow and cut to maxLinear
// and maxAngular. parts lists each body's parts, partCounts of them.
void ApplySolvedImpulsesToParts(ActiveSetSolver* self, s32 bodyCount, s32* partCounts, Collider*** parts,
                                f32 maxLinear, f32 maxAngular)
{
    s32 body;

    // What the items together do to each part of each body
    PushBackMemoryMark();
    ImpulseRow** bodyImpulses = (ImpulseRow**)AllocateBackMemory(bodyCount * sizeof(ImpulseRow*));
    for (body = 0; body < bodyCount; body++) {
        bodyImpulses[body] = (ImpulseRow*)AllocateZeroedBackMemory(partCounts[body] * sizeof(ImpulseRow));
    }
    f32 maxLinearSq = maxLinear * maxLinear;
    f32 maxAngularSq = maxAngular * maxAngular;
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* item = SolverItem(self, i);
        s32 endIndex;
        if (item->x == 0.0f) {
            continue;
        }
        for (endIndex = 0; endIndex < 2; endIndex++) {
            Collider* endBody = item->contact->end[endIndex].body;
            s32 part;
            if (!endBody) {
                continue;
            }
            s32 bodyIndex = endBody->solverIndex;
            if (bodyIndex < 0) {
                continue;
            }
            ImpulseRow* row = item->rows[endIndex];
            ImpulseRow* impulses = bodyImpulses[bodyIndex];
            for (part = 0; part < partCounts[bodyIndex]; part++) {
                u128 lin = Vu0::Q(impulses[part].linear);
                Vu0::Q(impulses[part].linear) = Vu0::MulAddX(lin, Vu0::Q(row[part].linear), Vu0::LoadScalar(item->x));
                u128 ang = Vu0::Q(impulses[part].angular);
                Vu0::Q(impulses[part].angular) = Vu0::MulAddX(ang, Vu0::Q(row[part].angular), Vu0::LoadScalar(item->x));
            }
        }
    }
    // The part of it that is each part's own
    for (body = 0; body < bodyCount; body++) {
        s32 partCount = partCounts[body];
        ImpulseRow* impulses = bodyImpulses[body];
        Collider** list = parts[body];
        for (s32 i = 0; i < partCount; i++) {
            Collider* part = list[i];
            ImpulseRow* own = &impulses[part->partIndex];
            Collider* parent = (Collider*)part->parent;
            if (parent) {
                ImpulseRow* carried = &impulses[parent->partIndex];
                Vec4 lin;
                Vec4 ang;
                Vec4 linLocal;
                Vec4 angLocal;
                ComputeColliderPointVelocity(parent, &part->worldPos, carried, &lin);
                Vu0::Q(lin) = Vu0::Sub(Vu0::Vec::Of(own->linear), Vu0::Vec::Of(lin)).q;
                Vu0::Q(ang) = Vu0::Sub(Vu0::Vec::Of(own->angular), Vu0::Vec::Of(carried->angular)).q;
                Vu0::Q(linLocal) = Vu0::RotateTransposed(parent->worldRot, Vu0::Vec::Of(lin)).q;
                Vu0::Q(angLocal) = Vu0::RotateTransposed(parent->worldRot, Vu0::Vec::Of(ang)).q;
                ConstrainColliderVector(part, &part->linearAnchor, &linLocal, &linLocal, NULL);
                ConstrainColliderVector(part, &part->angularAnchor, &angLocal, &angLocal, NULL);
                AddLimited(&part->pendingLinear, &linLocal, maxLinearSq, maxLinear);
                AddLimited(&part->pendingAngular, &angLocal, maxAngularSq, maxAngular);
            } else {
                AddLimited(&part->pendingLinear, &own->linear, maxLinearSq, maxLinear);
                AddLimited(&part->pendingAngular, &own->angular, maxAngularSq, maxAngular);
            }
        }
    }
    PopBackMemoryMark();
}

// Finds the x >= 0 with values + A x >= 0, one of the two 0 in each place, for a count by count matrix
// given with one row per unknown (what a unit of it adds to each place).
void SolveActiveSetSystem(s32 count, f32* matrix, f32* values, f32* out)
{
    ActiveSetSolver solver;
    s32 i;

    PushBackMemoryMark();
    InitActiveSetSolver(&solver, count);
    for (i = 0; i < count; i++) {
        ActiveSetItem* item = SolverItem(&solver, i);
        item->row = (f32*)AllocateBackMemory(count * sizeof(f32));
        CopyMemory(item->row, matrix + i * count, count * sizeof(f32));
        item->residual = values[i];
        AppendToList(&solver.pending, item);
    }
    solver.count = count;
    RunActiveSetSolver(&solver, 0, 0, NULL, NULL, NULL);
    for (i = 0; i < count; i++) {
        out[i] = SolverItem(&solver, i)->x;
    }
    PopBackMemoryMark();
}
