// SPDX-License-Identifier: CC0-1.0
// The active-set solver, 0x1533A8 to 0x1549C8 (its .rodata from 0x24A100, its .data from
// 0x261F30 to 0x261F70; no .bss of its own): DrawPlacedObjectParts, then InitActiveSetSolver to
// SolveActiveSetSystem, the bounded linear solve the contact code runs for its impulses. Its
// .rodata provably starts a file: the display-list writer's base vtable g_packetWriterVtable, which
// pooled_object.cpp's PacketWriter (its one virtual SkipDisplayListWriterSlot) brings, lies just before
// PivotActiveSet's jump table at 0x24A100, and GCC 2.95 writes a file's vtables after all of its
// functions' literals and jump tables (a test unit built whole puts its vtable after the jump
// table of a function defined after the class's methods), so that vtable ends the previous
// file's .rodata. Its .data provably starts a file too: g_unitSquareToClipMatrix, the matrix
// DrawPlacedObjectParts hands MultiplyMatrices, which reads it with lqc2, is 16-aligned (Mat4A),
// and pooled_object.cpp's .data starts at 0x261CC8, 8 mod 16, so the matrix cannot lie inside
// it; the 8 zero bytes before it are the linker's padding. Its start in the code is a choice: any
// function start from 0x152E20 (after the vtable's method) to 0x1533A8 links to the same bytes,
// since the functions between read no .rodata or .data of either file, and DrawPlacedObjectParts,
// the matrix's one reader, belongs with it. The cut is at DrawPlacedObjectParts, the latest
// start the data allows (its caller QueuePlacedObjectDraw stays in pooled_object.cpp); the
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
#include "flagged_object.h"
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
#include "functions/pooled_object.h"
#include "functions/symmetric_solve.h"
#include "functions/warp_menu.h"

