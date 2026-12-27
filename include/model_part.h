// SPDX-License-Identifier: CC0-1.0
// A part of a placed object's model (PlacedObjectModel::parts), what it holds (strips and outlines) and its
// state (partStates). ReadPlacedObjectModel reads them and builds their packets, the draw methods queue each
// part, and DrawModelPart draws it.
#ifndef MODEL_PART_H
#define MODEL_PART_H

#include "common.h"
#include "math_constants.h"
#include "placed_object.h"
#include "shapes.h"

struct Material;            // material.h
struct StripUnpackHeader;   // placed_model_parts.h
struct OutlineUnpackHeader; // placed_model_parts.h
struct StripOscillation;    // model_build.h
struct Oscillator;          // oscillator.h
struct PortraitWindow;      // portrait_window.h
struct ModelPart;

struct FadeCubic {
    f32 c[4];               // constant first

    f32 Eval(f32 t) const { return c[0] + t * (c[1] + t * (c[2] + t * c[3])); }
};

// A part's fade by how squarely the camera sees it.
struct ModelPartAngleFade {
    Vec4 axis;              // the part's facing, turned by the object's transform
    FadeCubic cubic;        // its weight by how squarely the camera sees it
};

// A part whose vertices an oscillator moves (MODEL_PART_IS_OSCILLATED), on its model's list; a copied
// model's records point at the copy's parts (CopyPlacedObjectModel). StartPlacedObjectModel attaches the part
// to the oscillator its id names (AttachPartToOscillator), and the oscillator weighs each vertex by
// weightMode (RefreshOscillatorVertexTerms). The first record of a liquid volume's model gives the
// oscillator that moves its surface.
struct OscillatedPart {
    PlacedObject* object;   // the object whose model holds the part
    ModelPart* part;        // the part (ModelPart::oscillated is this record)
    s32 oscillatorId;
    Oscillator* oscillator; // null until attached
    s32 frameCount;         // the oscillator frames each strip has packets for (StripOscillation)
    s32 movesPositions;     // set, each frame displaces the vertex positions
    s32 movesTexCoords;     // set, each frame displaces the texture coordinates
    u8 reserved[4];
    s32 weightMode;         // how a vertex's distance is measured, an OscillatorWeightMode: from the part's
                            // frame with an axis left out, or along one axis; -1, every weight is 1
    // The vertex weight ramp, from startWeight to endWeight between the two distances.
    f32 endDistance;
    f32 endWeight;
    f32 startDistance;
    f32 startWeight;
    Mat4A frame;            // the frame the distances are measured in, in the part's space
    OscillatedPart* next;   // in PlacedObjectModel::oscillatedParts
    OscillatedPart* oscillatorNext; // in Oscillator::partList
};

typedef char check_OscillatedPart[sizeof(OscillatedPart) == 0x90 ? 1 : -1];

// The bones one strip or outline is skinned to at most (ModelStrip::bones, ModelOutline::bones).
#define MODEL_BONE_CAPACITY 4

// The packets of a strip (ModelStrip::packets). An unlit strip has the first only.
enum StripPacket {
    STRIP_PACKET_POSITIONS = 0, // the unpack header, the positions and what moves them (an unlit strip: everything)
    STRIP_PACKET_NORMALS = 1,   // a lit strip's normals and colors, which the lights' packets follow
    STRIP_PACKET_TEXTURES = 2,  // a lit strip's texture coordinates and texture passes
    STRIP_PACKET_COUNT = 3
};

// One triangle strip mesh of a part.
struct ModelStrip {
    Vec4 pos;               // the center of its bounding sphere
    f32 radius;
    u32 litScale;           // 0 to 255, from the stream (StripUnpackHeader::litScale)
    Material* material;     // its texture and blending; the kind picks the packet builder and the draw
    StripUnpackHeader* unpack; // in its first packet
    StripOscillation* oscillation; // an oscillated part's pointers into the packets
    s32 boneCount;          // the bones it is skinned to
    s32 bones[MODEL_BONE_CAPACITY]; // their indices in PlacedObjectModel::bones
    s32 qwc[STRIP_PACKET_COUNT]; // the quadwords of each packet
    u8* packets[STRIP_PACKET_COUNT];
};

// One outline of a part: the ink lines drawn along the silhouette of the part's mesh, after its
// strips, in the outline color (g_defaultOutlineColor, or the model's own). Its packet
// (BuildOutlinePacket) holds the vertices and the edges, and the alternate VU1 program draws an edge
// whose two faces turn opposite ways on screen (g_outlineEdgeProgram).
struct ModelOutline {
    OutlineUnpackHeader* unpack; // in its packet
    s32 boneCount;
    s32 bones[MODEL_BONE_CAPACITY];
    s32 qwc;                // the quadwords of its packet
    u8* packet;
};

// The flag word ReadPlacedObjectModel reads before each part of a model in the level stream: which
// optional fields follow.
enum ModelPartReadFlag {
    MODEL_PART_COPIES_PART = 0x001,       // copy another part and pose by index, then read a matrix
    MODEL_PART_HAS_AREA_MASK = 0x002,     // the part is drawn only in some camera areas (ModelPartState::areaMask)
    MODEL_PART_HAS_SORT_DEPTH = 0x004,
    MODEL_PART_HAS_FOG_STRENGTH = 0x008,
    MODEL_PART_HAS_OUTER_FADE = 0x010,
    MODEL_PART_HAS_INNER_FADE = 0x020,
    MODEL_PART_HAS_ANIMATOR = 0x040,
    MODEL_PART_HAS_ANGLE_FADE = 0x080,    // a fade by the camera's angle (ModelPartAngleFade)
    MODEL_PART_IS_OSCILLATED = 0x100,     // an OscillatedPart record
    MODEL_PART_HAS_RADIUS_SCALE = 0x200,
};

