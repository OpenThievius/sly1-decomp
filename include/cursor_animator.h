// SPDX-License-Identifier: CC0-1.0
// Kind 0x21E3: cursor animators, objects that move a cursor (a frame index or a pair of coordinates)
// over a record (src/game/anim_record.cpp and effect_spawner.cpp). Each is read from the level stream
// by ReadAnimator: a type (1 to 8), an object of GetAnimatorSize(type) bytes on the heap whose table
// GetAnimatorMethods(type) is stored at +0 and the type at +8, then its load method with the 0x1C-byte
// block the stream holds. LoadScreenResources (anim_record.cpp) keeps the objects in g_cursorAnimators
// and each owns a record (AnimRecord) it binds with its bind method; StepAnimators calls the step
// method on them every frame.
//
// The 0x2C-byte base is the same for all eight tables: a frame stamp, the type, the id of the
// record, and a cursor (the animated position the object drives: a frame index, or a pair of
// texture coordinates). Each variant adds its own parameters after it. Written for this
// project from what the game's code does.
#ifndef CURSOR_ANIMATOR_H
#define CURSOR_ANIMATOR_H

#include "common.h"

struct CursorAnimator;
struct AnimRecord;
struct TextureTable;
struct PlacedObject;        // placed_object.h
struct ModelPartRequest;    // model_part_request.h

// The 0x1C bytes the load method reads from the stream (ReadBufferedStreamBytes(stream, 0x1C,
// block)). The words from 0x04 to 0x13 mean what each animator type's Load function makes of them.
struct AnimatorParams {
    s16 recordKey;          // 0x00: the record's key (LoadAnimatorBase)
    u16 flag;               // 0x02: nonzero sets bit 2 of the cursor's flags
    union {
        f32 runTimeMin;     // 0x04: types 1 and 2: the shortest run through the frames, in seconds (durMin)
        f32 jumpWaitMin;    // 0x04: type 3: the shortest wait between jumps (RandomJumpAnimator::waitMin)
        f32 phase;          // 0x04: type 4: the start phase, ANGLE_PHASE_RANDOM for a random one
        f32 crossfadeTime;  // 0x04: type 5: the seconds of a pass over the frames and back (CrossfadeAnimator::scale)
        f32 velocityU;      // 0x04: type 6: the scroll's speed along u (velU)
        f32 angularSpeed;   // 0x04: type 7: radians per second round the circle (omega)
        f32 uOrigin;        // 0x04: type 8: the coordinates' origin, u (uOffset)
    };
    union {
        f32 runTimeMax;     // 0x08: types 1 and 2: the longest run (durMax)
        f32 jumpWaitMax;    // 0x08: type 3: the longest wait between jumps
        s32 sectorCount;    // 0x08: type 4 (LoadAngleFrameAnimator): the sectors a full turn is divided into, read as unsigned
        f32 crossfadeWaitMin; // 0x08: type 5: the range a wait is drawn from (CrossfadeAnimator::lo)
        f32 velocityV;      // 0x08: type 6: the scroll's speed along v (velV)
        f32 radius;         // 0x08: type 7: the circle's radius
        f32 vOrigin;        // 0x08: type 8: the origin's v (vOffset)
    };
    union {
        f32 waitMin;        // 0x0C: types 1 and 2: the shortest wait after a run
        f32 crossfadeWaitMax; // 0x0C: type 5 (CrossfadeAnimator::hi)
        f32 wrapU;          // 0x0C: type 6: the size u wraps at
        f32 centerU;        // 0x0C: type 7: the circle's center, u
        f32 uLow;           // 0x0C: type 8: the low u limit (uMin keeps it relative to uOrigin)
    };
    union {
        f32 waitMax;        // 0x10: types 1 and 2: the longest wait after a run
        f32 noWaitChance;   // 0x10: type 5: the chance a wait is skipped (CrossfadeAnimator::limit, SetCrossfadeMode)
        f32 wrapV;          // 0x10: type 6: the size v wraps at
        f32 centerV;        // 0x10: type 7: the circle's center, v
        f32 uHigh;          // 0x10: type 8: the high u limit (uMax, likewise)
    };
    union {
        u16 startFrame;     // 0x14: types 1 to 3: the cursor's starting position (LoadFrameRunAnimator,
                            // LoadFramePingPongAnimator)
        s16 recordKey2;     // 0x14: type 5: the second record's key (LoadCrossfadeAnimator)
        f32 vLow;           // 0x14: type 8: the low v limit of the triangle (LoadTriangleAnimator)
    };
    f32 vHigh;              // 0x18: type 8: the high v limit, its only reader
};

