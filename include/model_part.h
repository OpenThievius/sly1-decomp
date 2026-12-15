// SPDX-License-Identifier: CC0-1.0
// A part of a placed object's model (drawParts, 0x70 bytes each), what it holds (its strips, its
// outlines and its link record) and its state (partStates, 0x28 bytes each).
// ReadPlacedObjectModel reads them, the strip and outline builders fill their packets, the object's
// draw (placed_object.cpp) and the model part collider's (model_part_collider.cpp) queue each part,
// and DrawModelPart draws it.
#ifndef MODEL_PART_H
#define MODEL_PART_H

#include "common.h"
#include "placed_object.h"
#include "shapes.h"

struct AnimRecord;          // cursor_animator.h
struct StripUnpack;         // placed_model_parts.h
struct StripExtra;          // model_build.h
struct Oscillator;          // oscillator.h
struct PortraitArc;         // screen_element.h
struct ModelPart;
struct Oscillator;          // oscillator.h
struct OscPart;             // oscillator.h

struct FadeCubic {
    f32 c[4];
    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * (c[2] + t * c[3])); }
};
struct ModelPartFade {
    Vec4 axis;              // 0x00: the part's facing, turned by the object's transform
    FadeCubic cubic;        // 0x10: its weight by how squarely the camera sees it
};

// The 0x90-byte record a part with flag 0x100 links to its model (ReadPlacedObjectModel), kept on
// the model's list; a copied model's records point at the copy's parts (CopyAttachmentBlock). The
// oscillator it is attached to uses the same record as its OscPart (oscillator.h), with its own
// words at 0x0C (OscPart::owner) and 0x84 (OscPart::next, the oscillator's part list): the record
// is on two lists at once, the model's through `next` at 0x80 and the oscillator's through 0x84.
struct ModelLink {
    PlacedObject* owner;    // 0x00
    ModelPart* part;        // 0x04
    s32 id;                 // 0x08: the id of the oscillator StartAttachments attaches to the object
    Oscillator* oscillator; // 0x0C: OscPart::owner, the oscillator once attached
    s32 extraCount;         // 0x10: the entries of each strip's StripExtra tables the builders fill
    s32 secondStream;       // 0x14: nonzero: each entry also unpacks its secondStreamTags block and runs the second extra-stream program
    s32 firstStream;        // 0x18: nonzero: each entry also unpacks its firstStreamTags block and runs the first extra-stream program
    u8 reserved[4];         // 0x1C
    s32 weightMode;         // 0x20: how the oscillator weighs the part's vertices (OscPart::mode, an
                            // OscillatorPartMode): -1 none, every vertex weight 1; 0 to 6 by a distance
                            // or along an axis
    // The vertex weight ramp of the oscillator the record is attached to (StartAttachments): the
    // oscillator reads the record as its OscPart (oscillator.h, RefreshOscillatorFrames). Read
    // from the stream when weightMode is not -1.
    f32 endDistance;        // 0x24: the distance at which a vertex's weight is endWeight
    f32 endWeight;          // 0x28
    f32 startDistance;      // 0x2C: the distance at which it is startWeight
    f32 startWeight;        // 0x30
    u8 frameAlignment[0xC]; // 0x34
    u8 matrix[0x40];        // 0x40: the part's frame the oscillator weighs by (OscPart::frame)
    ModelLink* next;        // 0x80
    OscPart* oscillatorNext; // 0x84: OscPart::next, the oscillator's part list
    u8 unusedTail[8];       // 0x88
};

// One strip of a part (0x50 bytes each): its bounds, its mesh record, the VU addresses and the
// three packets the strip builders made for it, and the bones that move it.
struct ModelStrip {
    Vec4 pos;               // 0x00: the center of its bounding sphere (w unused)
    f32 radius;             // 0x10
    u32 litScale;           // 0x14: a byte of the stream; the lit builder scales it (0..255 to 0..0x7FA6) into unpack->litScale
    AnimRecord* mesh;       // 0x18: its mesh record (g_animRecords); the kind picks the builder and the draw
    StripUnpack* unpack;    // 0x1C: the VU addresses its packets unpack to (in its first packet)
    StripExtra* extra;      // 0x20: a linked part's pointers into the packets
    s32 nbones;             // 0x24: the bones that move it (0 to 4)
    s32 bones[4];           // 0x28: their indices in the skin's bones (DrawModelPart)
    s32 qwc[3];             // 0x38: the quadwords of each packet
    u8* addr[3];            // 0x44: the packets
};

// One outline of a part (0x20 bytes each): the ink lines drawn along the silhouette of the part's
// mesh, after its strips, in the outline color (g_defaultOutlineColor, or the skin's). Its packet
// (BuildOutlinePacket) holds the outline's vertices and its edges, and the alternate VU1 program
// draws an edge whose two faces turn opposite ways on screen (g_outlineEdgeProgram).
struct ModelOutline {
    u16* unpack;            // 0x00: the VU addresses its packet unpacks to (BuildOutlinePacket): [0] the
                            //       vertices, [2] the edge records, [4] the bone matrices, [5] the skin words
    s32 nbones;             // 0x04
    s32 bones[4];           // 0x08
    s32 qwc;                // 0x18: the quadwords of its packet
    u8* addr;               // 0x1C: the packet
};

