// SPDX-License-Identifier: CC0-1.0
// Records of the placed-object model code (attachments, framed objects, strips, quad helpers).
#ifndef PLACED_MODEL_PARTS_H
#define PLACED_MODEL_PARTS_H

#include "common.h"
#include "placed_object.h"
#include "shapes.h"
#include "cursor_animator.h"
#include "model_part.h"
#include "functions/memory_set.h"

struct CursorAnimator;     // cursor_animator.h

// Clears the quadword at q.
static inline void ClearQuad(u32* q)
{
    FillMemory(q, 0, 0x10);
}
// A vertex as the vertex batch builds it (VertexBatch from x at 0xFC; AddVertex appends it): the
// same 0x28 bytes as a BatchVertex (vertex_batch.h), held as words to be copied whole.
struct __attribute__((packed)) BatchVertexWords {
    u64 posXY;              // x and y (SetVertexPosition)
    u64 posZ;               // z, then an unused word
    u64 unused10;
    u64 colorTexU;          // the color (SetVertexColor), then texture u (SetVertexTexCoord)
    s32 texV;               // texture v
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
    u8 nrm;                 // VERTEX_REF_NONE for none
    u8 uv;                  // VERTEX_REF_NONE for none
    u8 flags;               // the tint's index (VERTEX_REF_TINT_MASK), and the strip-start bit
};
// VertexRefs::nrm and uv: the vertex has none.
#define VERTEX_REF_NONE 0xFF
// VertexRefs::flags: the low bits index the strip's tints, all set meaning no tint (the mesh
// color alone); the top bit, read by shifting, starts a new strip (the vertex is not drawn).
#define VERTEX_REF_TINT_MASK 0x7F
#define VERTEX_REF_NO_TINT 0x7F
#define VERTEX_REF_STRIP_START_SHIFT 7
struct WeightIndices {
    u16* pos;
    u16* nrm;
};
// The VU addresses a strip's packets unpack to (ModelStrip::unpack): off[0] to off[1] the lit
// data (BuildPartVifPackets), off[2] the bone matrices and off[3] the skin words (DrawModelPart),
// and strip[] the frames of the mesh's strips.
struct StripUnpack {
    u16 off[4];
    u16 strip[4];
    u16 vertexStride;   // 3 for the plain strip builder, 4 for the lit one: the factor of the
                        //       vertex count in off[1] each builder writes (BuildStripMeshPacket,
                        //       BuildLitStripMeshPacket) [inference: the quadwords of a vertex]
    u16 litScale;       // the lit builder's ModelStrip::litScale scaled from 0..255 to 0..0x7FA6
    u16 reserved[2];
};
// An entry of a model's links (AttachmentCopy::targets, 0x90 bytes): the object found by id
// (BindAttachmentTargets), a matrix (0x10), and ownerSpaceMatrix (0x50), the object's frame in the
// owner's space times that matrix, written by UpdateAttachmentFrames.
struct AttachmentTarget { PlacedObject* target; u8 reserved[0xC]; Mat4A offsetMatrix; Mat4A ownerSpaceMatrix; };
typedef char check_AttachmentTarget[sizeof(AttachmentTarget) == 0x90 ? 1 : -1];
// AttachmentCopy::outlineFlags: how DrawModelPart draws the parts' outlines.
enum ModelOutlineFlag {
    MODEL_OUTLINE_HIDDEN = 0x1,         // no outlines
    MODEL_OUTLINE_OWN_COLOR = 0x2,      // in outlineColor, not the default color
};
// A placed object's model (PlacedObject::model): ReadPlacedObjectModel reads it from the level stream,
// CopyAttachmentBlock copies it when the object is cloned.
struct AttachmentCopy {
    s32 targetCount;
    AttachmentTarget* targets; // targetCount 0x90-byte records
    s32* targetIds;         // targetCount ids, read as halfwords after the count
    s32 count;              // the parts
    ModelPart* parts;
    ModelPartState* poses;  // the parts' states (PlacedObject::partStates)
    u8 reserved[32];
    u32 outlineFlags;       // ModelOutlineFlag bits (DrawModelPart)
    u8 outlineColor[4];     // r, g, b, a: the outline color with MODEL_OUTLINE_OWN_COLOR
    s32 weightCount;
    f32* weights;           // weightCount floats (PlacedObject::currentValues)
    f32* initialWeights;    // a copy of them as read
    ModelLink* head;        // the parts' link records
    s32 animatorCount;      // the parts with an animator (ReadPlacedObjectModel and CopyAttachmentPart
                            // count them)
    CursorAnimator** animators; // the parts' animators, animatorCount of them (CollectNonNullRefs):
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