struct Quad4;           // a quadword (shapes.h)

// The frames of one of an AnimRecord's sources (LoadScreenResources allocates them, a mesh's
// strips are its sources): the quadwords of one frame and the buffer of the frames, which
// BuildAnimRecordGifPackets sends to the GIF and a cursor's links point the mesh queue at when it
// moves (FlushCursors: value = frames + index * stride quadwords).
struct FrameSource {
    s32 stride;             // 0x00: the quadwords of one frame
    Quad4* frames;          // 0x04
};
// An entry of the mesh queue (g_meshQueueEntries, 0x4000 of them; texture_upload.cpp): SubmitMeshQueueEntry
// copies count quadwords from value to dst and, with a flag, marks the copy's GIF tags.
struct FrameTarget {
    s32 count;              // 0x00: the quadwords to copy
    s32 value;              // 0x04: where they come from
    union {
        struct QueuedGifTags* dst;  // 0x08: where they go (SubmitMeshQueueEntry)
        u8* dstAddr;                // 0x08: RemapMeshQueueValues moves the ones inside a range
    };
    s32 flag;               // 0x0C: or-ed into the first tag (SubmitMeshQueueEntry)
};
// The pool of mesh queue entries (in .bss): QueueMeshStrip and PrepareRangeRecord take the next
// one, up to MESH_QUEUE_CAPACITY.
#define MESH_QUEUE_CAPACITY 0x4000
struct FrameLink {
    FrameSource* src;       // 0x00
    FrameTarget* dst;       // 0x04
    FrameLink* next;        // 0x08
};

// AnimCursor::flags: what moving the cursor changes.
enum AnimCursorFlag {
    ANIM_CURSOR_FRAMES = 0x1,       // a frame index: FlushCursors points its links at the frame's data
    ANIM_CURSOR_COORDS = 0x2,       // a pair of texture coordinates
    ANIM_CURSOR_STREAM_FLAG = 0x4,  // set by the stream (AnimatorParams::flag)
};

// The animated position of an object (0x1C bytes at +0x10). SetCursorFrame (a frame index) and
// SetCursorCoords (a pair of coordinates) change it and link it into the list g_pendingCursors of the
// cursors to flush (g_lastPendingCursor is the list's first); FlushCursors flushes them at the end of
// the frame.
struct AnimCursor {
    s32 flags;              // 0x00: bit 0 frames, bit 1 coordinates, bit 2 set by the stream
    AnimRecord* record;     // 0x04: the record (null until it is bound)
    s32 frame;              // 0x08: the frame index
    f32 u;                  // 0x0C
    f32 v;                  // 0x10
    FrameLink* links;       // 0x14
    AnimCursor* next;       // 0x18: in the list to flush
};

// AnimRecord::maskC bit: the record is drawn in every camera area, whatever the camera's mask
// (a mesh's record: shared between instances, QueueMeshStrip).
#define ANIM_RECORD_ALL_AREAS 0x10000000

// What an animated image record draws (AnimRecord::kind), named by the GS set-up
// BuildAnimRecordGifPackets gives its frames (the game-facing use of each is not known).
enum AnimRecordKind {
    ANIM_RECORD_LAYERED = 0,        // three textured passes: the image, then two layers added over it
    ANIM_RECORD_DEPTH_GREATER = 1,  // textured, drawn only in front of what is there
    ANIM_RECORD_BLENDED = 2,        // textured, blended over what is there
    ANIM_RECORD_BRIGHTENED = 3,     // textured, the destination brightened by the source's alpha
    ANIM_RECORD_FOUR_PASS = 4,      // an image or plain pass, two alpha set-ups and a colored fan
    ANIM_RECORD_CONTEXT2 = 5,       // textured, in drawing context 2
    ANIM_RECORD_TEXTURED_A = 6,     // 6 to 8: textured like kind 1, without its depth test
    ANIM_RECORD_TEXTURED_B = 7,
    ANIM_RECORD_TEXTURED_C = 8,
    ANIM_RECORD_UNTEXTURED = 9,     // only the alpha and depth set-up
    ANIM_RECORD_FIXED_TEST = 10,    // textured, a fixed test and blend
};

