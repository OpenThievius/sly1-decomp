// SPDX-License-Identifier: CC0-1.0
// The materials of a level (src/game/material.cpp) and their animators (src/game/material_animator.cpp,
// crossfade_animator.cpp). A material says how a surface is drawn: its kind and flags pick the
// GS set-up, and its texture sets hold the images and palettes of its frames. LoadGraphics reads them
// into g_materials; model strips, projected textures, particle systems, vertex batches and the title
// logo each draw with one.
//
// A material animator moves a cursor over a material: either the frame shown or an offset of the
// texture coordinates. An animator is read with a material or with a model part (ReadAnimator).
#ifndef MATERIAL_H
#define MATERIAL_H

#include "common.h"
#include "point2.h"
#include "shapes.h"
#include "functions/memory_set.h"

struct MaterialAnimator;
struct Material;
struct TextureSet;          // texture_set.h
struct PlacedObject;        // placed_object.h
struct ModelPartRequest;    // model_part_request.h
struct PlacedObjectModel;
struct ModelPart;
struct ModelStrip;
struct StripOutputs;

// When an image or a palette is in GS memory (ImageRecord::flags, PaletteRecord::flags) and a material
// can be drawn (Material::imageMask): the visibility areas of the camera it is sent for
// (SwitchActiveImageMask), or one of the bits below.
#define IMAGE_MASK_RESIDENT 0x10000000      // sent once at the level's start, always there
#define IMAGE_MASK_SKY 0x20000000           // sent each frame ahead of the sky, over the frame's depth buffer
#define IMAGE_MASK_WARP_PAGE 0x40000000     // sent with an open warp page; the low bits say which page's

// How a material is drawn (Material::kind).
enum MaterialKind {
    MATERIAL_KIND_LIT = 0,              // a lit surface: the image drawn with each of three palettes, the last two added
    MATERIAL_KIND_UNLIT = 1,            // the image in the vertices' colors alone
    MATERIAL_KIND_PROJECTED_SHADOW = 2, // a shadow projected onto what is there
    MATERIAL_KIND_PROJECTED_LIGHT = 3,  // a light projected onto what is there: it brightens it
    MATERIAL_KIND_VOLUME = 4,           // a translucent volume: light beams and shadow volumes
    MATERIAL_KIND_RENDER_TO_TEXTURE = 5, // drawn into a texture (ShadowCaster), in drawing context 2
    MATERIAL_KIND_SKY = 6,              // the sky dome; 6 to 8 are drawn without a depth test
    MATERIAL_KIND_OVERLAY = 7,          // the Binocucom's markers, seen through walls
    MATERIAL_KIND_WARP_PAGE = 8,        // the warp pages' pictures
    MATERIAL_KIND_DEST_ALPHA_MASK = 9,  // no image: writes only the alpha a DEST_ALPHA_BLEND surface is mixed by
    MATERIAL_KIND_DEST_ALPHA_BLEND = 10, // the image, showing what is there through it by the frame's alpha
};

// Material::flags.
enum MaterialFlag {
    MATERIAL_FLAG_ADDITIVE = 0x01,      // added to what is there instead of mixed with it
    MATERIAL_FLAG_TEXTURED = 0x02,      // has an image (only a volume can be without)
    MATERIAL_FLAG_KEEP_DEST_ALPHA = 0x04, // its see-through pixels leave the frame's alpha alone
    MATERIAL_FLAG_OPAQUE = 0x08,
    MATERIAL_FLAG_INVERSE_BLEND = 0x10, // mixed the other way round: what is there over the source
    MATERIAL_FLAG_NO_DEPTH_WRITE = 0x20, // opaque, but leaves the depth buffer alone
};

// The GIF packets of one of a material's passes: the packet of each frame, frameQuadwords long, sent
// ahead of the vertices drawn with it (BuildMaterialPackets).
struct MaterialPass {
    s32 frameQuadwords;
    Quad16* frames;
};