// What DrawPlacedObjectParts hands the part drawer (DrawModelPart) for each part: the object's
// transform, the object, its record at +0x22C, the part, and the view matrix.
struct PartDrawFrame {
    void* fn;
    u8 pad0[4];
    s32 kind;
    u8 pad1[0x10 - 0x0C];
    DrawTransform copy;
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

// The file's .data: the view matrix DrawPlacedObjectParts multiplies the object's transform by.
Mat4A g_unitSquareToClipMatrix = { { { 2.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { -1.0f, -1.0f, 0.0f, 1.0f } } };

// Deferred draw callback of a placed object with a model: sends the object's first DMA packet,
// builds the transform of the view (clip matrix times the object's draw range matrix), draws each
// of its 0x70-byte parts (DrawModelPart) and sends the second packet.
void DrawPlacedObjectParts(DeferredRequest* self)
{
    PartDrawFrame frame;
    s32 i;
    u8* base = (u8*)&g_vifPacketWriter;
    TextureRenderObject* object = (TextureRenderObject*)self->arg;
    AddDmaRefTag((PacketWriter*)base, object->firstPacketQwc, object->firstPacket);
    FillMemory(&frame, 0, 0x80);
    frame.kind = 3;
    frame.fn = (void*)DrawModelPart;
    frame.copy = self->block;
    frame.object = object;
    frame.record = object->model;
    i = 0;
    // retail's call passes the frame's own rows as the result's place, which an assignment of the
    // returned matrix does not
    ((void (*)(Quad16*, Mat4A*, void*))MultiplyMatrices)(frame.product, &g_unitSquareToClipMatrix, &((RangeRecord*)object->drawRange)->viewProjection);
    frame.matrix[0] = frame.product[0];
    frame.matrix[1] = frame.product[1];
    frame.matrix[2] = frame.product[2];
    frame.matrix[3] = frame.product[3];
    BeginDmaTag((PacketWriter*)&g_vifPacketWriter);
    WriteVifBaseOffset((PacketWriter*)&g_vifPacketWriter, 0, 0);
    CopyWordsToWriter(&g_vifPacketWriter, 0xC, 4, (u32*)frame.matrix, 4);
    CloseDmaTag((PacketWriter*)&g_vifPacketWriter);
    if (object->drawPartCount > 0) {
        s32 off = 0;
        do {
            i++;
            // address arithmetic over a variable index
            frame.part = (u8*)object->drawParts + off;
            DrawModelPart((PartDrawRequest*)&frame);
            off += 0x70;
        } while (i < object->drawPartCount);
    }
    AddDmaRefTag((PacketWriter*)&g_vifPacketWriter, object->secondPacketQwc, object->secondPacket);
}

// A ListFrame (list_iter.h) as RunActiveSetSolver builds it, word by word.
struct ListFrameWords {
    s32 list;
    s32 cursor;
    s32 link;
    s32 prev;
};

// Sets up the solver for count constraints: clears the record, allocates (from back memory) room
// for twice as many items of 0x60 bytes, the item lists linked at +0x4C, and the square matrices
// and vectors the pivoting uses.
void InitActiveSetSolver(ActiveSetSolver* self, s32 count)
{
    (void)FillMemory(self, 0, 0x50);
    s32 n = count << 1;
    self->slots = n;
    s32 size = 0x60 * n;
    self->items = (u8*)AllocateBackMemory(size);
    (void)FillMemory(self->items, 0, size);
    SetListLinkOffset(&self->active, 0x4C);
    SetListLinkOffset(&self->atLow, 0x4C);
    SetListLinkOffset(&self->atHigh, 0x4C);
    SetListLinkOffset(&self->pending, 0x4C);
    s32 sq = (n * n) << 2;
    self->matrix = (f32*)AllocateBackMemory(sq);
    self->factor = (f32*)AllocateBackMemory(sq);
    self->rhs = (f32*)AllocateBackMemory(count << 3);
    self->solution = (f32*)AllocateBackMemory(count << 3);
}

// Empties the solver's lists, clears every item and puts all items back in the pending list.
void ResetActiveSetSolver(ActiveSetSolver* self)
{
    s32 i;
    self->activeCount = 0;
    ClearList(&self->active);
    ClearList(&self->atLow);
    ClearList(&self->atHigh);
    ClearList(&self->pending);
    for (i = 0; i < self->count; i++) {
        ActiveSetItem* item = (ActiveSetItem*)(self->items + i * 0x60);
        item->x = item->val = 0.0f;
        (void)FillMemory(&item->next, 0, 8);
        AppendToList(&self->pending, item);
    }
}

// Adds an item to the solver: fills its column in every existing item's row with the dot product of
// their axes and puts it in the pending list.
void AddActiveSetItem(ActiveSetSolver* self, ActiveSetItem* item)
{
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* other = (ActiveSetItem*)(self->items + i * 0x60);
        f32* row = other->row;
        if (row != 0) {
            Vu0::Vec dot = Vu0::Dot(Vu0::Vec::Of(item->axis), Vu0::Vec::Of(other->axes[((BodyContact*)item->owner)->axesIndex]));
            Vu0::StoreX(((u32*)row)[self->count], dot.q);
        }
    }
    AppendToList(&self->pending, item);
    self->count++;
}

// Fills in what the solver needs of a constraint item the first time it is used: for each body of
// its contact the rows of that body's response to a unit impulse (the bodies' slots 58 and 59),
// then the axes (relative point velocity of the bodies at each other constraint's contact) and
// its own row of dot products against every item's axis.
void BuildContactItemRows(ActiveSetSolver* self, s32 flags, ActiveSetItem* item, s32 contactCount, BodyContact** contacts, s32* sizes, void** lists)
{
    BodyContact* contact = (BodyContact*)item->owner;
    for (s32 i = 0; i < 2; i++) {
        Collider* body = contact->end[i].body;
        if (body != 0 && body->solverIndex >= 0) {
            s32 idx = body->solverIndex;
            f32* rows = (f32*)AllocateZeroedBackMemory(sizes[idx] << 5);
            item->rows[i] = rows;
            ((EndRowsFn*)body->desc)[58](body, flags, contact, i, item, rows);
            ((EndFillFn*)body->desc)[59](body, flags, sizes[idx], lists[idx], rows);
        }
    }
    Vec4* axes = (Vec4*)AllocateBackMemory(contactCount << 4);
    item->axes = (u8(*)[16])axes;
    Vec4 out[2];
    for (s32 i = 0; i < contactCount; i++, axes++) {
        ContactEnd03* ends = contacts[i]->end;
        for (s32 j = 0; j < 2; j++) {
            Collider* body = ends[j].body;
            if (body == 0 || body->solverIndex < 0) {
                Vu0::Q(out[j]) = Vu0::Zero();
            } else if (body == contact->end[0].body) {
                Collider* part = ends[j].part;
                // address arithmetic over a variable index
                ComputeColliderPointVelocity(part, &ends[j].point, (ImpulseRow*)((u8*)item->rows[0] + (part->index << 5)), &out[j]);
            } else if (body == contact->end[1].body) {
                Collider* part = ends[j].part;
                // address arithmetic over a variable index
                ComputeColliderPointVelocity(part, &ends[j].point, (ImpulseRow*)((u8*)item->rows[1] + (part->index << 5)), &out[j]);
            } else {
                Vu0::Q(out[j]) = Vu0::Zero();
            }
        }
        Vu0::Q(*axes) = Vu0::Sub(Vu0::Vec::Of(out[0]), Vu0::Vec::Of(out[1])).q;
    }
    f32* row = (f32*)AllocateBackMemory(self->slots << 2);
    item->row = row;
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* other = (ActiveSetItem*)(self->items + i * 0x60);
        *(u32*)row++ = Vu0::ToBits(Vu0::Dot(Vu0::Vec::Of(other->axis), Vu0::Vec::Of(((Vec4*)item->axes)[((BodyContact*)other->owner)->axesIndex])).q);
    }
}