// AnimRecord::flags: how its frames are blended and tested.
enum AnimRecordFlag {
    ANIM_RECORD_FLAG_ADDITIVE = 0x01,       // blends add the source (B = zero) instead of mixing
    ANIM_RECORD_FLAG_TEXTURED = 0x02,       // kind 4: its first pass is textured (and its fans too); a mesh's strips have texture coordinates
    ANIM_RECORD_FLAG_FAIL_RGB = 0x04,       // pixels failing the alpha test still write their RGB
    ANIM_RECORD_FLAG_OPAQUE = 0x08,         // no blending, a fixed test
    ANIM_RECORD_FLAG_INVERSE_BLEND = 0x10,  // the destination mixed over the source
    ANIM_RECORD_FLAG_NO_ALPHA_TEST = 0x20,  // every pixel fails the test, writing only the frame
};

// A record of g_animRecords (0x28 bytes each, LoadScreenResources reads them): FindAnimRecord finds one
// by its key. Its owner is the object that binds it. A model's strip names one as its mesh
// (ModelStrip::mesh): its kind picks the strip's packet builder, and its sources are the strips'
// frames (BuildStripMeshPacket, BuildLitStripMeshPacket, QueueMeshStrip).
struct AnimRecord {
    u8 kind;                // 0x00: AnimRecordKind
    u8 flags;               // 0x01: AnimRecordFlag bits
    s16 key;                // 0x02
    u8 color[4];            // 0x04: the tint, halved: into the uniforms of a range record that links it (BuildRangeRecordPacket), times each vertex's color of a mesh or vertex batch
    u8 gifColor[4];         // 0x08: halved into the GIF packet of a kind 4 record (BuildAnimRecordGifPackets)
    u32 maskC;              // 0x0C: a range record that links it is drawn when it has 0x10000000 or every bit of the camera's mask (RangeRecordMatchesKinds)
    s16 linkKey;            // 0x10: the key of the record a kind 0 record takes its third pass's textures from (BuildAnimRecordGifPackets)
    u8 reserved;            // 0x12
    u8 nelem;               // 0x13: the elements at 0x14
    TextureTable* elems;    // 0x14: nelem texture tables of 0x14 bytes (ReadTextureTable reads them)
    s32 sourceCount;        // 0x18: the number of sources at 0x1C
    FrameSource* sources;   // 0x1C: sourceCount sources
    s32 count;              // 0x20: frames (the first element's second word)
    CursorAnimator* owner;  // 0x24: the animator whose cursor gives the frame (findCursor)
};

struct CursorAnimatorMethods {
    void (*load)(CursorAnimator* self, const AnimatorParams* src); // 0x00: set up from the stream's block
    void (*bind)(CursorAnimator* self); // 0x04: bind the record (BindAnimatorRecord caches it)
    void (*step)(CursorAnimator* self, f32 dt); // 0x08: step; called every frame
    f32 (*getProgress)(CursorAnimator* self); // 0x0C: a value in [0, 1] (GetAnimatorZeroProgress: 0)
    void (*followObject)(CursorAnimator* self, PlacedObject* obj, ModelPartRequest* request); // 0x10: types 4 and 8
                            // (FollowObjectAngle, UpdateTriangleAnimatorCursor): the object and its part's draw
                            // request, from QueuePlacedObjectModelParts and QueueModelPartDraws
    AnimCursor* (*findCursor)(CursorAnimator* self, const AnimRecord* rec); // 0x14: the cursor of a record, or 0
    void (*getOutputs)(CursorAnimator* self, void** out); // 0x18: type 8: pointers to its outputs (GetTriangleOutputs);
                            // the model reader calls it as AnimatorBindFn, with three more arguments
    void* m07;              // 0x1C: 0 in all eight animators' tables; no code calls it
};

