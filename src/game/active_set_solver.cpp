// SPDX-License-Identifier: CC0-1.0
// The active-set solver, 0x1533A8 to 0x1549C8 (its .rodata from 0x24A100, its .data from
// 0x261F30 to 0x261F70; no .bss of its own): DrawPlacedObjectParts, then InitActiveSetSolver to
// SolveActiveSetSystem, the bounded linear solve the contact code runs for its impulses. Its
// .rodata provably starts a file: the display-list writer's base vtable g_packetWriterVtable, which
// packet_writer.cpp's PacketWriter (its one virtual SkipDisplayListWriterSlot) brings, lies just before
// PivotActiveSet's jump table at 0x24A100, and a file's vtables follow all of its functions'
// literals and jump tables (a test unit built whole puts its vtable after the jump table of a
// function defined after the class's methods), so that vtable ends the previous file's .rodata.
// Its .data provably starts a file too: g_unitSquareToClipMatrix, the matrix
// DrawPlacedObjectParts hands MultiplyMatrices, which reads it with lqc2, is 16-aligned (Mat4A),
// and packet_writer.cpp's .data before it starts at 0x261F14, 4 mod 16 (the range it was cut from
// at 0x261CC8, 8 mod 16), so the matrix cannot lie inside it; the 8 zero bytes before it are the
// linker's padding. Its start in the code is a choice: any
// function start from 0x152E20 (after the vtable's method) to 0x1533A8 links to the same bytes,
// since the functions between read no .rodata or .data of either file, and DrawPlacedObjectParts,
// the matrix's one reader, belongs with it. The cut is at DrawPlacedObjectParts, the latest
// start the data allows (its caller QueuePlacedObjectDraw stays in texture_render_object.cpp); the
// solver's own functions begin at InitActiveSetSolver. The name is ours, after its role.
#include "common.h"
#include "asm_functions.h"
#include "chicken_hunt.h"
#include "asm_func.h"
#include "pooled_object.h"
#include "masked_collider.h"
#include "world.h"
#include "screen_element.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "list_iter.h"
#include "texture_render_object.h"
#include "step_sequence.h"
#include "animation.h"
#include "attachment.h"
#include "camera.h"
#include "signal_repeater.h"
#include "packet_writer.h"
#include "globals.h"
#include "game_progress.h"
#include "threshold_range.h"
#include "pad_record.h"
#include "active_set_solver.h"
#include "buffered_stream.h"
#include "texture_header.h"
#include "range_record.h"
#include "effect_spawner.h"
#include "effect_owner.h"
#include "effect.h"
#include "deferred_request.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "hit_request.h"
#include "switched_collider.h"
#include "vu0.h"
#include "fpu.h"
#include "functions/active_set_solver.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/placed_object_model.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/symmetric_solve.h"
#include "functions/vif_writer.h"

// What DrawPlacedObjectParts hands the part drawer (DrawModelPart) for each part: the object's
// transform, the object, its record at +0x22C, the part, and the view matrix.
struct PartDrawFrame {
    void* fn;
    u8 pad0[4];
    s32 kind;
    u8 pad1[0x10 - 0x0C];
    ScaledTransform copy;
    u8 pad2[0x70 - 0x60];
    TextureRenderObject* object;
    void* record;
    void* part;
    u8 pad3[0x80 - 0x7C];
    Quad16 matrix[4];     // 0x80: the view matrix the parts are drawn with
    Quad16 product[4];    // 0xC0: the clip matrix times the draw range's view projection
};

typedef void (*EndRowsFn)(Collider* body, s32 flags, void* contact, s32 end, ActiveSetItem* item, f32* rows);
typedef void (*EndFillFn)(Collider* body, s32 flags, s32 size, void* extra, f32* rows);

extern "C" void* FillMemory(void* p, s32 value, s32 size);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The size of one drawn part record (TextureRenderObject::drawParts) and of the zeroed head of the
// part draw frame, and the frame's kind word [inference: DrawPlacedObjectParts is its one writer].
#define PART_DRAW_RECORD_SIZE 0x70
#define PART_DRAW_FRAME_HEAD_SIZE 0x80
#define PART_DRAW_FRAME_KIND 3