// A piece of a model's or a projector's packet that is a copy (g_packetCopies): a material pass's packet, or
// a cursor's texture coordinates. MakePacketCopy makes it, again whenever its source has changed.
struct PacketCopy {
    s32 size;               // in bytes
    u8* source;
    union {
        struct PassGifTags* dst;
        u8* dstAddr;        // the same as an address (RebasePacketCopies)
    };
    s32 vertexCount;        // a pass's: the vertices drawn with it, for its first GIF tag; 0 leaves the tags alone
};

// The most copies kept; what comes after them is copied once.
#define PACKET_COPY_CAPACITY 0x4000

// A copy of what a cursor shows, made again when the cursor moves (FlushCursors): the packet of the
// pass's frame, or, with no pass, the cursor's texture coordinates.
struct CursorLink {
    MaterialPass* pass;
    PacketCopy* copy;
    CursorLink* next;
};

// MaterialCursor::flags.
enum MaterialCursorFlag {
    MATERIAL_CURSOR_FRAMES = 0x1,       // moves the frame
    MATERIAL_CURSOR_COORDS = 0x2,       // moves the texture coordinates
    MATERIAL_CURSOR_PER_INSTANCE = 0x4, // each copy of a model gets its own (CopyModelPart)
};

// The part of a material an animator shows: a frame or a pair of texture coordinate offsets.
// SetCursorFrame and SetCursorCoords move it and queue it for FlushCursors.
struct MaterialCursor {
    s32 flags;              // MaterialCursorFlag bits
    Material* material;     // null until it is bound
    s32 frame;
    f32 u;
    f32 v;
    CursorLink* links;
    MaterialCursor* next;   // in g_pendingCursors
};

// A material key that names none.
#define MATERIAL_KEY_NONE (-1)

// The first 20 bytes are the level data's (LoadGraphics).
struct Material {
    u8 kind;                // MaterialKind
    u8 flags;               // MaterialFlag bits
    s16 key;
    u8 color[4];            // multiplies the vertices' colors
    u8 volumeColor[4];      // MATERIAL_KIND_VOLUME: the color laid over what is inside
    u32 imageMask;          // IMAGE_MASK_* or the camera areas its images are in GS memory for
    s16 thirdPassMaterialKey; // MATERIAL_KIND_LIT: the material whose images its third pass draws, or MATERIAL_KEY_NONE
    u8 reserved;
    u8 textureSetCount;
    TextureSet* textureSets;
    s32 passCount;
    MaterialPass* passes;
    s32 frameCount;         // the images of the first texture set
    MaterialAnimator* animator; // the animator read with it, or null
};

// Whether a material's images are loaded in every one of the areas.
static inline s32 IsMaterialInAreas(Material* material, s32 areaMask)
{
    return (material->imageMask & IMAGE_MASK_RESIDENT) != 0 || (areaMask & material->imageMask) == areaMask;
}

// MaterialAnimator::type.
enum MaterialAnimatorType {
    ANIMATOR_NONE = 0,              // in the level data: no animator
    ANIMATOR_FRAME_RUN = 1,
    ANIMATOR_FRAME_PING_PONG = 2,
    ANIMATOR_RANDOM_JUMP = 3,
    ANIMATOR_ANGLE_FRAME = 4,
    ANIMATOR_CROSSFADE = 5,
    ANIMATOR_SCROLL = 6,
    ANIMATOR_CIRCLE = 7,
    ANIMATOR_EYE = 8,
};

