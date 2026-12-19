// SPDX-License-Identifier: CC0-1.0
// A part of a placed object's model (PlacedObjectModel::parts, 0x70 bytes each), what it holds (its strips, its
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

struct FadeCubic {
    f32 c[4];
    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * (c[2] + t * c[3])); }
};
struct ModelPartFade {
    Vec4 axis;              // the part's facing, turned by the object's transform
    FadeCubic cubic;        // its weight by how squarely the camera sees it
};

// The 0x90-byte record a part with flag 0x100 (MODEL_PART_HAS_LINK) links to its model
// (ReadPlacedObjectModel), kept on the model's list; a copied model's records point at the copy's
// parts (CopyAttachmentBlock). Once attached to the oscillator its id names (StartAttachments,
// AttachPartToOscillator) the record is also on that oscillator's list, through oscillatorNext:
// the oscillator moves the part's vertices, each weighed by weightMode (RefreshOscillatorFrames).
// A placed object an oscillator moves holds its record first in PlacedObjectModel::links, and its
// readers take the oscillator from the record's owner.
struct ModelLink {
    PlacedObject* object;   // the object whose model holds the part
    ModelPart* part;        // the part (ModelPart::link is this record)
    s32 id;                 // the id of the oscillator StartAttachments attaches the part to
    Oscillator* owner;      // that oscillator once attached (AttachPartToOscillator)
    s32 extraCount;         // the entries of each strip's StripExtra tables the builders fill
    s32 secondStream;       // nonzero: each entry also unpacks its secondStreamTags block and runs the second extra-stream program
    s32 firstStream;        // nonzero: each entry also unpacks its firstStreamTags block and runs the first extra-stream program
    u8 reserved[4];
    s32 weightMode;         // how the oscillator weighs the part's vertices, an OscillatorPartMode:
                            // -1 none, every vertex weight 1; 0 to 3 the distance from the part's
                            // frame with an axis left out, 4 to 6 the coordinate along one axis
    // The vertex weight ramp, read from the stream when weightMode is not -1: the weight goes
    // from startWeight to endWeight between the two distances.
    f32 endDistance;        // the distance at which a vertex's weight is endWeight
    f32 endWeight;
    f32 startDistance;      // the distance at which it is startWeight
    f32 startWeight;
    Mat4A frame;            // the part's frame, a 4x4 matrix: the weight axis is taken back through
                            // its inverse, and with the part's matrix it gives the vertices' frame
                            // (RefreshOscillatorFrames)
    ModelLink* next;        // the model's list
    ModelLink* oscillatorNext; // the oscillator's part list (AttachPartToOscillator, RefreshOscillatorFrames)
};

typedef char check_ModelLink[sizeof(ModelLink) == 0x90 ? 1 : -1];

// The bones that move one strip or outline (ModelStrip::bones, ModelOutline::bones), and the
// packets the strip builders make for a strip (ModelStrip::qwc, ModelStrip::addr).
#define MODEL_BONE_CAPACITY 4
#define MODEL_STRIP_PACKET_COUNT 3

// One strip of a part (0x50 bytes each): its bounds, its mesh record, the VU addresses and the
// three packets the strip builders made for it, and the bones that move it.
struct ModelStrip {
    Vec4 pos;               // the center of its bounding sphere (w unused)
    f32 radius;
    u32 litScale;           // a byte of the stream; the lit builder scales it (0..255 to 0..0x7FA6) into unpack->litScale
    AnimRecord* mesh;       // its mesh record (g_animRecords); the kind picks the builder and the draw
    StripUnpack* unpack;    // the VU addresses its packets unpack to (in its first packet)
    StripExtra* extra;      // a linked part's pointers into the packets
    s32 nbones;             // the bones that move it (0 to 4)
    s32 bones[MODEL_BONE_CAPACITY]; // their indices in the skin's bones (DrawModelPart)
    s32 qwc[MODEL_STRIP_PACKET_COUNT]; // the quadwords of each packet
    u8* addr[MODEL_STRIP_PACKET_COUNT]; // the packets
};