// ModelPart::flags: the kinds of projectors that reach the part (DoesTextureProjectorAffectPart), and whether
// it ignores the world's brightness.
enum ModelPartFlag {
    MODEL_PART_RECEIVES_SHADOWS = 0x1,  // projectors of a shadow image
    MODEL_PART_RECEIVES_PROJECTED_LIGHT = 0x2, // projectors of a light image
    MODEL_PART_FULL_BRIGHT = 0x4,       // drawn at brightness 1.0, not at World::brightness
};

// ModelPart::sortDepth: the part is sorted by its center's distance from the camera.
#define MODEL_PART_SORT_BY_DISTANCE F32_MAX

struct ModelPart {
    Vec4 pos;               // the center of its bounding sphere in the object
    f32 radius;
    s32 drawGroup;          // the DrawGroup it is drawn in; DRAW_GROUP_PORTRAIT once a portrait window shows it
    s32 lit;                // set by BuildLitStripMeshPacket: DrawModelPart collects lights for it
    f32 outerFadeDistance;  // its draw distance in a level's scenery and with PLACED_FADE_CULL_PER_PART: culled beyond
                            // it (scaled by zoomedDistanceScale, plus the part's radius), its outerFade falling to 0
                            // over the last 400 scaled units (ComputeCameraDistanceFade)
    f32 innerFadeDistance;  // the same for its outlines and their innerFade; at most the outer
    f32 sortDepth;          // the squared depth it is sorted at in its group, or MODEL_PART_SORT_BY_DISTANCE
    s32 skinned;            // lit with its lights applied as directions for the whole part; set for one that
                            // is skinned or morphs, or by the model for every part
    u32 flags;              // ModelPartFlag bits
    ModelPartAngleFade* angleFade; // a fade by how squarely the camera sees it, or null
    s32 cameraFacing;       // nonzero: the part is turned to face the camera (BuildCameraFacingMatrix)
    MaterialAnimator* animator; // moves the texture frame or coordinates of its strips, or null
    f32 fogStrength;        // scales the camera's fog for the part (ComputeCameraFogTerms)
    union {
        Vec4U fog;          // the part's fog terms
        f32 fogTerms[4];    // by index; [0] is the base each vertex's fog word is made from
    };
    f32 radiusScale;        // scales each strip's radius when projectors are tested against it
    OscillatedPart* oscillated; // set when an oscillator moves the part: its strips' packets are then DMA chains
                            // to call, not data to reference
    s32 stripCount;
    ModelStrip* strips;
    s32 outlineCount;
    ModelOutline* outlines;
    Mat4A* matrix;          // the part's own transform in the object, or null
    PortraitWindow* portraitWindow; // the portrait window that shows its object: the window's light lights the part
};

// The most projectors a strip shows in one frame.
#define STRIP_PROJECTOR_CAPACITY 4

// What a strip keeps between frames (ModelPartState::strips): the packets of its cached lighting, which
// DrawModelPart sends by reference instead of lighting the strip again (BuildStripLightingPackets lays them
// out, CaptureStaticLighting writes the colors), and the projectors that reach it, which are
// drawn after it.
struct StripDrawCache {
    s32 baseColorQwc;       // the quadwords of baseColorPacket
    u8* baseColorPacket;    // the vertex colors of the first texture pass, then the pass drawn
    u32* baseColors;        // one color a vertex, in the packet
    s32 lightColorQwc;      // the quadwords of lightColorPacket
    u8* lightColorPacket;   // the vertex colors of the light passes, then the passes drawn
    u32* lightColors;       // one color a vertex, in the packet; the lights' accumulated colors follow
    f32 projectorTime;      // the game time the projectors below were added in
    s32 projectorCount;
    TextureProjector* projectors[STRIP_PROJECTOR_CAPACITY];
};

typedef char check_StripDrawCache[sizeof(StripDrawCache) == 0x30 ? 1 : -1];

// The prebuilt DMA chains of a part, one for each VU1 buffer its first batch can start in
// (ModelPartState::chain).
#define MODEL_PART_CHAIN_COUNT 2

// What a part keeps between frames (PlacedObjectModel::partStates).
struct ModelPartState {
    u32 areaMask;           // the camera areas it is drawn in: with PLACED_AREA_CULL_PER_PART, a part that lacks a
                            // bit of the camera's areaMask is skipped
    StripDrawCache* strips; // one a strip
    s32 lightFrame;         // the frame its lights were last collected in: they are collected again when it is
                            // below g_lightingChangeFrame, which -1 forces
    s32 brightestTone;      // the highest LightTone among the lights collected then
    f32 fade;               // scales the part's outer fade: eased to 0.5 until fadeUntil, then back to 1
    f32 fadeUntil;
    s32 chainQwc[MODEL_PART_CHAIN_COUNT]; // the quadwords of each chain, 0 for none (BuildModelPartDmaChains)
    u8* chain[MODEL_PART_CHAIN_COUNT];
};

typedef char check_ModelPartState[sizeof(ModelPartState) == 0x28 ? 1 : -1];

#endif