// The parameters of an animator in the level data; the words after the flag are named by type, in the
// types' order. Times are in seconds.
struct AnimatorParams {
    s16 materialKey;
    u16 perInstance;        // sets MATERIAL_CURSOR_PER_INSTANCE
    union {
        f32 runTimeMin;     // ANIMATOR_FRAME_RUN, ANIMATOR_FRAME_PING_PONG
        f32 jumpWaitMin;    // ANIMATOR_RANDOM_JUMP
        f32 phase;          // ANIMATOR_ANGLE_FRAME
        f32 crossfadeTime;  // ANIMATOR_CROSSFADE
        f32 velocityU;      // ANIMATOR_SCROLL
        f32 angularSpeed;   // ANIMATOR_CIRCLE
        f32 uOrigin;        // ANIMATOR_EYE
    };
    union {
        f32 runTimeMax;
        f32 jumpWaitMax;
        u32 sectorCount;
        f32 crossfadeWaitMin;
        f32 velocityV;
        f32 radius;
        f32 vOrigin;
    };
    union {
        f32 waitMin;        // ANIMATOR_FRAME_RUN, ANIMATOR_FRAME_PING_PONG
        f32 crossfadeWaitMax; // ANIMATOR_CROSSFADE
        f32 wrapU;          // ANIMATOR_SCROLL
        f32 centerU;        // ANIMATOR_CIRCLE
        f32 uLow;           // ANIMATOR_EYE
    };
    union {
        f32 waitMax;
        f32 noWaitChance;
        f32 wrapV;
        f32 centerV;
        f32 uHigh;
    };
    union {
        u16 startFrame;     // ANIMATOR_FRAME_RUN, ANIMATOR_FRAME_PING_PONG
        s16 secondMaterialKey; // ANIMATOR_CROSSFADE
        f32 vLow;           // ANIMATOR_EYE
    };
    f32 vHigh;              // ANIMATOR_EYE
};

typedef void (*MaterialAnimatorLoadFn)(MaterialAnimator* self, const AnimatorParams* params);
typedef void (*MaterialAnimatorBindFn)(MaterialAnimator* self);
typedef void (*MaterialAnimatorStepFn)(MaterialAnimator* self, f32 dt);
typedef f32 (*MaterialAnimatorProgressFn)(MaterialAnimator* self);
typedef void (*MaterialAnimatorFollowFn)(MaterialAnimator* self, PlacedObject* obj, ModelPartRequest* request);
typedef MaterialCursor* (*MaterialAnimatorFindCursorFn)(MaterialAnimator* self, const Material* material);
typedef void (*MaterialAnimatorOutputsFn)(MaterialAnimator* self, StripOutputs* outputs, PlacedObjectModel* model,
                                          ModelPart* part, ModelStrip* strip);

// The methods of a type of animator; step, followObject and getOutputs may be null.
struct MaterialAnimatorMethods {
    MaterialAnimatorLoadFn load;
    MaterialAnimatorBindFn bind;    // finds its materials by key
    MaterialAnimatorStepFn step;    // once a frame
    MaterialAnimatorProgressFn getProgress; // how far through its cycle it is, 0 to 1
    MaterialAnimatorFollowFn followObject; // as a part is queued to be drawn
    MaterialAnimatorFindCursorFn findCursor; // null when it does not move the material
    MaterialAnimatorOutputsFn getOutputs; // where a strip's points are kept as its model is read
    void* reserved;
};

struct MaterialAnimator {
    const MaterialAnimatorMethods* methods;
    f32 lastStepTime;       // the game time it was last stepped at (ClaimAnimatorStep)
    s32 type;               // MaterialAnimatorType
    s32 materialKey;
    MaterialCursor cursor;
};

// Goes over the frames again and again: a run of a random length, then a random wait.
struct FrameCycleAnimator : MaterialAnimator {
    f32 runTimeMin;
    f32 runTimeMax;
    f32 waitMin;
    f32 waitMax;
    f32 rate;               // frames per second, negative on a ping-pong's way back
    f32 framePosition;      // the frame and the fraction of the way to the next
    f32 drawnWait;          // the wait drawn for this run
    f32 waitLeft;
};

// Each run plays the frames through once.
struct FrameRunAnimator : FrameCycleAnimator {
};

// Each run plays them forward and back.
struct FramePingPongAnimator : FrameCycleAnimator {
};

// Jumps to a random other frame after a random wait.
struct RandomJumpAnimator : MaterialAnimator {
    f32 waitMin;
    f32 waitMax;
    f32 waitLeft;
};

// Shows the frame of the angle a model part is seen from: the frames cover one sector of a turn, which
// repeats around it.
struct AngleFrameAnimator : MaterialAnimator {
    f32 phase;              // the angle of the first frame
    f32 sectorAngle;
    f32 frameAngle;
};

// Scrolls the texture coordinates.
struct ScrollAnimator : MaterialAnimator {
    f32 velocityU;          // per second
    f32 velocityV;
    f32 wrapU;              // the size of the image, which u wraps at
    f32 wrapV;
    f32 scaleU;             // multiplies velocityU (SetScrollScale)
    f32 scaleV;
};