// The types of the table's slots, to define a table with.
typedef void (*AnimLoad)(CursorAnimator* self, const AnimatorParams* src);
typedef void (*AnimBind)(CursorAnimator* self);
typedef void (*AnimStep)(CursorAnimator* self, f32 dt);
typedef f32 (*AnimProgress)(CursorAnimator* self);
typedef void (*AnimFollow)(CursorAnimator* self, PlacedObject* obj, ModelPartRequest* request);
typedef AnimCursor* (*AnimFind)(CursorAnimator* self, const AnimRecord* rec);
typedef void (*AnimOutputs)(CursorAnimator* self, void** out);

// CursorAnimator::type: which table and size ReadAnimator gives it.
enum CursorAnimatorType {
    ANIMATOR_NONE = 0,              // the stream's "no animator"
    ANIMATOR_FRAME_RUN = 1,
    ANIMATOR_FRAME_PING_PONG = 2,
    ANIMATOR_RANDOM_JUMP = 3,
    ANIMATOR_ANGLE_FRAME = 4,
    ANIMATOR_CROSSFADE = 5,
    ANIMATOR_SCROLL = 6,
    ANIMATOR_CIRCLE = 7,
    ANIMATOR_TRIANGLE = 8,
};

// The base (0x2C bytes).
struct CursorAnimator {
    const CursorAnimatorMethods* methods; // 0x00
    f32 stamp;              // 0x04: g_gameTime when last stepped (ClaimAnimatorStep)
    s32 type;               // 0x08: 1 to 8, selects the table and the size
    s32 recordKey;          // 0x0C: the key of its record
    AnimCursor cursor;      // 0x10
};

// Type 1 (table g_frameRunAnimatorMethods, 0x4C bytes): runs through the frames, then waits.
struct FrameRunAnimator : CursorAnimator {
    f32 durMin;             // 0x2C: seconds for a run, from (durMin, durMax)
    f32 durMax;             // 0x30
    f32 waitMin;            // 0x34: seconds to wait after one
    f32 waitMax;            // 0x38
    f32 rate;               // 0x3C: frames per second
    f32 pos;                // 0x40: the frame, as a float
    f32 chosenWait;         // 0x44: the wait chosen at binding
    f32 wait;               // 0x48: what is left of it
};

// Type 2 (g_framePingPongAnimatorMethods, 0x4C): the same, forwards and back.
struct FramePingPongAnimator : CursorAnimator {
    f32 durMin;             // 0x2C
    f32 durMax;             // 0x30
    f32 waitMin;            // 0x34
    f32 waitMax;            // 0x38
    f32 rate;               // 0x3C
    f32 pos;                // 0x40
    f32 chosenWait;         // 0x44
    f32 wait;               // 0x48
};

// Type 3 (g_randomJumpAnimatorMethods, 0x38): jumps to a random other frame after a random wait.
struct RandomJumpAnimator : CursorAnimator {
    f32 waitMin;            // 0x2C
    f32 waitMax;            // 0x30
    f32 wait;               // 0x34
};

// Type 4 (g_angleFrameAnimatorMethods, 0x38): the frame follows the angle of
// another object (followObject).
struct AngleFrameAnimator : CursorAnimator {
    f32 phase;              // 0x2C: from the stream, or random when it is the largest float
    f32 sector;             // 0x30: 2 pi over the stream's count
    f32 step;               // 0x34: sector over the number of frames
};

// Type 6 (g_scrollAnimatorMethods, 0x44): scrolls the coordinates.
struct ScrollAnimator : CursorAnimator {
    f32 velU;               // 0x2C
    f32 velV;               // 0x30
    f32 wrapU;              // 0x34
    f32 wrapV;              // 0x38
    f32 mulU;               // 0x3C: 1.0 at setup (SetScrollScale sets both)
    f32 mulV;               // 0x40
};

