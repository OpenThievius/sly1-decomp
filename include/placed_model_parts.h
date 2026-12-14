// SPDX-License-Identifier: CC0-1.0
// Records of the placed-object model code (attachments, framed objects, strips, quad helpers).
#ifndef PLACED_MODEL_PARTS_H
#define PLACED_MODEL_PARTS_H

#include "common.h"
#include "placed_object.h"
#include "shapes.h"
#include "cursor_animator.h"
#include "model_part.h"

struct CursorAnimator;     // cursor_animator.h

extern "C" void* FillMemory(void* p, s32 value, s32 size);
// Clears the quadword at q.
static inline void ClearQuad(u32* q)
{
    FillMemory(q, 0, 0x10);
}
// A vertex as the vertex batch builds it (VertexBatch from x at 0xFC; AddVertex appends it): the
// same 0x28 bytes as a BatchVertex (vertex_batch.h), held as words to be copied whole.
struct __attribute__((packed)) BatchVertexWords {
    u64 posXY;              // 0x00: x and y (SetVertexPosition)
    u64 posZ;               // 0x08: z, then an unused word
    u64 unused10;           // 0x10
    u64 colorTexU;          // 0x18: the color (SetVertexColor), then texture u (SetVertexTexCoord)
    s32 texV;               // 0x20: texture v
    s32 value;
    BatchVertexWords() {}
};
struct CopiedGifTags { u32 w[8]; };
struct ByteSpan { u8 b[1]; };
struct MeshUv {
    f32 u;
    f32 v;
};
struct VertexRefs {
    u8 pos;
    u8 nrm;
    u8 uv;
    u8 flags;
};
struct WeightIndices {
    u16* pos;
    u16* nrm;
};
struct CursorHook;
typedef AnimCursor* (*CursorHookFn)(CursorHook* self, StripMesh* mesh);
struct CursorHook {
    CursorHookFn* vt;
};
// The VU addresses a strip's packets unpack to (ModelStrip::unpack): off[0] to off[1] the lit
// data (BuildPartVifPackets), off[2] the bone matrices and off[3] the skin words (DrawModelPart),
// and strip[] the frames of the mesh's strips.
struct StripUnpack {
    u16 off[4];
    u16 strip[4];
    u16 vertexStride;   // 0x10: 3 for the plain strip builder, 4 for the lit one: the factor of the
                        //       vertex count in off[1] each builder writes (BuildStripMeshPacket,
                        //       BuildLitStripMeshPacket) [inference: the quadwords of a vertex]
    u16 litScale;       // 0x12: the lit builder's ModelStrip::litScale scaled from 0..255 to 0..0x7FA6
    u16 pad14[2];
};
// An entry of a model's links (AttachmentCopy::targets, 0x90 bytes): the object found by id
// (BindAttachmentTargets), a matrix (0x10), and ownerSpaceMatrix (0x50), the object's frame in the
// owner's space times that matrix, written by UpdateAttachmentFrames.
struct AttachmentTarget { PlacedObject* target; u8 pad4[0xC]; Mat4A offsetMatrix; Mat4A ownerSpaceMatrix; };
typedef char check_AttachmentTarget[sizeof(AttachmentTarget) == 0x90 ? 1 : -1];
// A placed object's model (PlacedObject::model): ReadPlacedObjectModel reads it from the level stream,
// CopyAttachmentBlock copies it when the object is cloned.
struct AttachmentCopy {
    s32 targetCount;        // 0x00
    AttachmentTarget* targets; // 0x04: targetCount 0x90-byte records
    s32* targetIds;         // 0x08: targetCount ids, read as halfwords after the count
    s32 count;              // 0x0C: the parts
    ModelPart* parts;       // 0x10
    ModelPartState* poses;  // 0x14: the parts' states (PlacedObject::partStates)
    u8 pad18[0x38 - 0x18];  // 0x18
    u32 outlineFlags;       // 0x38: 1 hides the outlines, 2 draws them in outlineColor (DrawModelPart)
    u8 outlineColor[4];     // 0x3C: r, g, b, a: the outline color with flag 2
    s32 weightCount;        // 0x40
    f32* weights;           // 0x44: weightCount floats (PlacedObject::currentValues)
    f32* initialWeights;    // 0x48: a copy of them as read
    ModelLink* head;        // 0x4C: the parts' link records
    s32 animatorCount;      // 0x50: the parts with an animator (ReadPlacedObjectModel and CopyAttachmentPart
                            // count them)
    CursorAnimator** animators; // 0x54: the parts' animators, animatorCount of them (CollectNonNullRefs):
                            // PlacedObject::elems, which placed_object.h views as PlacedObjectElement
};
struct PacketSlot {
    u8 pad[0x24];
};
struct QuadLanes {
    f32 x[4];
    f32 y[4];
    f32 z[4];
    f32 w[4];
};

#endif