// What cut a pivot step short (PivotActiveSet): nothing (a full step), an at-low or at-high item
// whose residual reached 0 (it rejoins the active list), or an active item whose value reached 0
// or its limit (it leaves for the at-low or at-high list).
enum ActiveSetStepStop {
    ACTIVE_SET_STOP_NONE = 0,
    ACTIVE_SET_STOP_LOW_RESIDUAL = 1,
    ACTIVE_SET_STOP_ACTIVE_AT_ZERO = 2,
    ACTIVE_SET_STOP_HIGH_RESIDUAL = 3,
    ACTIVE_SET_STOP_ACTIVE_AT_LIMIT = 4,
};

#define ACTIVE_SET_MAX_PIVOTS 10            // pivot rounds of one PivotActiveSet call
#define ACTIVE_SET_EPSILON 0.0001f          // changes and values smaller than this count as 0
#define ACTIVE_SET_ENTER_RESIDUAL (-0.01f)  // a pending item's residual must be below this to enter
#define FRICTION_MIN_SLIDE_SQ 0.01f         // squared sliding speed a contact needs to get friction
#define FRICTION_HANDLER_SLOT 0x108         // ColliderDescriptor::clampContactLimit (slot 62), whose handler can clamp a friction item
#define FRICTION_HANDLER_FLAG 0x10          // added to the flags the handler gets for a friction item
// The words of a body's descriptor BuildContactItemRows calls (word n at 4n): 58 is slot 54,
// ColliderDescriptor::computeImpulseResponse (ComputeColliderImpulseResponse: the rows of each
// part's change of velocity and spin for a unit x of the item at the body's end of its contact),
// 59 is slot 55, addParentVelocityToChildRows (AddParentVelocityToChildRows: each part's rows
// gain what its parent's motion carries along).
#define BODY_SLOT_CONTACT_ROWS 58
#define BODY_SLOT_PART_ROWS 59

// The solver's item number index.
static inline ActiveSetItem* SolverItem(ActiveSetSolver* self, s32 index)
{
    return (ActiveSetItem*)self->items + index;
}

// The file's .data: the view matrix DrawPlacedObjectParts multiplies the object's transform by.
Mat4A g_unitSquareToClipMatrix = { { { 2.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { -1.0f, -1.0f, 0.0f, 1.0f } } };

// Deferred draw callback of a placed object with a model (QueuePlacedObjectDraw queues it): sends
// the object's first DMA packet, uploads the view matrix (the unit-square-to-clip matrix times the
// object's draw range projection) to VU1 memory 4, draws each of its parts (DrawModelPart) and
// sends the second packet.
void DrawPlacedObjectParts(DeferredRequest* self)
{
    PartDrawFrame frame;
    TextureRenderObject* object = (TextureRenderObject*)self->arg;
    AddDmaRefTag((PacketWriter*)&g_vifPacketWriter, object->firstPacketQwc, object->firstPacket);
    FillMemory(&frame, 0, PART_DRAW_FRAME_HEAD_SIZE);
    frame.kind = PART_DRAW_FRAME_KIND;
    frame.fn = (void*)DrawModelPart;
    frame.copy = self->block;
    frame.object = object;
    frame.record = object->model;
    // The product goes straight into the frame.
    ((void (*)(Quad16*, Mat4A*, void*))MultiplyMatrices)(frame.product, &g_unitSquareToClipMatrix, &object->drawRange->viewProjection);
    frame.matrix[0] = frame.product[0];
    frame.matrix[1] = frame.product[1];
    frame.matrix[2] = frame.product[2];
    frame.matrix[3] = frame.product[3];
    BeginDmaTag((PacketWriter*)&g_vifPacketWriter);
    WriteVifBaseOffset((PacketWriter*)&g_vifPacketWriter, 0, 0);
    CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, (u32*)frame.matrix, 4);
    CloseDmaTag((PacketWriter*)&g_vifPacketWriter);
    for (s32 partIndex = 0; partIndex < object->drawPartCount; partIndex++) {
        frame.part = (u8*)object->drawParts + partIndex * PART_DRAW_RECORD_SIZE;
        DrawModelPart((PartDrawRequest*)&frame);
    }
    AddDmaRefTag((PacketWriter*)&g_vifPacketWriter, object->secondPacketQwc, object->secondPacket);
}