// Brings item entering (if any) onto the active list, then up to 10 times solves the active items'
// system and steps along the solution by the longest step (at most 1) before an item hits a
// bound: an active item that does moves to the at-low or at-high list, one at a bound whose
// residual turns the wrong way becomes active. Stops on a full step or when entering is dropped.
void PivotActiveSet(ActiveSetSolver* self, ActiveSetItem* entering)
{
    s32 iter;
    ActiveSetItem* p;
    ActiveSetItem* q;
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
            for (p = (ActiveSetItem*)self->active.head; p; p = p->next) {
                for (q = (ActiveSetItem*)self->active.head; q; q = q->next) {
                    *out = p->row[q - (ActiveSetItem*)self->items];
                    out++;
                }
            }
        }
        FactorSymmetricMatrix(self->activeCount, self->matrix, self->factor);
        // Solve for the change of each active item's value that brings its residual to 0
        {
            f32* out = self->rhs;
            for (p = (ActiveSetItem*)self->active.head; p; p = p->next) {
                *out = -p->val;
                out++;
            }
        }
        SolveFactoredSystem(self->activeCount, self->factor, self->rhs, self->solution);
        // Each item's residual rate along that change
        for (i = 0; i < self->count; i++) {
            f32 sum = 0.0f;
            solved = self->solution;
            for (p = (ActiveSetItem*)self->active.head; p; p = p->next) {
                sum += *solved * p->row[i];
                solved++;
            }
            ((ActiveSetItem*)self->items)[i].rate = sum;
        }

        // The longest step (at most 1) before an active item reaches 0 (code 2) or its limit
        // (code 4), or the residual of an item resting at a bound reaches 0 (codes 1 and 3)
        ActiveSetItem* best = 0;
        f32 bestT = 1.0f;
        s32 code = 0;
        solved = self->solution;
        for (p = (ActiveSetItem*)self->active.head; p; p = p->next) {
            f32 change = *solved;
            solved++;
            if (p->kind != 2) {
                if (0.0001f < change) {
                    if (p->bounded != 0) {
                        f32 t = (p->limit - p->x) / change;
                        if (t < bestT) {
                            bestT = t;
                            best = p;
                            code = 4;
                        }
                    }
                } else if (change < -0.0001f) {
                    f32 t = -p->x / change;
                    if (t < bestT) {
                        bestT = t;
                        best = p;
                        code = 2;
                    }
                }
            }
        }
        for (ActiveSetItem* n = (ActiveSetItem*)self->atLow.head; n; n = n->next) {
            f32 change = n->rate;
            if (!(-0.0001f < change)) {
                f32 t = -n->val / change;
                if (t < bestT) {
                    bestT = t;
                    best = n;
                    code = 1;
                }
            }
        }
        for (ActiveSetItem* n = (ActiveSetItem*)self->atHigh.head; n; n = n->next) {
            f32 change = n->rate;
            if (!(change < 0.0001f)) {
                f32 t = -n->val / change;
                if (t < bestT) {
                    bestT = t;
                    best = n;
                    code = 3;
                }
            }
        }
        // Take the step
        for (i = 0; i < self->count; i++) {
            ActiveSetItem* item = (ActiveSetItem*)self->items + i;
            item->val += bestT * item->rate;
        }
        {
            solved = self->solution;
            for (p = (ActiveSetItem*)self->active.head; p; p = p->next) {
                p->x += bestT * *solved;
                solved++;
            }
        }
        // Move the item that cut the step short between the lists; a full step ends the pivot
        switch (code) {
        case 0:
            return;
        case 2:
            self->activeCount--;
            RemoveFromList(&self->active, best);
            AppendToList(&self->atLow, best);
            if (best == entering) return;
            break;
        case 1:
            self->activeCount++;
            RemoveFromList(&self->atLow, best);
            AppendToList(&self->active, best);
            break;
        case 4:
            self->activeCount--;
            RemoveFromList(&self->active, best);
            AppendToList(&self->atHigh, best);
            if (best == entering) return;
            break;
        case 3:
            self->activeCount++;
            RemoveFromList(&self->atHigh, best);
            AppendToList(&self->active, best);
            break;
        }
        iter++;
    } while (iter < 10);
}

