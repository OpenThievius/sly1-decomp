// SPDX-License-Identifier: CC0-1.0
// Class 0x86 (descriptor g_valueListObjectClass, 0x44 bytes), a direct child of 0x01. Written for this
// project from what retail's code does (matching/config/us/classes.tsv). Fields follow the parent's
// 0x34 bytes; pads keep each at its retail offset.
#ifndef VALUE_LIST_OBJECT_H
#define VALUE_LIST_OBJECT_H

#include "base_object.h"

struct BufferedStream;

// 0x86: registers itself in its level (InitValueListObject) and loads a list of values
// (LoadValueList).
struct ValueListObject : BaseObject {
    s32 itemCount;          // 0x34: filled by ReadLinkedItemArray with f38
    void* items;            // 0x38
    s32 valueCount;         // 0x3C: number of values
    s32* values;            // 0x40
};

typedef char check_ValueListObject[sizeof(ValueListObject) == 0x44 ? 1 : -1];

void InitValueListObject(ValueListObject* self);                 // slot 0
void LoadValueList(ValueListObject* self, BufferedStream* stream); // slot 10

#endif