// Sets up the solver for count constraints: clears the record, allocates (from back memory) room
// for twice as many items, the item lists, and the square matrices and vectors the pivoting uses.
void InitActiveSetSolver(ActiveSetSolver* self, s32 count)
{
    FillMemory(self, 0, sizeof(ActiveSetSolver));
    s32 slots = count << 1;
    self->slots = slots;
    s32 itemBytes = sizeof(ActiveSetItem) * slots;
    self->items = (u8*)AllocateBackMemory(itemBytes);
    FillMemory(self->items, 0, itemBytes);
    SetListLinkOffset(&self->active, ACTIVE_SET_ITEM_LINK);
    SetListLinkOffset(&self->atLow, ACTIVE_SET_ITEM_LINK);
    SetListLinkOffset(&self->atHigh, ACTIVE_SET_ITEM_LINK);
    SetListLinkOffset(&self->pending, ACTIVE_SET_ITEM_LINK);
    s32 matrixBytes = (slots * slots) << 2;
    self->matrix = (f32*)AllocateBackMemory(matrixBytes);
    self->factor = (f32*)AllocateBackMemory(matrixBytes);
    self->rhs = (f32*)AllocateBackMemory(count << 3);
    self->solution = (f32*)AllocateBackMemory(count << 3);
}

// Empties the solver's lists, clears every item's value, residual and link, and puts all items back
// in the pending list.
void ResetActiveSetSolver(ActiveSetSolver* self)
{
    s32 i;
    self->activeCount = 0;
    ClearList(&self->active);
    ClearList(&self->atLow);
    ClearList(&self->atHigh);
    ClearList(&self->pending);
    for (i = 0; i < self->count; i++) {
        ActiveSetItem* item = SolverItem(self, i);
        item->x = item->residual = 0.0f;
        FillMemory(&item->next, 0, 8);
        AppendToList(&self->pending, item);
    }
}

// Adds an item to the solver: fills its column in every existing item's row (this item's axis
// dotted with that item's response at this item's contact) and puts it in the pending list.
void AddActiveSetItem(ActiveSetSolver* self, ActiveSetItem* item)
{
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* other = SolverItem(self, i);
        f32* row = other->row;
        if (row != 0) {
            Vu0::Vec dot = Vu0::Dot(Vu0::Vec::Of(item->axis), Vu0::Vec::Of(other->responses[item->contact->groupIndex]));
            Vu0::StoreX(((u32*)row)[self->count], dot.q);
        }
    }
    AppendToList(&self->pending, item);
    self->count++;
}