// Moves the texture coordinates round a circle.
struct CircleAnimator : MaterialAnimator {
    f32 angularSpeed;       // radians per second
    f32 radius;
    f32 centerU;
    f32 centerV;
};

// A point of the triangle strip of an eye's surface, and its texture coordinates.
struct StripPoint {
    Vec3 pos;
    u32 flags;              // STRIP_POINT_FLAG_NO_TRIANGLE (material_animator.cpp): no triangle ends at this point
};
struct StripCoord {
    Point2 uv;
    u8 reserved[4];
};

// Moves an eye's pupil to where the line from its center to what it looks at (LinkRecord::eyeCenter and
// gazeTarget) crosses its surface (AimEyeAnimator). The limits are kept relative to the origin.
struct EyeAnimator : MaterialAnimator {
    f32 uOrigin;            // the coordinates of the pupil looking straight ahead
    f32 vOrigin;
    f32 uMin;
    f32 uMax;
    f32 vMin;
    f32 vMax;
    s32 count;              // the points of the surface's strip
    StripCoord* coords;
    StripPoint* points;
};

// Where the points of a strip are kept as its packet is built (BuildStripMeshPacket), for an animator
// that needs them; nothing is kept for a null one.
struct StripOutputs {
    s32* count;
    StripPoint** points;
    StripCoord** coords;
    StripOutputs() { FillMemory(this, 0, sizeof(*this)); }
};

// CrossfadeAnimator::mode.
enum CrossfadeMode {
    CROSSFADE_NONE = -1,    // none yet, so that SetCrossfadeMode starts any of the others afresh
    CROSSFADE_WAITING = 0,  // waits a random time at the ratio's share of the frames
    CROSSFADE_FORWARD = 1,  // plays forward to the last frame
    CROSSFADE_HELD = 2,     // holds on the last frame
    CROSSFADE_BACK = 3      // plays back to the ratio's share of the frames
};

// Moves two materials' frames together between a share of the way through (ratio) and the end.
struct CrossfadeAnimator : MaterialAnimator {
    f32 passTime;           // the seconds from the ratio's share of the frames to the last frame and back
    f32 waitMin;
    f32 waitMax;
    f32 noWaitChance;       // the chance, 0 to 1, that a wait is skipped
    s32 secondMaterialKey;
    MaterialCursor secondCursor;
    s32 frameCount;         // the larger of the two materials'
    s32 mode;               // CrossfadeMode
    f32 modeChangeTime;     // the game time the mode last changed at
    f32 wait;
    f32 rate;               // frames per second
    f32 framePosition;
    f32 ratio;
};

typedef char check_PacketCopy[sizeof(PacketCopy) == 0x10 ? 1 : -1];
typedef char check_AnimatorParams[sizeof(AnimatorParams) == 0x1C ? 1 : -1];
typedef char check_MaterialCursor[sizeof(MaterialCursor) == 0x1C ? 1 : -1];
typedef char check_Material[sizeof(Material) == 0x28 ? 1 : -1];

typedef char check_MaterialAnimator[sizeof(MaterialAnimator) == 0x2C ? 1 : -1];
typedef char check_FrameRunAnimator[sizeof(FrameRunAnimator) == 0x4C ? 1 : -1];
typedef char check_FramePingPongAnimator[sizeof(FramePingPongAnimator) == 0x4C ? 1 : -1];
typedef char check_RandomJumpAnimator[sizeof(RandomJumpAnimator) == 0x38 ? 1 : -1];
typedef char check_AngleFrameAnimator[sizeof(AngleFrameAnimator) == 0x38 ? 1 : -1];
typedef char check_ScrollAnimator[sizeof(ScrollAnimator) == 0x44 ? 1 : -1];
typedef char check_CircleAnimator[sizeof(CircleAnimator) == 0x3C ? 1 : -1];
typedef char check_EyeAnimator[sizeof(EyeAnimator) == 0x50 ? 1 : -1];
typedef char check_CrossfadeAnimator[sizeof(CrossfadeAnimator) == 0x78 ? 1 : -1];

#endif
