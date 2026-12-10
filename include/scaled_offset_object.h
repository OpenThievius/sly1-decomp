// SPDX-License-Identifier: CC0-1.0
// Class 0x39 (descriptor g_scaledOffsetObjectClass, 0x560 bytes): a collision object with a scale and two
// factors that set the position of one of its children's tag-6 entry (ApplyScaledOffset). Written
// for this project from what retail's code does (matching/config/us/classes.tsv).
#ifndef SCALED_OFFSET_OBJECT_H
#define SCALED_OFFSET_OBJECT_H

#include "collider.h"
struct ScaledOffsetObject;

struct ScaledOffsetObject : Collider {
    f32 scale;              // 0x550: 100.0 at set-up (slot 0); SetOffsetScale changes it
    f32 factorX;            // 0x554: read after the collision prefix (slot 10)
    f32 factorY;            // 0x558: read after factorX
    u8 pad55C[0x560 - 0x55C];
};

typedef char check_ScaledOffsetObject[sizeof(ScaledOffsetObject) == 0x560 ? 1 : -1];

void InitScaledOffsetObject(ScaledOffsetObject* self);                  // slot 0
void LoadScaledOffsetObject(ScaledOffsetObject* self, void* p);         // slot 10
void StartScaledOffsetObject(ScaledOffsetObject* self);                 // slot 16

#endif