// Fills in what the solver needs of a constraint item the first time it is used (RunActiveSetSolver):
// for each body of its contact the rows of that body's parts' response to a unit x of the item
// (the descriptor words BODY_SLOT_CONTACT_ROWS and BODY_SLOT_PART_ROWS), then its responses: for
// each contact of the group, the change of that contact's relative velocity (end 0's less end
// 1's) a unit x gives; and its row: each item j's axis dotted with the response at j's contact.
// So row_i[j] = A[j][i], the change of item j's residual per unit x_i, the matrix of the linear
// complementarity problem the solver works on (residual + A x >= 0 against x >= 0, one of the
// two zero; x <= limit for a bounded item).
void BuildContactItemRows(ActiveSetSolver* self, s32 flags, ActiveSetItem* item, s32 contactCount, BodyContact** contacts, s32* sizes, void** lists)
{
    BodyContact* contact = item->contact;
    for (s32 i = 0; i < 2; i++) {
        Collider* body = contact->end[i].body;
        if (body != 0 && body->solverIndex >= 0) {
            s32 group = body->solverIndex;
            f32* rows = (f32*)AllocateZeroedBackMemory(sizes[group] << 5);
            item->rows[i] = rows;
            ((EndRowsFn*)body->desc)[BODY_SLOT_CONTACT_ROWS](body, flags, contact, i, item, rows);
            ((EndFillFn*)body->desc)[BODY_SLOT_PART_ROWS](body, flags, sizes[group], lists[group], rows);
        }
    }
    Vec4* responses = (Vec4*)AllocateBackMemory(contactCount << 4);
    item->responses = (u8(*)[16])responses;
    Vec4 endVelocity[2];
    for (s32 i = 0; i < contactCount; i++, responses++) {
        ContactEnd* ends = contacts[i]->end;
        for (s32 endIndex = 0; endIndex < 2; endIndex++) {
            Collider* body = ends[endIndex].body;
            if (body == 0 || body->solverIndex < 0) {
                Vu0::Q(endVelocity[endIndex]) = Vu0::Zero();
            } else if (body == contact->end[0].body) {
                Collider* part = ends[endIndex].part;
                ComputeColliderPointVelocity(part, &ends[endIndex].point, (ImpulseRow*)((u8*)item->rows[0] + (part->index << 5)), &endVelocity[endIndex]);
            } else if (body == contact->end[1].body) {
                Collider* part = ends[endIndex].part;
                ComputeColliderPointVelocity(part, &ends[endIndex].point, (ImpulseRow*)((u8*)item->rows[1] + (part->index << 5)), &endVelocity[endIndex]);
            } else {
                Vu0::Q(endVelocity[endIndex]) = Vu0::Zero();
            }
        }
        Vu0::Q(*responses) = Vu0::Sub(Vu0::Vec::Of(endVelocity[0]), Vu0::Vec::Of(endVelocity[1])).q;
    }
    f32* row = (f32*)AllocateBackMemory(self->slots << 2);
    item->row = row;
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* other = SolverItem(self, i);
        *(u32*)row++ = Vu0::ToBits(Vu0::Dot(Vu0::Vec::Of(other->axis), Vu0::Vec::Of(((Vec4*)item->responses)[other->contact->groupIndex])).q);
    }
}