// The flag word ReadPlacedObjectModel reads before each part of a model in the level stream: which
// optional fields follow.
enum ModelPartReadFlag {
    MODEL_PART_COPIES_PART = 0x001,       // copy another part and pose by index, then read a matrix
    MODEL_PART_HAS_AREA_MASK = 0x002,     // the part is drawn only in some camera areas (ModelPartState::mask)
    MODEL_PART_HAS_SORT_DIST = 0x004,
    MODEL_PART_HAS_FOG_STRENGTH = 0x008,
    MODEL_PART_HAS_OUTER_FADE = 0x010,
    MODEL_PART_HAS_INNER_FADE = 0x020,
    MODEL_PART_HAS_ANIMATOR = 0x040,
    MODEL_PART_HAS_ANGLE_FADE = 0x080,    // a fade by the camera's angle (ModelPartFade)
    MODEL_PART_HAS_LINK = 0x100,          // a ModelLink record
    MODEL_PART_HAS_RADIUS_SCALE = 0x200,
};

struct ModelPart {
    Vec4 pos;               // 0x00: the part's point in the object
    f32 radius;             // 0x10
    s32 kind;               // 0x14: its draw request's kind (a byte of the stream); 2 once a portrait arc shows it
    s32 lit;                // 0x18: set by the lit strip builder: DrawModelPart collects lights for it
    f32 outerFadeDistance;  // 0x1C: its draw distance (1e10 by default): for an object of fadeCullMode 1
                            //       and in a point graph, the part is culled beyond it (scaled by
                            //       rangeScale, plus the part's radius) and its outerFade falls to 0
                            //       over the last 400 scaled units (ComputeCameraDistanceFade)
    f32 innerFadeDistance;  // 0x20: the same for its outlines and their innerFade, when it has any
                            //       (2000 by default; at most the outer)
    f32 dist;               // 0x24: the squared depth it is sorted at; FLT_MAX for its distance to the camera
    s32 skinned;            // 0x28: the model's first byte; set by the lit builder for a strip with bones
    u32 flags;              // 0x2C: 1 and 2 the range records' kinds that reach it; 4 puts 1 in the draw header's last word, not the world's value
    ModelPartFade* fade;    // 0x30: a fade by how squarely the camera sees it, or 0
    s32 cameraFacing;       // 0x34: nonzero: the part is turned to face the camera (BuildCameraFacingMatrix)
    CursorAnimator* animator; // 0x38: read with the part; its getOutputs binds it to each strip, its followObject adjusts the draw request
    f32 fogStrength;        // 0x3C: the factor of the camera's fog strength for the part (ComputeCameraFogTerms)
    union {
        QuadP fog;          // 0x40: the part's fog terms, computed when it is read, copied whole into the draw's header
        f32 fogTerms[4];    // 0x40: the same by term; [0] is the base the strip builders add 0x7000 (0x8000 at a restart) to in each position's w
    };
    f32 radiusScale;        // 0x50: the scale of each strip's radius in the range records' test
    ModelLink* link;        // 0x54: its link record, or 0: a linked part's packets are called, not sent by reference
    s32 nstrips;            // 0x58
    ModelStrip* strips;     // 0x5C
    s32 noutlines;          // 0x60
    ModelOutline* outlines; // 0x64
    Mat4A* matrix;          // 0x68: a matrix the transform is multiplied by
    PortraitArc* portraitArc; // 0x6C: the portrait arc that shows its object (SetObjectTreeRecordsValue); the arc's light lights the part
};
// A strip's cache (ModelPartState::strips, one per strip, 0x30 bytes). BuildPartVifPackets builds a
// lit strip's two lighting packets into it, which DrawModelPart sends by reference instead of
// lighting the strip again: the first when the lights did not change (lighting mode 0), the second
// then and when only some changed (mode 1); CaptureStaticLighting (render_frame.cpp) writes the
// lit colors through the two unpack cursors. UpdateRangeRecord (range_record.cpp) adds the
// range records that reach the strip in a frame; DrawModelPart queues them after the strip.
struct MeshRangeCache {
    s32 firstQwc;           // 0x00: the first packet's size in quadwords
    u8* firstPacket;        // 0x04: and its address
    u32* firstColors;       // 0x08: its unpack cursor: one packed color for each vertex
    s32 secondQwc;          // 0x0C: the second packet
    u8* secondPacket;       // 0x10
    u32* secondColors;      // 0x14: its unpack cursor, the packed second colors, then two words on the
                            // packed run
    f32 lastTime;           // 0x18: the game time the range records below were added in
    s32 count;              // 0x1C: how many (up to four)
    RangeRecord* nodes[4];  // 0x20
};

typedef char check_MeshRangeCache[sizeof(MeshRangeCache) == 0x30 ? 1 : -1];

// A part's state (partStates, 0x28 bytes each).
struct ModelPartState {
    u32 mask;               // 0x00: the camera's areaMask bits it is drawn under (QueueModelPartDraws,
                            // and QueuePlacedObjectModelParts in area cull mode 1, skip the part unless
                            // it has all of the camera's); read in with MODEL_PART_HAS_AREA_MASK
    MeshRangeCache* strips; // 0x04: one cache per strip (ReadPlacedObjectModel allocates them)
    s32 lightFrame;         // 0x08: the frame the part's lights were last collected by DrawModelPart:
                            // it collects them again when this is below g_lightingChangeFrame; -1
                            // (ClearObjectRecordValues) forces that
    s32 lightCount;         // 0x0C: how many lights DrawModelPart collected then
    f32 fade;               // 0x10: the part's own fade, 1 when read in; eased to 1, or 0.5 until
                            // `until`, and the part's outer fade is scaled by it
    f32 until;              // 0x14
    s32 chainQwc[2];        // 0x18: the sizes of the two DMA chains BuildAttachmentDmaChain prebuilds,
                            // one for each VU1 buffer the part's first batch can start in; 0 for none
    u8* chain[2];           // 0x20: and their addresses (DrawModelPart calls the one for its buffer)
};

typedef char check_ModelPartState[sizeof(ModelPartState) == 0x28 ? 1 : -1];

#endif