// Solves the constraint items for non-negative (or bounded) values: first activates all the
// equality items (kind 2) and solves, then repeatedly picks the pending item whose residual is
// most negative (below -0.01) and pivots it in, until none is left.
void RunActiveSetSolver(ActiveSetSolver* self, s32 flags, s32 contactCount, BodyContact** contacts, s32* sizes, void** lists)
{
    // Activate every equality item (kind 2) and solve for them
    ListFrameWords fr;
    ListFrame frame;
    s32 pending = (s32)&self->pending;
    fr.cursor = pending;
    fr.list = pending;
    s32 old = (s32)g_activeListFrames;
    s32 link = ((ObjectList*)pending)->offset;
    g_activeListFrames = (ListFrame*)&fr;
    fr.prev = old;
    s32 head = *(s32*)pending;
    fr.link = link;
    fr.cursor = head + link;
    ActiveSetItem* node = (ActiveSetItem*)head;
    while (node != 0) {
        if (node->kind == 2) {
            if (node->row == 0) {
                BuildContactItemRows(self, flags, node, contactCount, contacts, sizes, lists);
            }
            RemoveFromList(&self->pending, node);
            AppendToList(&self->active, node);
            self->activeCount++;
        }
        ActiveSetItem* next = *(ActiveSetItem**)fr.cursor;
        s32 lk = fr.link;
        fr.cursor = (s32)next + lk;
        node = next;
    }
    PivotActiveSet(self, (ActiveSetItem*)0);
    g_activeListFrames = (ListFrame*)fr.prev;
    // Then pivot in the pending item with the most negative residual until none is below -0.01
    for (;;) {
        f32 best = -0.01f;
        ActiveSetItem* sel = 0;
        for (ActiveSetItem* item = (ActiveSetItem*)self->pending.head; item != 0; item = item->next) {
            if (item->val < best) {
                best = item->val;
                sel = item;
            }
        }
        if (!sel) break;
        if (sel->row == 0) {
            BuildContactItemRows(self, flags, sel, contactCount, contacts, sizes, lists);
        }
        PivotActiveSet(self, (ActiveSetItem*)sel);
    }
}