// Brings item entering (if any) onto the active list, then up to ACTIVE_SET_MAX_PIVOTS times solves
// the active items' system and steps along the solution by the longest step (at most 1) before an
// item hits a bound: an active item that does moves to the at-low or at-high list, one at a bound
// whose residual turns the wrong way becomes active. Stops on a full step or when entering is
// dropped. Called by RunActiveSetSolver.
void PivotActiveSet(ActiveSetSolver* self, ActiveSetItem* entering)
{
    s32 iter;
    ActiveSetItem* rowItem;
    ActiveSetItem* columnItem;
    f32* solved;
    s32 i;
    if (entering) {
        RemoveFromList(&self->pending, entering);
        AppendToList(&self->active, entering);
        self->activeCount++;
    }
    iter = 0;
    do {
        // Gather the active items' coupling matrix and factor it
        {
            f32* out = self->matrix;
            for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
                for (columnItem = (ActiveSetItem*)self->active.head; columnItem; columnItem = columnItem->next) {
                    *out = rowItem->row[columnItem - (ActiveSetItem*)self->items];
                    out++;
                }
            }
        }
        FactorSymmetricMatrix(self->activeCount, self->matrix, self->factor);
        // Solve for the change of each active item's value that brings its residual to 0
        {
            f32* out = self->rhs;
            for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
                *out = -rowItem->residual;
                out++;
            }
        }
        SolveFactoredSystem(self->activeCount, self->factor, self->rhs, self->solution);
        // Each item's residual rate along that change
        for (i = 0; i < self->count; i++) {
            f32 sum = 0.0f;
            solved = self->solution;
            for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
                sum += *solved * rowItem->row[i];
                solved++;
            }
            ((ActiveSetItem*)self->items)[i].rate = sum;
        }

        // The longest step (at most 1) before an active item's value reaches 0 or its limit, or
        // the residual of an item resting at a bound reaches 0
        ActiveSetItem* best = 0;
        f32 bestStep = 1.0f;
        s32 stop = ACTIVE_SET_STOP_NONE;
        solved = self->solution;
        for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
            f32 change = *solved;
            solved++;
            if (rowItem->kind != ACTIVE_SET_KIND_EQUALITY) {
                if (ACTIVE_SET_EPSILON < change) {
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
            if (!(-ACTIVE_SET_EPSILON < change)) {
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
        {
            solved = self->solution;
            for (rowItem = (ActiveSetItem*)self->active.head; rowItem; rowItem = rowItem->next) {
                rowItem->x += bestStep * *solved;
                solved++;
            }
        }
        // Move the item that cut the step short between the lists; a full step ends the pivot
        switch (stop) {
        case ACTIVE_SET_STOP_NONE:
            return;
        case ACTIVE_SET_STOP_ACTIVE_AT_ZERO:
            self->activeCount--;
            RemoveFromList(&self->active, best);
            AppendToList(&self->atLow, best);
            if (best == entering) return;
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
            if (best == entering) return;
            break;
        case ACTIVE_SET_STOP_HIGH_RESIDUAL:
            self->activeCount++;
            RemoveFromList(&self->atHigh, best);
            AppendToList(&self->active, best);
            break;
        }
        iter++;
    } while (iter < ACTIVE_SET_MAX_PIVOTS);
}

// Solves the constraint items for non-negative (or bounded) values: first activates all the
// equality items and solves, then repeatedly picks the pending item whose residual is most
// negative (below ACTIVE_SET_ENTER_RESIDUAL) and pivots it in, until none is left. Called by
// AddFrictionItemsAndSolve and SolveActiveSetSystem.
void RunActiveSetSolver(ActiveSetSolver* self, s32 flags, s32 contactCount, BodyContact** contacts, s32* sizes, void** lists)
{
    // Activate every equality item and solve for them, walking the pending list with a list frame
    // (list_iter.h) since the walk unlinks items
    WordListFrame walk;
    ListFrame unusedFrame;
    s32 pending = (s32)&self->pending;
    walk.link = pending;
    walk.list = pending;
    s32 outerFrame = (s32)g_activeListFrames;
    s32 linkOffset = ((ObjectList*)pending)->offset;
    g_activeListFrames = (ListFrame*)&walk;
    walk.prev = outerFrame;
    s32 head = *(s32*)pending;
    walk.offset = linkOffset;
    walk.link = head + linkOffset;
    ActiveSetItem* node = (ActiveSetItem*)head;
    while (node != 0) {
        if (node->kind == ACTIVE_SET_KIND_EQUALITY) {
            if (node->row == 0) {
                BuildContactItemRows(self, flags, node, contactCount, contacts, sizes, lists);
            }
            RemoveFromList(&self->pending, node);
            AppendToList(&self->active, node);
            self->activeCount++;
        }
        ActiveSetItem* next = *(ActiveSetItem**)walk.link;
        walk.link = (s32)next + walk.offset;
        node = next;
    }
    PivotActiveSet(self, 0);
    g_activeListFrames = (ListFrame*)walk.prev;
    // Then pivot in the pending item with the most negative residual until none is low enough
    for (;;) {
        f32 lowest = ACTIVE_SET_ENTER_RESIDUAL;
        ActiveSetItem* entering = 0;
        for (ActiveSetItem* item = (ActiveSetItem*)self->pending.head; item != 0; item = item->next) {
            if (item->residual < lowest) {
                lowest = item->residual;
                entering = item;
            }
        }
        if (!entering) break;
        if (entering->row == 0) {
            BuildContactItemRows(self, flags, entering, contactCount, contacts, sizes, lists);
        }
        PivotActiveSet(self, entering);
    }
}

// Runs the solver, then adds friction: for the contact with the largest sliding speed along its
// surface (above a small threshold) it adds a bounded friction item (limit = the normal force
// times the friction) paired with the normal item, lets the handlers see it, and solves again;
// repeats until no contact slides.
void AddFrictionItemsAndSolve(ActiveSetSolver* self, s32 flags, s32 contactCount, BodyContact** contacts, s32* sizes, void** lists, f32 dt)
{
    Vec4 best;
    for (;;) {
        RunActiveSetSolver(self, flags, contactCount, contacts, sizes, lists);
        // Find the pushing contact whose relative velocity, after the solved impulses, slides
        // fastest along its surface
        s32 bestIndex = -1;
        Vu0::Q(best) = Vu0::Zero();
        f32 bestSlideSq = FRICTION_MIN_SLIDE_SQ;
        BodyContact* bestContact = 0;
        for (s32 i = 0; i < contactCount; i++) {
            ActiveSetItem* item = SolverItem(self, i);
            if (item->twin != 0) {
                continue;
            }
            if (item->x < ACTIVE_SET_EPSILON) {
                continue;
            }
            if (item->kind == ACTIVE_SET_KIND_EQUALITY) {
                continue;
            }
            BodyContact* contact = contacts[i];
            if (contact->friction < ACTIVE_SET_EPSILON) {
                continue;
            }
            // The contact's relative velocity plus every solved item's effect on it
            Vec4 velocity;
            Vu0::Q(velocity) = Vu0::Q(contact->relativeVelocity);
            for (s32 otherIndex = 0; otherIndex < self->count; otherIndex++) {
                ActiveSetItem* other = SolverItem(self, otherIndex);
                if (other->x != 0.0f) {
                    Vu0::Q(velocity) = Vu0::MulAddX(Vu0::Q(velocity), Vu0::Q(((Vec4*)other->responses)[i]), Vu0::Scalar(other->x));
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
        if (bestContact == 0) {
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
        // Each end's part may clamp the item through its handler for the friction slot
        for (s32 endIndex = 0; endIndex < 2; endIndex++) {
            Collider* handler = FindHandlerForSlot(end[endIndex].part, FRICTION_HANDLER_SLOT);
            if (handler != 0) {
                ColliderContactItemFn clamp = handler->desc03()->clampContactLimit;
                if (clamp != 0) {
                    clamp(handler, flags | FRICTION_HANDLER_FLAG, frictionItem, endIndex, dt);
                }
            }
        }
        AddActiveSetItem(self, frictionItem);
    }
}

// A part's share of the solved impulses: a linear and an angular one.
struct PartImpulse {
    Vec4 lin;              // 0x00
    Vec4 ang;              // 0x10
};

// acc += v, with v cut to length `limit` when it is longer (limitSq is limit squared).
static inline void AddLimited(Vec4* acc, Vec4* v, f32 limitSq, f32 limit)
{
    f32 lengthSq = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*v), Vu0::Vec::Of(*v)));
    if (limitSq < lengthSq) {
        Vu0::Vec sum = Vu0::Vec::Of(*acc);
        Vu0::Vec scale = Vu0::Vec::Scalar(limit / Fpu::Sqrt(lengthSq));
        Vu0::Q(*acc) = Vu0::MulAddX(sum, Vu0::Vec::Of(*v), scale).q;
    } else {
        Vu0::Q(*acc) = Vu0::Add(Vu0::Vec::Of(*acc), Vu0::Vec::Of(*v)).q;
    }
}

// The solver's impulses handed out: each solved item adds its rows, weighted by its x, to the
// parts of the bodies at its contact's two ends (groupCount groups of parts, counts[g] in group
// g); each part then takes its own impulse, relative to its parent's motion at its position and in
// the parent's frame when it has one, constrained and cut to maxLin and maxAng.
void ApplySolvedImpulsesToParts(ActiveSetSolver* self, s32 groupCount, s32* counts, Collider*** lists, f32 maxLin, f32 maxAng)
{
    PartImpulse** groupImpulses;
    f32 maxLinSq;
    f32 maxAngSq;
    s32 group;

    // An impulse accumulator for each part of each group
    PushBackMemoryMark();
    groupImpulses = (PartImpulse**)AllocateBackMemory(groupCount * sizeof(PartImpulse*));
    for (group = 0; group < groupCount; group++) {
        groupImpulses[group] = (PartImpulse*)AllocateZeroedBackMemory(counts[group] * sizeof(PartImpulse));
    }
    maxLinSq = maxLin * maxLin;
    maxAngSq = maxAng * maxAng;
    // Each solved item adds its rows, weighted by its value, to the parts at both ends of its
    // contact
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* item = SolverItem(self, i);
        s32 endIndex;
        if (item->x == 0.0f) {
            continue;
        }
        for (endIndex = 0; endIndex < 2; endIndex++) {
            Collider* body = item->contact->end[endIndex].body;
            s32 part;
            if (body == 0) {
                continue;
            }
            s32 bodyGroup = body->solverIndex;
            if (bodyGroup < 0) {
                continue;
            }
            Vec4* row = (Vec4*)item->rows[endIndex];
            PartImpulse* impulses = groupImpulses[bodyGroup];
            for (part = 0; part < counts[bodyGroup]; part++) {
                u128 lin = Vu0::Q(impulses[part].lin);
                Vu0::Q(impulses[part].lin) = Vu0::MulAddX(lin, Vu0::Q(row[2 * part]), Vu0::ScalarAt(item->x));
                u128 ang = Vu0::Q(impulses[part].ang);
                Vu0::Q(impulses[part].ang) = Vu0::MulAddX(ang, Vu0::Q(row[2 * part + 1]), Vu0::ScalarAt(item->x));
            }
        }
    }
    // Each part takes its impulse, relative to its parent's in the parent's frame, constrained by
    // its anchors and limited in length
    for (group = 0; group < groupCount; group++) {
        s32 count = counts[group];
        PartImpulse* impulses = groupImpulses[group];
        Collider** list = lists[group];
        for (s32 i = 0; i < count; i++) {
            Collider* body = list[i];
            PartImpulse* own = &impulses[body->index];
            Collider* parent = (Collider*)body->parent;
            if (parent != 0) {
                PartImpulse* up = &impulses[parent->index];
                Vec4 lin;
                Vec4 ang;
                Vec4 linLocal;
                Vec4 angLocal;
                ComputeColliderPointVelocity(parent, &body->worldPos, (ImpulseRow*)up, &lin);
                Vu0::Q(lin) = Vu0::Sub(Vu0::Vec::Of(own->lin), Vu0::Vec::Of(lin)).q;
                Vu0::Q(ang) = Vu0::Sub(Vu0::Vec::Of(own->ang), Vu0::Vec::Of(up->ang)).q;
                Vu0::Q(linLocal) = Vu0::RotateTransposed(parent->worldRot, Vu0::Vec::Of(lin)).q;
                Vu0::Q(angLocal) = Vu0::RotateTransposed(parent->worldRot, Vu0::Vec::Of(ang)).q;
                ConstrainColliderVector(body, &body->linearAnchor, &linLocal, &linLocal, 0);
                ConstrainColliderVector(body, &body->angularAnchor, &angLocal, &angLocal, 0);
                AddLimited(&body->pendingLinear, &linLocal, maxLinSq, maxLin);
                AddLimited(&body->pendingAngular, &angLocal, maxAngSq, maxAng);
            } else {
                AddLimited(&body->pendingLinear, &own->lin, maxLinSq, maxLin);
                AddLimited(&body->pendingAngular, &own->ang, maxAngSq, maxAng);
            }
        }
    }
    PopBackMemoryMark();
}

// Solves a count by count linear system (matrix row by row, values the right-hand side) with the
// active-set solver, for callers that are not contacts; the solution is written to out.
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
    RunActiveSetSolver(&solver, 0, 0, 0, 0, 0);
    for (i = 0; i < count; i++)
        out[i] = SolverItem(&solver, i)->x;
    PopBackMemoryMark();
}
