// SPDX-License-Identifier: CC0-1.0
// Records of the placed-object model code (attachments, framed objects, strips, quad helpers).
#ifndef PLACED_MODEL_PARTS_H
#define PLACED_MODEL_PARTS_H

#include "common.h"
#include "model_build.h"

struct CursorAnimator;     // cursor_animator.h

// A model (PlacedObject::model) as CollectNonNullRefs fills its animator list.
struct RefOwner
{
    u8 pad0[0xC];
    s32 count;
    ModelPart* parts;
    u8 pad1[0x50 - 0x14];
    s32 capacity;
    CursorAnimator** refs;  // 0x54: the parts' animators, capacity of them: PlacedObject::elems, which
                            // placed_object.h views as PlacedObjectElement (cursor animators)
};
extern "C" void* FillMemory(void* p, s32 value, s32 size);
struct QuadClear
{
    static void Clear(u32* q)
    {
        FillMemory(q, 0, 0x10);
    }
};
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
struct TargetObject { u8 pad0[0x110]; u8 worldRot[0x30]; u8 worldPos[0x40]; };
struct AttachmentTarget { TargetObject* target; u8 pad0[0xC]; Mat4A m; Mat4A ownerSpaceMatrix; };
typedef char check_AttachmentTarget[sizeof(AttachmentTarget) == 0x90 ? 1 : -1];
struct AttachmentTargets { s32 count; AttachmentTarget* elems; s32* keys; };
struct AnimatorOwner {
    u8 pad0[0x4C];
    AnimatorStep* firstStep;
};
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
};
struct FramedObject;
typedef void (*FramedObjectFn)(FramedObject* self);
struct FramedObjectVt { u8 pad[0xC0]; FramedObjectFn f; };
struct LinkRecord;     // attachment.h
// A placed object as UpdateAttachmentFrames reads it: its link record at 0x224 is PlacedObject::linkRecord.
struct FramedObject { FramedObjectVt* vt; u8 pad0[0x10C]; u8 worldRot[0x30]; u8 worldPos[0x40]; u8 pad180[0xA4]; LinkRecord* link; };
// An entry of a model's links (AttachmentCopy::targets, 0x90 bytes): the object found by id, a matrix
// (0x10), and ownerSpaceMatrix (0x50), the object's frame in the owner's space times that matrix,
// written by UpdateAttachmentFrames.
struct FramedAttachment { FramedObject* obj; u8 pad[0xC]; Mat4A offsetMatrix; Mat4A ownerSpaceMatrix; };
typedef char check_FramedAttachment[sizeof(FramedAttachment) == 0x90 ? 1 : -1];
struct FramedAttachmentList { s32 count; FramedAttachment* items; };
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