// Runs the solver, then adds friction: for the contact with the largest sliding speed along its
// surface (above a small threshold) it adds a bounded friction item (limit = the normal force
// times the friction) paired with the normal item, lets the handlers see it, and solves again;
// repeats until no contact slides.
void AddFrictionItemsAndSolve(ActiveSetSolver* self, s32 flags, s32 contactCount, BodyContact** contacts, s32* sizes, void** lists, f32 dt)
{
    u128 zero = Vu0::Zero();
    Vec4 best;
    for (;;) {
        RunActiveSetSolver(self, flags, contactCount, contacts, sizes, lists);
        // Find the pushing contact whose relative velocity, after the solved impulses, slides
        // fastest along its surface
        s32 bestIndex = -1;
        Vu0::Q(best) = zero;
        f32 top = 0.01f;
        BodyContact* bestContact = 0;
        for (s32 i = 0; i < contactCount; i++) {
            ActiveSetItem* item = (ActiveSetItem*)(self->items + i * 0x60);
            if (item->twin != 0) {
                continue;
            }
            if (item->x < 0.0001f) {
                continue;
            }
            if (item->kind == 2) {
                continue;
            }
            BodyContact* contact = contacts[i];
            if (contact->friction < 0.0001f) {
                continue;
            }
            Vec4 acc;
            Vu0::Q(acc) = Vu0::Q(contact->relativeVelocity);
            for (s32 k = 0; k < self->count; k++) {
                ActiveSetItem* other = (ActiveSetItem*)(self->items + k * 0x60);
                if (other->x != 0.0f) {
                    Vu0::Q(acc) = Vu0::MulAddX(Vu0::Q(acc), Vu0::Q(((Vec4*)other->axes)[i]), Vu0::Scalar(other->x));
                }
            }
            u128 v = Vu0::Q(acc);
            u128 normal = Vu0::Q(contact->normal);
            u128 tangent = Vu0::Sub(v, Vu0::MulX(normal, Vu0::Dot(v, normal)));
            u128 len2 = Vu0::Dot(tangent, tangent);
            Vu0::Q(acc) = tangent;
            f32 len = Vu0::ToFloat(len2);
            if (top < len) {
                Vu0::Q(best) = tangent;
                top = len;
                bestIndex = i;
                bestContact = contact;
            }
        }
        if (bestContact == 0) {
            return;
        }
        // Add a friction item against that sliding, bounded by the normal force times the
        // friction, paired with the contact's normal item
        ActiveSetItem* frictionItem = (ActiveSetItem*)(self->items + self->count * 0x60);
        ActiveSetItem* twin = (ActiveSetItem*)(self->items + bestIndex * 0x60);
        frictionItem->twin = twin;
        twin->twin = frictionItem;
        f32 mag = -Fpu::Sqrt(top);
        frictionItem->owner = bestContact;
        ContactEnd03* end = bestContact->end;
        frictionItem->val = mag;
        Vu0::Q(frictionItem->axis) = Vu0::MulX(Vu0::Q(best), Vu0::Scalar(1.0f / mag));
        frictionItem->kind = 1;
        frictionItem->bounded = 1;
        frictionItem->limit = frictionItem->twin->x * bestContact->friction;
        // Each end's part may adjust the item through its handler for slot 0x108
        for (s32 j = 0; j < 2; j++) {
            Collider* handler = FindHandlerForSlot(end[j].part, 0x108);
            if (handler != 0) {
                ColliderContactItemFn fn = handler->desc03()->clampContactLimit;
                if (fn != 0) {
                    fn(handler, flags | 0x10, frictionItem, j, dt);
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
// parts of the bodies at its contact's two ends (n groups of parts, counts[j] in group j); each
// part then takes its own impulse, relative to its parent's motion at its position and in the
// parent's frame when it has one, constrained and cut to maxLin and maxAng.
void ApplySolvedImpulsesToParts(ActiveSetSolver* self, s32 n, s32* counts, Collider*** lists, f32 maxLin, f32 maxAng)
{
    PartImpulse** bufs;
    f32 maxLinSq;
    f32 maxAngSq;
    s32 j;

    // An impulse accumulator for each part of each group
    PushBackMemoryMark();
    bufs = (PartImpulse**)AllocateBackMemory(n * 4);
    for (j = 0; j < n; j++) {
        bufs[j] = (PartImpulse*)AllocateZeroedBackMemory(counts[j] << 5);
    }
    maxLinSq = maxLin * maxLin;
    maxAngSq = maxAng * maxAng;
    // Each solved item adds its rows, weighted by its value, to the parts at both ends of its
    // contact
    for (s32 i = 0; i < self->count; i++) {
        ActiveSetItem* it = (ActiveSetItem*)(self->items + i * 0x60);
        s32 k;
        if (it->x == 0.0f) {
            continue;
        }
        for (k = 0; k < 2; k++) {
            Collider* body = ((BodyContact*)it->owner)->end[k].body;
            s32 m;
            if (body == 0) {
                continue;
            }
            s32 group = body->solverIndex;
            if (group < 0) {
                continue;
            }
            Vec4* row = (Vec4*)it->rows[k];
            PartImpulse* buf = bufs[group];
            for (m = 0; m < counts[group]; m++) {
                u128 lin = Vu0::Q(buf[m].lin);
                Vu0::Q(buf[m].lin) = Vu0::MulAddX(lin, Vu0::Q(row[2 * m]), Vu0::ScalarAt(it->x));
                u128 ang = Vu0::Q(buf[m].ang);
                Vu0::Q(buf[m].ang) = Vu0::MulAddX(ang, Vu0::Q(row[2 * m + 1]), Vu0::ScalarAt(it->x));
            }
        }
    }
    // Each part takes its impulse, relative to its parent's in the parent's frame, constrained by
    // its anchors and limited in length
    for (j = 0; j < n; j++) {
        s32 count = counts[j];
        PartImpulse* buf = bufs[j];
        Collider** list = lists[j];
        for (s32 i = 0; i < count; i++) {
            Collider* body = list[i];
            PartImpulse* own = &buf[body->index];
            Collider* parent = (Collider*)body->parent;
            if (parent != 0) {
                PartImpulse* up = &buf[parent->index];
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

// Solves a count by count linear system (data is the matrix, values the right-hand side) with the
// active-set solver, for callers that are not contacts; the solution is written to out.
void SolveActiveSetSystem(s32 count, u8* data, f32* values, f32* out)
{
    ActiveSetSolver loc;
    s32 i;

    PushBackMemoryMark();
    InitActiveSetSolver(&loc, count);
    for (i = 0; i < count; i++) {
        ActiveSetItem* item = (ActiveSetItem*)(loc.items + i * 0x60);
        item->row = (f32*)AllocateBackMemory(count * 4);
        CopyMemory(item->row, data + i * count * 4, count * 4);
        item->val = values[i];
        AppendToList(&loc.pending, item);
    }
    loc.count = count;
    RunActiveSetSolver(&loc, 0, 0, 0, 0, 0);
    for (i = 0; i < count; i++)
        out[i] = *(f32*)(loc.items + i * 0x60 + 0x34);
    PopBackMemoryMark();
}