// One outline of a part (0x20 bytes each): the ink lines drawn along the silhouette of the part's
// mesh, after its strips, in the outline color (g_defaultOutlineColor, or the skin's). Its packet
// (BuildOutlinePacket) holds the outline's vertices and its edges, and the alternate VU1 program
// draws an edge whose two faces turn opposite ways on screen (g_outlineEdgeProgram).
struct ModelOutline {
    u16* unpack;            // the VU addresses its packet unpacks to (BuildOutlinePacket): [0] the
                            //       vertices, [2] the edge records, [4] the bone matrices, [5] the skin words
    s32 nbones;
    s32 bones[MODEL_BONE_CAPACITY];
    s32 qwc;                // the quadwords of its packet
    u8* addr;               // the packet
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

// ModelPart::flags, a byte of the stream: the kinds of range records that reach the part
// (RangeRecordMatchesKinds), and where its draw header's last word comes from (DrawModelPart).
enum ModelPartFlag {
    MODEL_PART_RANGE_BLENDED = 0x1,     // range records linking a blended record (ANIM_RECORD_BLENDED)
    MODEL_PART_RANGE_BRIGHTENED = 0x2,  // range records linking a brightening record (ANIM_RECORD_BRIGHTENED)
    MODEL_PART_UNIT_WORLD_VALUE = 0x4,  // the header's last word is 1.0, not the world's value
};

struct ModelPart {
    Vec4 pos;               // the part's point in the object
    f32 radius;
    s32 kind;               // its draw request's kind (a byte of the stream); 2 once a portrait arc shows it
    s32 lit;                // set by the lit strip builder: DrawModelPart collects lights for it
    f32 outerFadeDistance;  // its draw distance (1e10 by default): for an object of fadeCullMode 1
                            //       and in a point graph, the part is culled beyond it (scaled by
                            //       rangeScale, plus the part's radius) and its outerFade falls to 0
                            //       over the last 400 scaled units (ComputeCameraDistanceFade)
    f32 innerFadeDistance;  // the same for its outlines and their innerFade, when it has any
                            //       (2000 by default; at most the outer)
    f32 dist;               // the squared depth it is sorted at; FLT_MAX for its distance to the camera
    s32 skinned;            // the model's first byte; set by the lit builder for a strip with bones
    u32 flags;              // ModelPartFlag bits: the range records' kinds that reach it, and the draw header's last word
    ModelPartFade* fade;    // a fade by how squarely the camera sees it, or 0
    s32 cameraFacing;       // nonzero: the part is turned to face the camera (BuildCameraFacingMatrix)
    CursorAnimator* animator; // read with the part; its getOutputs binds it to each strip, its followObject adjusts the draw request
    f32 fogStrength;        // the factor of the camera's fog strength for the part (ComputeCameraFogTerms)
    union {
        QuadP fog;          // the part's fog terms, computed when it is read, copied whole into the draw's header
        f32 fogTerms[4];    // the same by term; [0] is the base the strip builders add 0x7000 (0x8000 at a restart) to in each position's w
    };
    f32 radiusScale;        // the scale of each strip's radius in the range records' test
    ModelLink* link;        // its link record, or 0: a linked part's packets are called, not sent by reference
    s32 nstrips;
    ModelStrip* strips;
    s32 noutlines;
    ModelOutline* outlines;
    Mat4A* matrix;          // a matrix the transform is multiplied by
    PortraitArc* portraitArc; // the portrait arc that shows its object (SetObjectTreeRecordsValue); the arc's light lights the part
};

// The owners a strip's MeshRangeCache holds in one frame.
#define RANGE_SLOT_MAX_OWNERS 4

// A strip's cache (ModelPartState::strips, one per strip, 0x30 bytes). BuildPartVifPackets builds a
// lit strip's two lighting packets into it, which DrawModelPart sends by reference instead of
// lighting the strip again: the first when the lights did not change (lighting mode 0), the second
// then and when only some changed (mode 1); CaptureStaticLighting (render_frame.cpp) writes the
// lit colors through the two unpack cursors. UpdateRangeRecord (range_record.cpp) adds the
// range records that reach the strip in a frame; DrawModelPart queues them after the strip.
struct MeshRangeCache {
    s32 firstQwc;           // the first packet's size in quadwords
    u8* firstPacket;        // and its address
    u32* firstColors;       // its unpack cursor: one packed color for each vertex
    s32 secondQwc;          // the second packet
    u8* secondPacket;
    u32* secondColors;      // its unpack cursor, the packed second colors, then two words on the
                            // packed run
    f32 lastTime;           // the game time the range records below were added in
    s32 count;              // how many (up to four)
    RangeRecord* nodes[RANGE_SLOT_MAX_OWNERS];
};

typedef char check_MeshRangeCache[sizeof(MeshRangeCache) == 0x30 ? 1 : -1];

// The prebuilt DMA chains of a part, one for each VU1 buffer its first batch can start in
// (ModelPartState::chain).
#define MODEL_PART_CHAIN_COUNT 2

// A part's state (partStates, 0x28 bytes each).
struct ModelPartState {
    u32 mask;               // the camera's areaMask bits it is drawn under (QueueModelPartDraws,
                            // and QueuePlacedObjectModelParts in area cull mode 1, skip the part unless
                            // it has all of the camera's); read in with MODEL_PART_HAS_AREA_MASK
    MeshRangeCache* strips; // one cache per strip (ReadPlacedObjectModel allocates them)
    s32 lightFrame;         // the frame the part's lights were last collected by DrawModelPart:
                            // it collects them again when this is below g_lightingChangeFrame; -1
                            // (ClearObjectRecordValues) forces that
    s32 strongestLight;     // the highest LightShape among the lights DrawModelPart collected then
    f32 fade;               // the part's own fade, 1 when read in; eased to 1, or 0.5 until
                            // `until`, and the part's outer fade is scaled by it
    f32 until;
    s32 chainQwc[MODEL_PART_CHAIN_COUNT]; // the sizes of the two DMA chains BuildAttachmentDmaChain prebuilds,
                            // one for each VU1 buffer the part's first batch can start in; 0 for none
    u8* chain[MODEL_PART_CHAIN_COUNT]; // and their addresses (DrawModelPart calls the one for its buffer)
};

typedef char check_ModelPartState[sizeof(ModelPartState) == 0x28 ? 1 : -1];

#endif
