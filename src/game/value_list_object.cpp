// SPDX-License-Identifier: CC0-1.0
// The file from 0x1EE900 to 0x1EEC60 (no .rodata, .data or .bss of its own): the value-list object
// (class 0x86), the world's value list read from the stream with its tree of planes, and its
// queries. The range 0x1E88D0 to 0x1F2758 has one static initializer, warp_menu.cpp's at its end,
// and retail shows no padding or other file edge inside it, so it could have been one file; it is
// cut by role, and each cut is a choice (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a
// file"). Having no data, both its cuts could lie anywhere from 0x1EE5C8 to 0x1EF868
// (vif_writer.cpp says why); they are where the class's functions begin and end. Its name is ours,
// after the class.
#include "common.h"
#include "globals.h"
#include "value_list_object.h"
#include "plane_node.h"
#include "functions/base_object.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/buffered_stream.h"
#include "functions/value_list_object.h"

// Slot 4 of the value-list object: base init and registers itself as the world's value list.
void InitValueListObject(ValueListObject* self)
{
    InitObject(self);
    self->world->valueListObject = self;
}

// Slot 10 of the value-list object: reads the tree of nodes, a 16-bit count and that many 32-bit
// values, then the property records.
void LoadValueList(ValueListObject* self, BufferedStream* stream)
{
    ReadLinkedItemArray(stream, &self->itemCount, (LinkedItem**)&self->items);
    s32 n = ReadBufferedU16(stream);
    self->valueCount = n;
    self->values = (s32*)AllocateFrontMemory(n * sizeof(s32));
    for (s32 i = 0; i < self->valueCount; i++) {
        self->values[i] = ReadBufferedU32(stream);
    }
    ReadPropertyRecords(self, stream);
}

// Turns a leaf mask into the full mask: ANDs the table value of every set bit together and ORs the
// result with the mask (0 for an empty mask).
s32 ExpandMaskThroughTable(ValueListObject* self, s32 bits)
{
    s32 acc;
    bits &= 0x7FFFFFFF;
    if (bits == 0) return 0;
    acc = -1;
    for (s32 i = 0; i < self->valueCount; i++) {
        if ((bits >> i) & 1) acc &= self->values[i];
    }
    return acc | bits;
}

// The mask of the leaves within radius of point under node: the walk follows the near side,
// descends into the far side too where the sphere straddles the plane, and ORs each leaf's mask
// (ExpandMaskThroughTable) into *out.
void QueryValueTreeMask(ValueListObject* self, sptr node, u128 point, f32 radius, s32* out)
{
    // A leaf: its mask is the answer.
    if (node < 0) {
        *out = ExpandMaskThroughTable(self, node);
    } else {
        // Follow the side of each plane the sphere is on; where it straddles a plane, the far
        // side's leaves are taken too, down to the near side's leaf.
        f32 near = -radius;
        sptr next;
        do {
            PlaneNode* n = (PlaneNode*)node;
            f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Q(point), Vu0::Q(n->normal))) - n->offset;
            if (d < near) {
                next = n->below;
            } else if (radius < d) {
                next = n->above;
            } else {
                next = n->above;
                if ((u32)next & 0x80000000) {
                    *out |= ExpandMaskThroughTable(self, next);
                } else {
                    QueryValueTreeMask(self, next, point, radius, out);
                }
                next = n->below;
            }
            node = next;
        } while (!((u32)next & 0x80000000));
        *out |= ExpandMaskThroughTable(self, next);
    }
}

// Looks up the mask for a point and radius in the world's value tree into *out; 0x0FFFFFFF when
// there is no list or tree.
void QueryValueListMask(ValueListObject* self, f32 radius, u128* vec, s32* out)
{
    if (self != 0 && self->items != 0) {
        u128 point = *vec;
        *out = 0;
        QueryValueTreeMask(self, (sptr)self->items, point, radius, out);
    } else {
        *out = 0x0FFFFFFF;
    }
}

// Finds the value tree's leaf that holds a point and stores its mask in *out; 0x0FFFFFFF when
// there is no list or tree.
void LookupValueTreeLeaf(ValueListObject* self, Vec4* point, s32* out)
{
    s32 mask;
    sptr node;
    PlaneNode* n;
    if (self == 0 || (n = (PlaneNode*)(node = (sptr)self->items)) == 0) {
        mask = 0x0FFFFFFF;
    } else if ((u32)node & 0x80000000) {
        mask = node & 0x7FFFFFFF;
    } else {
        u128 p = Vu0::Q(*point);
        for (;;) {
            if (Vu0::ToFloatMoved(Vu0::Dot(p, Vu0::Q(n->normal))) - n->offset < 0.0f) {
                node = n->below;
                if ((u32)node & 0x80000000) {
                    mask = node & 0x7FFFFFFF;
                    break;
                }
                n = (PlaneNode*)node;
            } else {
                sptr child = n->above;
                if ((u32)child & 0x80000000) {
                    mask = child & 0x7FFFFFFF;
                    break;
                }
                n = (PlaneNode*)child;
            }
        }
    }
    *out = mask;
}