// Type 7 (g_circleAnimatorMethods, 0x3C): moves the coordinates on a circle.
struct CircleAnimator : CursorAnimator {
    f32 omega;              // 0x2C: radians per second
    f32 radius;             // 0x30
    f32 centerU;            // 0x34
    f32 centerV;            // 0x38
};

// A point of the triangle strip a type 8 animator follows (0x10 bytes; UpdateTriangleAnimatorCursor).
struct StripPoint {
    f32 x, y, z;            // 0x00
    u32 flags;              // 0x0C: 0x8000, no triangle ends at this point
};
// The texture coordinates of a point of the strip (0xC bytes; UpdateTriangleAnimatorCursor reads u and v).
struct StripCoord {
    f32 u, v;               // 0x00
    u8 reserved[4];         // 0x08
};

// Type 8 (g_triangleAnimatorMethods, 0x50): the coordinates of the point where a segment between two objects
// crosses a triangle strip (followObject, UpdateTriangleAnimatorCursor), offset and clamped.
struct TriangleAnimator : CursorAnimator {
    f32 uOffset;            // 0x2C: subtracted from 1 - u
    f32 vOffset;            // 0x30
    f32 uMin;               // 0x34
    f32 uMax;               // 0x38
    f32 vMin;               // 0x3C
    f32 vMax;               // 0x40
    s32 count;              // 0x44: the strip's points; getOutputs returns the addresses of these three
    StripCoord* coords;     // 0x48
    StripPoint* points;     // 0x4C
};

// The modes of a crossfade animator (CrossfadeAnimator::mode).
enum CrossfadeMode {
    CROSSFADE_WAITING = 0,  // waits a random delay at the ratio's share of the frames
    CROSSFADE_FORWARD = 1,  // plays forward to the last frame
    CROSSFADE_HELD = 2,     // holds on the last frame
    CROSSFADE_BACK = 3      // plays back to the ratio's share of the frames
};

// Type 5 (g_crossfadeAnimatorMethods, 0x78): fades between two records (frames in, frames out) with a mode.
struct CrossfadeAnimator : CursorAnimator {
    f32 scale;              // 0x2C
    f32 lo;                 // 0x30
    f32 hi;                 // 0x34
    f32 limit;              // 0x38
    s32 recordKey2;         // 0x3C: the key of the second record
    AnimCursor cursor2;     // 0x40
    s32 count;              // 0x5C: the larger of the two records' frames
    s32 mode;               // 0x60: -1 at binding, then a CrossfadeMode (SetCrossfadeMode)
    f32 modeChangeTime;     // 0x64: g_gameTime when the mode last changed
    f32 level;              // 0x68
    f32 step;               // 0x6C
    f32 pos;                // 0x70
    f32 ratio;              // 0x74
};

typedef char check_AnimatorParams[sizeof(AnimatorParams) == 0x1C ? 1 : -1];
typedef char check_AnimCursor[sizeof(AnimCursor) == 0x1C ? 1 : -1];
typedef char check_AnimRecord[sizeof(AnimRecord) == 0x28 ? 1 : -1];

typedef char check_CursorAnimator[sizeof(CursorAnimator) == 0x2C ? 1 : -1];
typedef char check_FrameRunAnimator[sizeof(FrameRunAnimator) == 0x4C ? 1 : -1];
typedef char check_FramePingPongAnimator[sizeof(FramePingPongAnimator) == 0x4C ? 1 : -1];
typedef char check_RandomJumpAnimator[sizeof(RandomJumpAnimator) == 0x38 ? 1 : -1];
typedef char check_AngleFrameAnimator[sizeof(AngleFrameAnimator) == 0x38 ? 1 : -1];
typedef char check_ScrollAnimator[sizeof(ScrollAnimator) == 0x44 ? 1 : -1];
typedef char check_CircleAnimator[sizeof(CircleAnimator) == 0x3C ? 1 : -1];
typedef char check_TriangleAnimator[sizeof(TriangleAnimator) == 0x50 ? 1 : -1];
typedef char check_CrossfadeAnimator[sizeof(CrossfadeAnimator) == 0x78 ? 1 : -1];

#endif
