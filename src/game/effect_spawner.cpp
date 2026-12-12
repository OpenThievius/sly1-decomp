// SPDX-License-Identifier: CC0-1.0
// The file from 0x1549C8 to 0x15AAE0 (its .rodata from 0x24A120, its .data from 0x261F70): the
// effect spawner (class 0x50) and its spawn helpers, the member objects (classes 0x77 to 0x7A)
// and their delayed messages, the crossfade animator, the color fade, the object gathering by
// id and the scaling volume (class 0x60). Its start is exact; it ends where the object cycler
// begins (object_cycler.cpp), a cut by role only, which that file's head explains. The spawner
// and the member objects share the spawn record and its helpers, so they are not cut apart; the
// smaller groups after them could be files of their own. Its name is ours, after its largest
// family, the effect spawner, whose spawn record the member objects share.
#include "common.h"
#include "class_id.h"
#include "oscillator.h"
#include "game_clock.h"
#include "screen_element.h"
#include "asm_functions.h"
#include "effect_spawner.h"
#include "liquid_volume.h"
#include "switched_collider.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "look_source.h"
#include "asm_func.h"
#include "system.h"
#include "effect_owner.h"
#include "effect.h"
#include "shapes.h"
#include "active_set_solver.h"
#include "list_iter.h"
#include "particle_chunk.h"
#include "particle_system.h"
#include "transform_object.h"
#include "object_group.h"
#include "cursor_animator.h"
#include "object_cycler.h"
#include "scaling_volume.h"
#include "world.h"
#include "globals.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "base_object.h"
#include "packet_writer.h"
#include "font.h"
#include "render_frame.h"
#include "text_reader.h"
#include "text_box_layout.h"
#include "scope_marker.h"
#include "object_finder.h"
#include "list_walk.h"
#include "playing_sound.h"
#include "functions/active_set_solver.h"
#include "functions/anim_record.h"
#include "functions/collider.h"
#include "functions/display.h"
#include "functions/effect.h"
#include "functions/font.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_cycler.h"
#include "functions/on_off_object.h"
#include "functions/path_curve.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pose_source.h"
#include "functions/render_frame.h"
#include "functions/script_builtins.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/system_calls.h"
#include "functions/texture_upload.h"
#include "functions/particle_system.h"
#include "functions/collider_span.h"
#include "functions/text_format.h"
#include "functions/world.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/game_progress.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/vif_writer.h"
#include "delayed_message_body.h"
#include "math_constants.h"

// The message SendPointEventToWorldListener sends (kind 12): a point and a float.
struct PointEventMessage {
    s32 kind;
    u8 pad0[0x20 - 4];
    Quad16 q;
    s32 zero;
    f32 f;
    u8 pad1[0x50 - 0x38];
};

struct SpawnSetup {
    sptr out[4];
    s32 flag;
    s32 pad[3];
    sptr pair[2];
    u8 tail[0x18];
};

struct SpawnerLinkedObject { u8 pad00[0x18]; void* target; u8 pad1C[0x18]; s32 value; };

struct EffectOwnerSlot { s32* particleOwnerCache; s32* effectOwnerCache; void* ownerArgument; };

struct SpawnSpan {
    f32 lo;
    f32 hi;
};

// The angles of a ring spawn (InitSpawnRing): spawns go round a ring of slots, ring after ring
// across the span.
struct SpawnRing {
    s32 count;              // 0x00: the slots of one ring
    f32 ringStep;           // 0x04: the angle from one ring to the next, across the span
    f32 slotAngle;          // 0x08: the angle from one slot to the next, round the ring
    f32 firstRing;          // 0x0C: the first ring's angle, half a step into the span
    f32 startAngle;         // 0x10: the random angle of each ring's first slot
};

// The spawn message BroadcastSpawnAtPoint sends each record member (a SpawnMessage's first words).
struct BroadcastMessage {
    s32 flags;              // 0x00: SpawnMessageFlag
    u8 pad0[0x1C];
    Quad16 point;           // 0x20: SPAWN_MESSAGE_POINT
    f32 scale;              // 0x30: SPAWN_MESSAGE_EFFECT_SCALE
    f32 percent;            // 0x34
    void* found2;           // 0x38: SPAWN_MESSAGE_FOUND
    u8 pad1[0xC];
};

struct __attribute__((aligned(16))) SpawnBlock { Quad16 q[8]; };
struct __attribute__((aligned(16))) SpawnTail { Quad16 q[4]; };

// An EffectSpawnerRecord as SpawnEffectsAt fills it: the shape's point (0x20) and direction (0x60), the
// placement block (0xA0), the effect mode and the tail from the effect kind on (0x1B0).
struct __attribute__((aligned(16))) SpawnRecord { u8 pad0[0x20]; Quad16 point; u8 pad1[0x30]; Quad16 direction; u8 pad2[0x30]; SpawnBlock block; s32 effectMode; u8 pad3[0x8C]; SpawnTail tail; u8 pad4[0x10]; };

struct EmptyMessage { u8 data[0x50]; };

// A slot 27 message every word of which the sender gives: SlotMessage's layout (object_message.h).
struct TwoVectorMessage {
    s32 kind;               // 0x00
    s32 owner;              // 0x04
    u8 pad0[8];
    Quad16 firstVector;     // 0x10
    Quad16 secondVector;    // 0x20
    f32 scale;              // 0x30
    f32 radius;             // 0x34
    u8 pad1[0x50 - 0x38];
};

// A message held back by SendMessageAfterDelay (a slot of the world's pool at +0x1BD0, in its
// list at +0x1BDC, linked at +0x64): the receiver, the 0x50-byte message, the time it is due.
struct QueuedDelayedMessage { void* owner; u8 pad0[0xC]; DelayedMessageBody body; f32 due; u8 link[8]; /* 0x64: the link in World::delayedMessages */ };

struct MemberTargetObject {
    u8 pad0[0x18];
    void* target;
    u8 pad1[0x20 - 0x1c];
    s32 f20;
    u8 pad2[0x34 - 0x24];
    s32 value;
    u8 pad3[0x7c - 0x38];
    MemberTargetObject* f7c;
};

// The frame DrawScalingVolume builds: the uniform scale about the origin, the placed object's
// transform, and their product, which is copied back over the transform and drawn.
struct ScaledDrawFrame { Quad16 scale[4]; Quad16 transform[4]; u8 pad2[0x10]; Quad16 product[4]; };

struct ScreenFillPacket { u8 buf[0x2C0]; s32 value; };

// The color UpdateColorFade blends, word-aligned, and its request: DeferredRequest's layout
// with that color at +0x60 (DeferredRequest's Rgba4 would copy it unaligned).
struct __attribute__((aligned(4))) FadeColor { u8 c[4]; };
struct FadeEffectRequest { void* fn; f32 f; s32 mode; u8 pad[0x54]; FadeColor col; u8 pad2[0x1C]; };

// A link of a kind 3 spawn record as AddRangeEntry writes it (SpawnLink and SpawnSegment read it): the
// ids of its two end objects, the widths and radii at those ends (ChooseSpawnPosition).
struct RangeEntry {
    s32 fromId;             // 0x00
    s32 toId;               // 0x04
    f32 widthStart;         // 0x08
    f32 widthEnd;           // 0x0C
    f32 radiusStart;        // 0x10
    f32 radiusEnd;          // 0x14
    u8 pad0[0x10];
};

struct RangeEmitter {
    s32 kind;
    u8 pad0[0xC];
    s32 count;
    RangeEntry* entries;
};

// A class descriptor's first two words (ClassHead, base_object.h): its parent's descriptor and its
// class id, which IsClassOfKind walks up.
struct ClassKindNode { ClassKindNode* parent; s32 id; };

// The spawn record (SpawnRecord above, 0x200 bytes) as InitSpawnRecord fills it: nine vectors,
// an effect's spawn block (EffectSpawnData, the block SpawnBlock is a view of) and a table of thirteen
// quadwords.
struct SpawnVectors {
    Quad16 q[9];
};
struct SpawnTable {
    Quad16 q[13];
};
struct SpawnRecordParts {
    s32 uses;               // 0x00: EffectSpawnerRecord::uses
    SpawnVectors vectors;   // 0x10
    EffectSpawnData block;  // 0xA0
    SpawnTable table;       // 0x120
    u8 pad1F0[0x200 - 0x1F0];
};
typedef char check_SpawnRecordParts[sizeof(SpawnRecordParts) == 0x200 ? 1 : -1];

struct SpawnCurve;
typedef void (*CurveEvalFn)(SpawnCurve* self, f32 t, Vec4* pos, Vec4* dir);
struct SpawnCurveClass { u8 pad0[8]; CurveEvalFn eval; };
struct SpawnCurve {
    SpawnCurveClass* desc;  // 0x00
    u8 pad04[8];
    s32 count;              // 0x0C
    u8 pad10[4];
    f32* lengths;           // 0x14
};

// A piece of a ring of segments between two objects: the radii at its ends and its length.
struct SpawnSegment {
    u8 pad00[8];
    f32 widthStart;         // 0x08: the width at the segment's first end
    f32 widthEnd;           // 0x0C: the width at the segment's second end
    f32 radiusStart;        // 0x10: the radius points are placed at around the first end
    f32 radiusEnd;          // 0x14: and around the second
    PlacedObject* from;     // 0x18
    PlacedObject* to;       // 0x1C
    f32 distance;           // 0x20: the distance between the two end objects
    f32 len;                // 0x24
};

struct SpawnTriangle {
    s32 v[3];               // 0x00
    f32 area;               // 0x0C
};

struct SpawnMesh {
    u8 pad00[4];
    Vec4* verts;            // 0x04
    s32 count;              // 0x08
    SpawnTriangle* tris;    // 0x0C
    Vec4* normals;          // 0x10
    f32 area;               // 0x14
};

// A range a random float is drawn from.
struct SpawnRange {
    f32 lo;
    f32 hi;
};

struct SpawnShape {
    s32 kind;               // 0x00
    u8 pad04[0xC];
    union {
        Vec4 point;        // 0x10
        struct {
            f32 lo[4];      // 0x10
            f32 hi[4];      // 0x20
        } box;
        SpawnCurve* curve;  // 0x10
        struct {
            s32 count;      // 0x10
            SpawnSegment* segs; // 0x14
            f32 len;        // 0x18
        } ring;
        SpawnMesh mesh;     // 0x10
    };
    u8 pad30[0x40 - 0x30];
    s32 mode;               // 0x40
    u8 pad44[0x50 - 0x44];
    Vec4 dir;               // 0x50
    SpawnRange jitter;      // 0x60
    u8 pad68[4];
    void* anchor;           // 0x6C
};

struct AnchoredSpawn {
    u8 pad00[0x6C];
    PlacedObject* anchor;   // 0x6C: the object whose frame the spawn is given in
    s32 mode;               // 0x70: 1, 2 and 3 take less of the anchor's motion
};

// The placement part of a spawn record (its spawn block at 0xA0, EffectSpawnData) as
// ChooseSpawnDirectionAndLifetime reads it: each spawn's velocity is a direction on the rings
// about the shape's axis (ComputeSpawnRingDirection) at a random speed.
struct SpawnPlacement {
    SpawnSpan speed;        // 0x00: the range of the velocity's length
    f32 flatten;            // 0x08: scales the velocity's z before it is turned to the axis
    u8 pad0C[0x44 - 0x0C];
    SpawnSpan ringSpan;     // 0x44: the angles from the axis the rings spread over (InitSpawnRing)
    s32 ringSize;           // 0x4C: the slots of one ring, 0 for one per spawn
    f32 jitter;             // 0x50: the share of a ring step and a slot each direction is moved by at random
    f32 life;               // 0x54: how long each spawn lives: added to its start time for its end
    SpawnRange travelTime;  // 0x58: the time the position is moved along the velocity before the spawn starts
    SpawnRange age;         // 0x60: how long before now it started (spawns born already partly through their life)
};
typedef char check_SpawnPlacement[sizeof(SpawnPlacement) == 0x68 ? 1 : -1];

// A spawn record as GenerateSpawnArrays reads it: its shape (with the anchor it is given in at
// 0x7C) from 0x10 and its placement from 0xA0.
struct SpawnArraysRecord {
    u8 pad00[0x10];
    union {
        SpawnShape shape;           // 0x10
        AnchoredSpawn anchored;     // 0x10
        u8 pad10[0xA0 - 0x10];
    };
    SpawnPlacement placement;       // 0xA0
};
typedef char check_SpawnArraysRecord[sizeof(SpawnArraysRecord) == 0x110 ? 1 : -1];

// One target of a spawn record at 0x24 (0x28 bytes): two ids, the objects they name, and the
// distance between those objects with the weight made of it.
struct SpawnLink {
    s32 ids[2];             // 0x00
    f32 widthStart;         // 0x08: the width at the first object
    f32 widthEnd;           // 0x0C: the width at the second object
    u8 pad10[0x18 - 0x10];
    PlacedObject* objs[2];  // 0x18
    f32 distance;           // 0x20
    f32 weight;             // 0x24
};

struct SpawnTargetRecord {
    u8 pad00[0x10];
    s32 kind;               // 0x10
    u8 pad14[0x20 - 0x14];
    s32 count;              // 0x20
    SpawnLink* links;       // 0x24
    f32 total;              // 0x28
    u8 pad2C[0x120 - 0x2C];
    s32 effectMode;         // 0x120: EffectSpawnerRecord::effectMode; the member's id is looked up while it is 0
    u8 pad124[0x188 - 0x124];
    s32 targetId;           // 0x188: the id of the target object
    MemberTargetObject* targetObject; // 0x18C: the object the id names
};

struct SpawnTargetOwner { u8 pad00[0x14]; void* world; };

// The list link of the spawners that feed a shared spawner (EffectSpawner::feeders).
#define FEEDER_LINK_OFFSET offsetof(EffectSpawner, feederLink)
// The particles one chunk of a particle owner holds.
#define PARTICLES_PER_CHUNK 0x2C

// The kinds of spawn shape (EffectSpawnerRecord::kind, ChooseSpawnPosition).
enum SpawnShapeKind { SHAPE_POINT, SHAPE_BOX, SHAPE_CURVE, SHAPE_SEGMENTS, SHAPE_MESH };
// How a shape gives each spawn's direction (SpawnShape::mode).
enum SpawnDirectionMode {
    DIR_FIXED,              // the shape's direction
    DIR_AWAY_FROM_POINT,    // from the shape's direction taken as a point to the spawn point
    DIR_ALONG_SHAPE,        // along the curve or segment
    DIR_ACROSS_SHAPE,       // across it: its tangent crossed with the shape's direction
    DIR_FROM_CAMERA,        // the shape's direction turned with the camera
    DIR_MESH_NORMAL         // the mesh's normal at the point
};
// How an effect spawner paces its spawns (EffectSpawner::mode; -1 until StartEffectSpawner picks).
enum SpawnerMode {
    SPAWNER_UNSET = -1,
    SPAWNER_STEADY,         // rate spawns a second
    SPAWNER_KEEP_COUNT,     // tops the live particles or effects up to targetCount
    SPAWNER_BURST,          // rate spawns at once, then a new rate (the next burst's count)
    SPAWNER_BURST_RATE      // rate (60 times a value of rateRange) * dt a frame: that value a frame at 60 frames a second, until a hold or a stop
};
// How much of the anchor's (the record's target's) motion a spawn takes
// (EffectSpawnerRecord::anchorMotionMode, ConvertSpawnToAnchorSpace, GenerateSpawnSetupPair).
enum AnchorMotionMode {
    ANCHOR_MOTION_AT_ANCHOR = 0,    // turned, plus the anchor's velocity and spin at its own position
    ANCHOR_MOTION_AT_POINT = 1,     // turned, plus the anchor's velocity and spin at the spawn point
    ANCHOR_MOTION_TURN_ONLY = 2,    // turned with the anchor only
    ANCHOR_MOTION_NONE = 3          // the velocity left as generated (only the position is carried)
};

extern s32 g_binocucomScreenState;
extern u8 g_classDescriptorTable[];
extern SpawnTable g_spawnRecordDefaults;
extern s32 g_surfaceContactSounds[74];
extern f32 g_spawnScaleRatioRange[2];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
void ComputeChainedWorldFrame(MemberObject* self, Vec4* pos, Mat3* rot);
void FillVelocityStep(void* out, LookSource* src);

// This file's functions, declared ahead of their first use.
s32 IsEffectSpawnerHeld(EffectSpawner* self);
void HoldEffectSpawnerFor(EffectSpawner* self, f32 f);
void StopEffectSpawner(EffectSpawner* self);
void InheritFlaggedAncestorValue(EffectSpawner* self);
void RandomizeEffectSpawnerRate(EffectSpawner* self);
EffectSpawnerRecord* GetOwnSpawnRecord(EffectSpawner* self, s32 mode);
void ResolveSpawnRecordTargets(SpawnTargetRecord* rec, SpawnTargetOwner* owner);
void AddRangeEntry(RangeEmitter* self, s32 fromId, s32 toId, f32 radiusStart, f32 widthStart, f32 radiusEnd, f32 widthEnd, void* owner);
void SpawnEffectsFromRecord(s32 count, EffectSpawnerRecord* rec, void* slot);
void SpawnEffectsAt(Quad16* self, Quad16* direction, s32 count, SpawnTail* tail, SpawnBlock* block, s32 effectOwnerCache, s32 ownerArgument);
void HandleSpawnMessage(void* self, void* body);
void SetCrossfadeMode(CrossfadeAnimator* self, s32 mode);
void RemoveObjectNodeFromWorld(WorldObjectNode* self);

// An EffectOwnerSlot held as words and cleared when made: the caches and argument a spawn hands on.
struct SpawnOwnerSlot { s32 particleOwnerCache; s32 effectOwnerCache; s32 ownerArgument; SpawnOwnerSlot() { FillMemory(this, 0, sizeof(*this)); } };

// A walk of a list that RemoveFromList keeps valid: the frame is pushed on g_activeListFrames
// (list_iter.h) and each step reads the next item through the link.
template <class T> struct NextInList {
    static T* Of(ListFrame* it)
    {
        T* obj = *(T**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// Fills a new 0x200-byte spawn record with its defaults: one user, a point shape with the unit x
// direction, the default spawn block and the default table (LoadEffectSpawner).
// The vectors and the block are function-local statics with brace initializers, set up on the
// first call (some of their vectors are copies of global vectors).
void InitSpawnRecord(void* mem)
{
    SpawnRecordParts* self = (SpawnRecordParts*)mem;
    static SpawnVectors vectors = { {
        { { 0, 0, 0, 0 } }, *(Quad16*)&g_zeroVector, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } },
        *(Quad16*)&g_unitXVector, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, *(Quad16*)&g_zeroVector
    } };
    static EffectSpawnData block = {
        { 750.0f, 750.0f, 1.0f }, { 0.0f, 0.0f, -1500.0f }, { -1.0f, 0.0f, 0.0f }, *(Quad16*)&g_unitZVector, 0, 0.0f, 0.0f, 200,
        { 1.0f, 1.0f, 0.0f }, { { 0, 0, 0, 0 } }, { 1.0f, 0.0f, -1.0f }
    };
    FillMemory(self, 0, sizeof(*self));
    self->uses = 1;
    self->vectors = vectors;
    self->block = block;
    self->table = g_spawnRecordDefaults;
}

// Initializes the placed object and puts every id and counter at its unset value (-1), with both
// rate bounds at 10 and the feeder list linked through FEEDER_LINK_OFFSET.
void InitEffectSpawner(EffectSpawner* self)
{
    InitPlacedObject(self);
    self->remaining = -1;
    self->rateMax = 10.0f;
    self->targetId = -1;
    self->objectId = -1;
    self->hitMarkId = -1;
    self->colliderId = -1;
    self->linkSourceId = -1;
    self->mode = SPAWNER_UNSET;
    self->rateMin = 10.0f;
    self->heldUntil = -1.0f;
    self->sharedId = -1;
    SetListLinkOffset(&self->feeders, FEEDER_LINK_OFFSET);
}

struct MeshTriangle {
    s32 corner[3];          // 0x00
    f32 area;               // 0x0C
};
struct MeshData {
    s32 vertexCount;        // 0x00
    Vec4* vertices;         // 0x04
    s32 triangleCount;      // 0x08
    MeshTriangle* triangles; // 0x0C
    Vec4* normals;          // 0x10
    f32 totalArea;          // 0x14
    u8 pad18[0x20 - 0x18];
    Vec4 extent;           // 0x20
};

// Reads a mesh for spawning on its surface from the stream: the vertices, then each triangle with
// its three vertex indexes and area (summed, so ChooseSpawnPosition can pick a triangle by area),
// and gives each vertex the unit sum of its triangles' normals.
void ReadSpawnMesh(void* meshArg, void* streamArg)
{
    MeshData* mesh = (MeshData*)meshArg;
    BufferedStream* stream = (BufferedStream*)streamArg;
    s32 i;
    // The vertices, each with a zeroed normal to sum into.
    mesh->vertexCount = ReadBufferedU16(stream);
    mesh->vertices = (Vec4*)AllocateFrontMemory(mesh->vertexCount * sizeof(Vec4));
    mesh->normals = (Vec4*)AllocateZeroedFrontMemory(mesh->vertexCount * sizeof(Vec4));
    for (i = 0; i < mesh->vertexCount; i++) {
        ReadBufferedVector3(stream, &mesh->vertices[i]);
    }
    // The triangles: each adds its area to the total and its face normal to its corners'.
    mesh->triangleCount = ReadBufferedU16(stream);
    mesh->triangles = (MeshTriangle*)AllocateFrontMemory(mesh->triangleCount * sizeof(MeshTriangle));
    mesh->totalArea = 0.0f;
    for (s32 index = 0; index < mesh->triangleCount; index++) {
        MeshTriangle* tri = &mesh->triangles[index];
        for (i = 0; i < 3; i++) {
            tri->corner[i] = ReadBufferedU16(stream);
        }
        tri->area = ReadBufferedFloat(stream);
        mesh->totalArea = mesh->totalArea + tri->area;
        u128 first = Vu0::Q(mesh->vertices[tri->corner[0]]);
        u128 edge1 = Vu0::Sub(Vu0::Q(mesh->vertices[tri->corner[1]]), first);
        u128 edge2 = Vu0::Sub(Vu0::Q(mesh->vertices[tri->corner[2]]), first);
        u128 normal = Vu0::Cross(edge1, edge2);
        for (i = 0; i < 3; i++) {
            Vec4* sum = &mesh->normals[tri->corner[i]];
            Vu0::Q(*sum) = Vu0::Add(Vu0::Q(*sum), normal);
        }
    }
    // The extent, then each vertex normal made unit length.
    ReadBufferedVector3(stream, &mesh->extent);
    for (i = 0; i < mesh->vertexCount; i++) {
        Vu0::Q(mesh->normals[i]) = Vu0::NormalizeOr(Vu0::Q(mesh->normals[i]), Vu0::Q(g_unitZVector));
    }
}

// Reads a source byte and count words from the stream, keeping the first 32 at most.
void ReadCappedWordList(CappedWordList* self, s32 count, void* owner, void* streamArg)
{
    BufferedStream* stream = (BufferedStream*)streamArg;
    // At most 32 are kept.
    s32 limit = 31;
    s32 cap = (limit < count) ? 32 : count;
    self->cap = cap;
    self->items = (U32P*)AllocateFrontMemory(cap * sizeof(U32P));
    self->source = ReadBufferedU8(stream);
    for (s32 i = 0; i < count; i++) {
        U32P word;
        word.v = ReadBufferedU32(stream);
        if (i < self->cap) {
            self->items[i] = word;
        }
    }
}

// Load (slot 10): allocates and fills in a default spawn record, loads the placed
// object, then an optional path curve (index byte, -1 for none), a mesh for a mesh shape and the
// capped list of ids.
void LoadEffectSpawner(EffectSpawner* self, BufferedStream* stream)
{
    void* mem = AllocateFrontMemory(sizeof(EffectSpawnerRecord));
    self->rec = (EffectSpawnerRecord*)mem;
    InitSpawnRecord(mem);
    LoadPlacedObject(self, stream);
    s32 curveIndex = ReadBufferedS8(stream);
    if (curveIndex != -1) {
        PathCurve* curve = CreatePathCurve(curveIndex);
        self->rec->keyCurve = curve;
        void (*read)(PathCurve* self, BufferedStream* stream) = curve->vt->read;
        if (read != 0) {
            read(curve, stream);
        }
    }
    // A mesh shape's mesh takes the curve's place in the record.
    if (self->rec->kind == SHAPE_MESH) {
        ReadSpawnMesh(&self->rec->keyCurve, stream);
    }
    s32 idCount = ReadBufferedU16(stream);
    if (idCount != 0) {
        EffectSpawnerRecord* own = GetOwnSpawnRecord(self, 1);
        ReadCappedWordList(&own->streamIds, idCount, self, stream);
    }
}

// Copies the placed object and counts one more user on the shared spawn record.
void CopyEffectSpawner(EffectSpawner* self, EffectSpawner* src)
{
    CopyPlacedObject(self, src);
    self->rec->uses++;
}

// Calls slot 15 with the record's target, which looks like making the spawner a child of it.
void ReparentEffectSpawnerToSource(EffectSpawner* self)
{
    self->desc->reparent(self, self->rec->target);
}

// Post-load (slot 15): finds the objects the spawner names by id (its target, the two ends, a
// kind 3 object, and an object to take the target and link count from), stores them in its own
// record and queues ReparentEffectSpawnerToSource when it has a target; then resolves the record's
// own targets.
void ResolveEffectSpawnerLinks(EffectSpawner* self)
{
    PostLoadPlacedObject(self);
    // The spawner needs its own copy of the record when it names any object by id, when the
    // record is a ring of segments, or when it is a particle record with a member id.
    if (self->firstIds != -1 || self->hitMarkId != -1 || self->linkSourceId != -1 || self->colliderId != -1
        || self->rec->kind == SHAPE_SEGMENTS || (self->rec->effectMode == 0 && self->rec->memberId != -1)) {
        EffectSpawnerRecord* own = GetOwnSpawnRecord(self, 1);
        if (self->targetId != -1) {
            SpawnerLinkedObject* target = (SpawnerLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->targetId, self);
            own->target = (BaseObject*)target;
            if (target != 0) AppendQueuedCall(self->world, (void*)ReparentEffectSpawnerToSource, self, 0, 0);
        }
        if (self->objectId != -1) {
            own->found[0] = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->objectId, self);
        }
        if (self->hitMarkId != -1) {
            own->found[1] = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->hitMarkId, self);
        }
        if (self->colliderId != -1) {
            SpawnerLinkedObject* kind3 = (SpawnerLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->colliderId, self);
            if (IsObjectOfKind((BaseObject*)kind3, CLASS_COLLIDER) != 0) own->found[2] = (BaseObject*)kind3;
        }
        if (self->linkSourceId != -1) {
            SpawnerLinkedObject* source = (SpawnerLinkedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->linkSourceId, self);
            own->linkCount = source->value;
            own->target = (BaseObject*)source->target;
        }
    }
    ResolveSpawnRecordTargets((SpawnTargetRecord*)self->rec, (SpawnTargetOwner*)self);
}

// Start (slot 16): picks the spawn mode when it is unset, its first rate (a burst spawner may start held:
// stopped when triggered, else held for a while by chance), the wrap margin and rate scale from
// the record's box and, with a shared id, finds or makes the spawner of that id and joins its list.
void StartEffectSpawner(EffectSpawner* self)
{
    StartPlacedObject(self);
    if (self->rec->effectKind != -1)
        self->rec->effectMode = 1;
    // Bursts when it has a chance of a hold (or is triggered), keeps a count alive when it has a target
    // count, else spawns at a steady rate.
    if (self->mode == SPAWNER_UNSET) {
        if (self->chance != 0.0f || self->triggered != 0)
            self->mode = SPAWNER_BURST_RATE;
        else if (self->targetCount != 0.0f)
            self->mode = SPAWNER_KEEP_COUNT;
        else
            self->mode = SPAWNER_STEADY;
    }
    switch (self->mode) {
    case SPAWNER_BURST:
        self->nextRateTime = TIME_NEVER;
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
        if (self->triggered != 0)
            StopEffectSpawner(self);
        else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance)
            HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
        break;
    case SPAWNER_BURST_RATE:
        self->nextRateTime = TIME_NEVER;
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi) * 60.0f;
        if (self->triggered != 0)
            StopEffectSpawner(self);
        else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance)
            HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
        break;
    case SPAWNER_STEADY:
    case SPAWNER_KEEP_COUNT:
        self->nextRateTime = 1.0f;
        self->rateInterval = 1.0f;
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
        break;
    }
    self->rateScale = 1.0f;
    // A box spawner (kind 1): the wrap margin from its largest side, and a rate scaled by its
    // volume (by its cross-section when it has no target count).
    EffectSpawnerRecord* rec = self->rec;
    if (rec->kind == SHAPE_BOX) {
        f32* box = rec->box;
        if (self->targetId != -1) {
            f32 dx = __builtin_fabsf(box[4] - box[0]);
            f32 dy = __builtin_fabsf(box[5] - box[1]);
            f32 dz = __builtin_fabsf(box[6] - box[2]);
            f32 largest = dy < dx ? (dz >? dx) : (dz >? dy);
            self->margin = largest * 0.5f;
        }
        if (self->scaleByVolume != 0) {
            if (self->targetCount != 0.0f)
                self->rateScale = (box[4] - box[0]) * (box[5] - box[1]) * (box[6] - box[2]) * 1e-6f;
            else
                self->rateScale = (box[5] - box[1]) * (box[6] - box[2]) * 1e-4f;
        }
    }
    // Spawners with a shared id feed one spawner made for that id, a copy of the first one's
    // settings, and go on its list.
    if (self->sharedId != -1) {
        EffectSpawner* copy = (EffectSpawner*)FindDescendantById(self->world, self->sharedId, 0);
        if (copy == 0) {
            copy = (EffectSpawner*)CreateTypedRecord(CLASS_EFFECT_SPAWNER, self->world, 0, self->sharedId, -1);
            copy->rec = (EffectSpawnerRecord*)AllocateFrontMemory(sizeof(EffectSpawnerRecord));
            *copy->rec = *self->rec;
            copy->rec->target = 0;
            copy->mode = self->mode;
            copy->remaining = self->remaining;
            copy->rateRange = self->rateRange;
            copy->scaleByVolume = self->scaleByVolume;
            copy->chance = self->chance;
            copy->holdTime = self->holdTime;
            copy->targetCount = self->targetCount;
            copy->triggered = self->triggered;
            copy->flags = ((copy->flags | PLACED_FLAG_HIDDEN) & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
            copy->rot = copy->worldRot = self->rot;
            if (copy->desc->postLoad != 0)
                copy->desc->postLoad(copy);
        }
        self->changed = 0;
        AppendToList(&copy->feeders, self);
        InheritFlaggedAncestorValue(self);
    }
}

// For notification kind 2 about one of the two held objects, tells it (slot 24) and forgets it.
void ReleaseEffectSpawnerHeld(EffectSpawner* self, s32 mode, BaseObject* other)
{
    if (mode == 2) {
        if (other == self->effectOwner) {
            other->desc->removeListener(other, self);
            self->effectOwner = 0;
        } else if (other == self->particleOwner) {
            other->desc->removeListener(other, self);
            self->particleOwner = 0;
        }
    }
}

// Gives a spawn record this owner may change: the record itself when only one owner uses it, else a
// copy (with its own copy of the links for a ring of segments) with the use counts adjusted.
EffectSpawnerRecord* CloneSharedSpawnRecord(EffectSpawnerRecord* self)
{
    EffectSpawnerRecord* copy;
    if (self->uses < 2) return self;
    copy = (EffectSpawnerRecord*)CopyToFrontMemory(sizeof(EffectSpawnerRecord), self);
    if (self->kind == SHAPE_SEGMENTS && self->links != 0) {
        copy->links = CopyToFrontMemory(sizeof(SpawnLink) * self->linkCount, self->links);
    }
    copy->uses = 1;
    self->uses -= 1;
    return copy;
}

// Gives the spawner's spawn record; with mode 1 it first makes it the spawner's own copy and marks
// the spawner changed.
EffectSpawnerRecord* GetOwnSpawnRecord(EffectSpawner* self, s32 mode)
{
    if (mode == 1) {
        self->changed = mode;
        self->rec = CloneSharedSpawnRecord(self->rec);
    }
    return self->rec;
}

// Marks the spawner changed when value is 1, and gives it back.
EffectSpawner* MarkEffectSpawnerChanged(EffectSpawner* self, s32 value)
{
    if (value == 1) {
        self->changed = value;
    }
    return self;
}

// Adds a link between two objects to the spawner's own (copied if shared) spawn record.
void AddSpawnRangeEntry(EffectSpawner* self, s32 fromId, s32 toId, f32 radiusStart, f32 widthStart, f32 radiusEnd, f32 widthEnd)
{
    EffectSpawnerRecord* own = GetOwnSpawnRecord(self, 1);
    // The record's shape, from its kind on, as AddRangeEntry sees it.
    AddRangeEntry((RangeEmitter*)&own->kind, fromId, toId, radiusStart, widthStart, radiusEnd, widthEnd, self);
}

// Wraps the spawner's particles into a box of half-side `margin` around its target (or around
// the origin): every coordinate outside the box comes back in on the other side.
void WrapSpawnerParticlesIntoBox(EffectSpawner* self)
{
    if (!(1e-4f < self->margin)) {
        return;
    }
    Vec4 size;
    Vec4 lo;
    Vec4 hi;
    u128 margin = Vu0::Splat(self->margin);
    EffectSpawnerRecord* rec = self->rec;
    u128 corner = margin;
    Vu0::Q(size) = corner;
    if (rec->target != 0) {
        Vu0::Q(lo) = Vu0::Sub(Vu0::Q(((PlacedObject*)rec->target)->worldPos), corner);
        Vu0::Q(hi) = Vu0::Add(Vu0::Q(((PlacedObject*)rec->target)->worldPos), corner);
    } else {
        Vu0::Q(hi) = corner;
        corner = Vu0::MulX(corner, Vu0::Scalar(-1.0f));
        Vu0::Q(lo) = corner;
    }
    Vu0::Q(size) = Vu0::Splat(self->margin + self->margin);
    if (self->rec->effectMode != 0) {
        return;
    }
    ParticleSystem* particles = (ParticleSystem*)self->particleOwner;
    if (particles == 0) {
        return;
    }
    // Each coordinate outside the box is wrapped back in on the other side.
    for (ParticleChunk* chunk = (ParticleChunk*)particles->chunks.head; chunk != 0; chunk = chunk->next) {
        Vec4* points = chunk->points[chunk->bank];
        for (s32 i = 0; i < chunk->count; i++) {
            Vec4* point = &points[i];
            Vec4 delta;
            ListFrame frame;
            if (point->x < lo.x || hi.x < point->x) {
                delta.x = lo.x + WrapModulo(point->x - lo.x, size.x) - point->x;
                point->x += delta.x;
            }
            if (point->y < lo.y || hi.y < point->y) {
                delta.y = lo.y + WrapModulo(point->y - lo.y, size.y) - point->y;
                point->y += delta.y;
            }
            if (point->z < lo.z || hi.z < point->z) {
                delta.z = lo.z + WrapModulo(point->z - lo.z, size.z) - point->z;
                point->z += delta.z;
            }
        }
    }
}

// Whether an object is farther from the camera than its fade distance.
static inline bool IsBeyondCameraRange(PlacedObject* obj)
{
    Camera* cam = g_camera;
    f32 range = obj->fadeDistanceFar * cam->rangeScale;
    return range * range < Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(obj->worldPos), Vu0::Q(cam->position)),
                                                 Vu0::Sub(Vu0::Q(obj->worldPos), Vu0::Q(cam->position))));
}

// Limits n spawns to the spawner's remaining count and takes them from it (a negative count has
// no limit).
static inline void TakeFromRemaining(EffectSpawner* self, s32& n)
{
    if (self->remaining >= 0) {
        if (n >= self->remaining) {
            n = self->remaining;
        }
        self->remaining -= n;
    }
}

// Update (slot 17), each frame: updates the placed object, then, when it is in camera
// range (a shared spawner: one of its feeders is) and not held (IsEffectSpawnerHeld: a
// spawner spawns only while that is false), spawns effects from its record by its mode. It draws
// a new rate at its interval and wraps its particles into the box.
void UpdateEffectSpawner(EffectSpawner* self, f32 dt)
{
    ListFrame frame;

    if (self->changed != 0) {
        RandomizeEffectSpawnerRate(self);
    }
    UpdatePlacedObject(self, dt);
    // A spawner that feeds a shared one spawns nothing itself.
    if (self->sharedId != -1) {
        return;
    }
    // A shared spawner spawns for a feeder in range: attached, not frozen (PLACED_FLAG_FROZEN),
    // and either without a parent or within its fade distance of the camera.
    if (!IsListEmpty(&self->feeders)) {
        EffectSpawner* feeder = (EffectSpawner*)self->feeders.head;
        if (feeder == 0) {
            return;
        }
        do {
            if (!(feeder->flags & PLACED_FLAG_FROZEN) && IsObjectAttached(feeder)) {
                if (feeder->parent == 0) {
                    goto spawn;
                }
                Camera* cam = g_camera;
                bool near = true;
                f32 range = feeder->fadeDistanceFar * cam->rangeScale;
                u128 offset = Vu0::Sub(Vu0::Q(feeder->worldPos), Vu0::Q(cam->position));
                if (!(range * range > Vu0::ToFloatMoved(Vu0::Dot(offset, offset)))) {
                    near = false;
                }
                if (near) {
                    goto spawn;
                }
            }
            feeder = feeder->feederLink[0];
        } while (feeder != 0);
        return;
    // A lone spawner spawns when it has no parent or is in range itself.
    } else if (self->parent != 0 && IsBeyondCameraRange(self)) {
        return;
    }
spawn:
    if (IsEffectSpawnerHeld(self)) {
        return;
    }
    // How many to spawn this frame, by mode.
    s32 n = 0;
    switch (self->mode) {
    // Bursts: the rate accumulates per frame; after a burst a triggered spawner stops, another is
    // held for a while by chance.
    case SPAWNER_BURST_RATE: {
        f32 acc = self->spawnRemainder + self->rate * self->rateScale * dt;
        n = (s32)acc;
        self->spawnRemainder = acc - (f32)n;
        if (1.0f < (f32)n) {
            TakeFromRemaining(self, n);
            if (self->triggered != 0) {
                StopEffectSpawner(self);
                self->rate = RandomFloatInRange(self->rateMin, self->rateMax) * 60.0f;
            } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
                HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
                self->rate = RandomFloatInRange(self->rateMin, self->rateMax) * 60.0f;
            }
        }
        break;
    }
    // One whole burst of rate spawns, then a new rate for the next burst.
    case SPAWNER_BURST:
        n = (s32)self->rate;
        TakeFromRemaining(self, n);
        if (self->triggered != 0) {
            StopEffectSpawner(self);
        } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
            HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
        }
        self->rate = RandomFloatInRange(self->rateMin, self->rateMax);
        break;
    // A steady rate per second, up to the remaining count.
    case SPAWNER_STEADY: {
        f32 acc = self->spawnRemainder + self->rate * self->rateScale * dt;
        n = (s32)acc;
        self->spawnRemainder = acc - (f32)n;
        if (n == 0) {
            break;
        }
        TakeFromRemaining(self, n);
        break;
    }
    // Top the live particles or effects up to the target count.
    case SPAWNER_KEEP_COUNT: {
        n = (s32)(self->targetCount * self->rateScale);
        s32 have;
        BaseObject* held;
        if (self->rec->effectMode == 0) {
            held = self->particleOwner;
            have = held != 0 ? ((ParticleSystem*)held)->particleCount : 0;
        } else {
            held = self->effectOwner;
            have = held != 0 ? CountListItems(&((EffectOwner*)held)->effects) : 0;
        }
        s32 missing = n - have;
        n = 0;
        if (missing > n) {
            n = missing;
        }
        break;
    }
    }
    // Spawn them from the record, at this spawner unless the record follows a linked object.
    if (n != 0) {
        SpawnOwnerSlot slot;
        slot.particleOwnerCache = (s32)&self->particleOwner;
        slot.effectOwnerCache = (s32)&self->effectOwner;
        slot.ownerArgument = (s32)self;
        void* prev = self->rec->target;
        if (self->targetId == -1) {
            self->rec->target = self;
        }
        SpawnEffectsFromRecord(n, self->rec, &slot);
        self->rec->target = (BaseObject*)prev;
    }
    // Draw a new rate at its interval.
    if (self->nextRateTime <= g_gameClock.time) {
        self->rate = RandomFloatInRange(self->rateMin, self->rateMax);
        self->nextRateTime = g_gameClock.time + self->rateInterval;
    }
    WrapSpawnerParticlesIntoBox(self);
}

// Unless it culls by area itself (areaCullMode 2, the mode of an object set up without a
// parent), takes the visibility mask of its nearest ancestor that does.
void InheritFlaggedAncestorValue(EffectSpawner* self)
{
    if (self->areaCullMode == 2) {
        return;
    }
    PlacedObject* ancestor = (PlacedObject*)self->parent;
    while (ancestor != 0) {
        if (ancestor->areaCullMode == 2) {
            break;
        }
        ancestor = (PlacedObject*)ancestor->parent;
    }
    if (ancestor != 0) {
        self->visibilityMask = ancestor->visibilityMask;
    }
}

// Holds the spawner (it spawns nothing) for duration from now (game time).
void HoldEffectSpawnerFor(EffectSpawner* self, f32 duration)
{
    self->heldUntil = g_gameTime + duration;
}

// Holds the spawner for good: it spawns nothing until resumed.
void StopEffectSpawner(EffectSpawner* self)
{
    self->heldUntil = TIME_NEVER;
}

// Ends any hold: the spawner spawns again.
void ResumeEffectSpawner(EffectSpawner* self)
{
    self->heldUntil = -1.0f;
}

// Whether the spawner spawns nothing this frame: while held, or in SPAWNER_STEADY and
// SPAWNER_KEEP_COUNT once its remaining count is used up.
s32 IsEffectSpawnerHeld(EffectSpawner* self)
{
    if (g_gameTime < self->heldUntil) {
        return 1;
    }
    if (self->mode <= SPAWNER_KEEP_COUNT) {
        if (self->mode >= SPAWNER_STEADY) {
            if (self->remaining == 0) {
                return 1;
            }
        }
    }
    return 0;
}

// Resumes the spawner for a nonzero argument and stops it for zero (a script property's setter).
void SetEffectSpawnerEnabled(EffectSpawner* self, s32 enabled)
{
    if (enabled != 0) {
        ResumeEffectSpawner(self);
    } else {
        StopEffectSpawner(self);
    }
}

// Stores whether the spawner spawns (is not held) in *out.
void GetEffectSpawnerEnabled(EffectSpawner* self, s32* out)
{
    *out = IsEffectSpawnerHeld(self) == 0;
}

// Stores whether the spawner is held in *out.
void GetEffectSpawnerHeld(void* self, s32* out)
{
    *out = IsEffectSpawnerHeld((EffectSpawner*)self);
}

// Re-arms the spawner after a change: clears the changed mark, hands the record's look to its
// particle owner and its margin to its effect owner when they exist, and draws a new rate between
// rateMin and rateMax (spawns a second, scaled by 60 in SPAWNER_BURST_RATE, or a burst's count in
// SPAWNER_BURST).
void RandomizeEffectSpawnerRate(EffectSpawner* self)
{
    self->changed = 0;
    if (self->particleOwner) ApplySpawnRecordLook((ParticleSystem*)self->particleOwner, (LookSource*)self->rec);
    if (self->effectOwner) CopyEffectOwnerMargin((EffectOwner*)self->effectOwner, self->rec);
    f32 rate;
    if (self->mode == SPAWNER_BURST_RATE) rate = RandomFloatInRange(self->rateMin, self->rateMax) * 60.0f;
    else rate = RandomFloatInRange(self->rateMin, self->rateMax);
    self->rate = rate;
}

// Sets how many more spawns are allowed. In mode -1 that is the counter; in SPAWNER_STEADY, 0
// stops the spawner and -1 resumes it. Marks the spawner changed.
void SetEffectSpawnerLimit(EffectSpawner* self, s32 limit)
{
    if (self->mode == SPAWNER_UNSET) {
        self->remaining = limit;
    } else if (self->mode == SPAWNER_STEADY) {
        if (limit == 0) {
            ((void (*)())StopEffectSpawner)();
        } else if (limit == -1) {
            ResumeEffectSpawner(self);
        } else {
            self->remaining = limit;
        }
    }
    self->changed = 1;
}

// Sets whether the spawner is triggered (bursts once per resume) and marks it changed.
void SetEffectSpawnerTriggered(EffectSpawner* self, s32 triggered)
{
    self->triggered = triggered;
    self->changed = 1;
}

// Stores the effect kind in the record and resets its three kind parameters: a bouncing effect
// gets radius 25, bounce and friction 0.8, a messenger no target and 10 messages a unit of time,
// the others zeros.
void SetSpawnRecordKind(EffectSpawnerRecord* self, s32 kind)
{
    self->effectKind = kind;
    FillMemory(&self->radius, 0, 12);
    if (kind != EFFECT_KIND_SPINNING) {
        if (kind == EFFECT_KIND_MESSAGE) {
            self->targetId = -1;
            self->messageRate = 10.0f;
        }
    } else {
        self->radius = 25.0f;
        self->bounce = 0.8f;
        self->friction = 0.8f;
    }
}

// Sets the effect kind on the spawner's own spawn record.
void SetEffectSpawnerKind(void* self, s32 kind)
{
    SetSpawnRecordKind(GetOwnSpawnRecord((EffectSpawner*)self, 1), kind);
}

// Sets the effect kind on the member's own spawn record.
void SetOwnedSpawnRecordKind(void* self, s32 kind)
{
    SetSpawnRecordKind((EffectSpawnerRecord*)GetOwnedSpawnRecord((RecordMember*)self, 1), kind);
}

// The splash of an object on a surface: its sound by distance, the effect, and from 500 on a
// burst through SpawnEffectsAt. The burst's spawn record is given as two brace-initialized
// parts: this tail (the record from its effect kind on, 0x1B0, SpawnEffectParams' fields) and
// the spawn block (EffectSpawnData).
struct __attribute__((aligned(16))) SplashTail {
    s32 effectKind;         // 0x00 (0x1B0)
    s32 trailKind;          // 0x04 (0x1B4)
    s32 f08;                // 0x08
    s32 f0C;                // 0x0C
    union {
        f32 curve0;         // 0x10 (0x1C0): the effects' size curve (effectSizeCurve): k0, replaced by the scale
        u32 curve0Bits;
    };
    f32 curve1;             // 0x14 (0x1C4): k1
    s32 curve2;             // 0x18 (0x1C8): k2
    s32 f1C;                // 0x1C
    union {
        f32 scaleMin;       // 0x20 (0x1D0): the range each effect's scale is drawn from
        u32 scaleMinBits;
    };
    f32 scaleMax;           // 0x24 (0x1D4)
    BaseObject* shownObject; // 0x28 (0x1D8): null, each droplet shows its kind's own object
    BaseObject* hitMarkObject; // 0x2C (0x1DC)
    void* collider;         // 0x30 (0x1E0): the liquid volume the droplets fall back into (Effect::target)
    s32 ownerExclusive;     // 0x34 (0x1E4): 0, the world's shared effect owner (no collisions)
    s32 boundsMargin;       // 0x38 (0x1E8): EffectSpawnerRecord::boundsMargin, left 0 (its bits)
    s32 f3C;                // 0x3C
};

// Splashes for an object in a liquid volume that splashes (LiquidVolume::splashes), each frame of
// the contact: the faster it moves against the liquid's flow (flowVelocity), the louder its splash
// sound (a switched collider's) and the more often a splash effect appears, of the object's size
// at the contact point; past 500 a burst of droplets flies up too.
void SpawnSurfaceContactEffects(BaseObject* self, LiquidVolume* liquid, Vec4* flowVelocity, f32 dt, Vec4* contactPoint, f32 fastestPeriod, f32 effectScale)
{
    if (liquid->splashes == 0) {
        return;
    }
    f32 speed = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*flowVelocity), Vu0::Q(((PlacedObject*)self)->velocity))));
    // A splash by chance: about dt / 3 a frame, once every 3 seconds.
    s32 splashNow = RandomFloatInRange(0.0f, 3.0f) < dt;
    SwitchedCollider* collider = 0;
    if (self->desc->flags & CLASS_FLAG_SWITCHED_COLLIDER) {
        collider = (SwitchedCollider*)self;
    }
    // In contact when moving faster than 10 or splashing by chance; the strength goes from 0
    // at speed 10 to 1 at speed 800.
    if (10.0f < speed || splashNow) {
        f32 fullStrength = 1.0f;
        f32 excess = (speed - 10.0f) * (1.0f / 790.0f);
        f32 strength;
        if (excess < 0.0f) {
            strength = 0.0f;
        } else if (fullStrength < excess) {
            strength = fullStrength;
        } else {
            strength = excess;
        }
        // The splash sound, from a tenth of full volume to full by the strength.
        if (collider != 0 && liquid->splashSoundEnabled != 0) {
            f32 volume = strength * 0.9f + 0.1f;
            PlayingSound* sound = collider->playingSound;
            if (sound != 0) {
                sound->baseVolume = volume;
            } else {
                StartSoundEffect(g_surfaceContactSounds[RandomIntInRange(0, 3)], &collider->playingSound, (BaseObject*)collider, 0, 10.0f, 1.0f, volume,
                                 0.0f, 0.0f, 0, 0);
            }
        }
        // Otherwise a splash once a period, a second when slow down to fastestPeriod at full
        // strength: since the collider's last one, or when this frame crosses a period's end.
        if (!splashNow) {
            f32 period = 1.0f - strength * (1.0f - fastestPeriod);
            if (collider != 0) {
                splashNow = period < g_gameTime - collider->surfaceEffectTime;
            } else {
                f32 now = g_gameTime;
                s32 periodsBefore = (s32)(now / period);
                s32 periodsAfter = (s32)((now + dt) / period);
                splashNow = periodsBefore != periodsAfter;
            }
            if (!splashNow) {
                return;
            }
        }
        Effect* splash = (Effect*)CreateEffect(EFFECT_KIND_IMPACT, 0);
        if (splash == 0) {
            return;
        }
        splash->vt->init(splash, contactPoint, effectScale, 0);
        if (collider != 0) {
            collider->surfaceEffectTime = g_gameTime;
        }
        // A fast hit throws 4 to 6 droplets up from 30 above the contact, as fast as half to
        // three quarters of the speed, falling with the world's gravity.
        if (liquid->splashBurstEnabled != 0 && 500.0f < speed) {
            SplashTail tail = { EFFECT_KIND_FALLING, -1, 0, 0, 1.0f, 0.0f, 0, 0, 8.0f, 12.0f, 0, 0, liquid };
            EffectSpawnData block = {
                { speed * 0.5f, speed * 0.75f, 1.0f }, self->world->gravity, { 0.0f, 0.0f, 0.0f },
                *(Quad16*)&g_unitZVector, 0, 0.392699093f, 1.04719758f, 0,
                { 1.0f, 5.0f, 0.0f }, { { 0, 0, 0, 0 } }, { 1.0f, 0.0f, -1.0f }
            };
            Vec4 pos = *contactPoint;
            pos.z += 30.0f;
            SpawnEffectsAt((Quad16*)&pos, (Quad16*)&g_unitZVector, RandomIntInRange(4, 6), (SpawnTail*)&tail, (SpawnBlock*)&block, 0, 0);
        }
    } else if (collider != 0) {
        StopSoundRecord(collider->playingSound, 0);
    }
}

// Sends a point event (kind 12, the point and a value) to the world's listener in slot 9 if any.
void SendPointEventToWorldListener(Quad16* point, f32 value)
{
    BaseObject* obj = g_currentWorld->keyedObjects[9];
    if (obj != 0) {
        PointEventMessage message;
        message.kind = 12;
        message.q = *point;
        message.f = value;
        message.zero = 0;
        obj->desc->receiveMessage(obj, &message);
    }
}

// A random value in a spawn range.
static inline f32 RandomInRange(const SpawnRange& r)
{
    return RandomFloatInRange(r.lo, r.hi);
}

// A random value in a particle range.
static inline f32 RandomInRange(const ParticleRange& r)
{
    return RandomFloatInRange(r.lo, r.hi);
}

// v made unit length, or fallback when v is shorter than 0.0001: Vu0::NormalizeOr over vector
// values, the fallback returned as it is.
static inline Vu0::Vec NormalizedOr(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        return fallback;
    }
    Vu0::Vec r;
    r.q = Vu0::DivX(v.q, len);
    return r;
}

// The point of a spawn shape for the index-th of count spawns, and its direction: a point, a
// random point in a box, along a curve, on a ring of segments or on a mesh, the direction by the
// shape's mode, then made unit length and the point moved along it by a random jitter.
void ChooseSpawnPosition(SpawnShape* shape, s32 index, s32 count, Vec4* pos, Vec4* axis)
{
    // The point, by the shape's kind; some shapes give the direction too and skip to the end.
    switch (shape->kind) {
    // A fixed point.
    case SHAPE_POINT:
        *pos = shape->point;
        break;
    // A random point in a box.
    case SHAPE_BOX:
        pos->x = RandomFloatInRange(shape->box.lo[0], shape->box.hi[0]);
        pos->y = RandomFloatInRange(shape->box.lo[1], shape->box.hi[1]);
        pos->z = RandomFloatInRange(shape->box.lo[2], shape->box.hi[2]);
        break;
    // The index-th equal stretch of a curve, at a random place in it.
    case SHAPE_CURVE: {
        SpawnCurve* curve = shape->curve;
        f32 step = curve->lengths[curve->count - 1] / (f32)count;
        f32 lo = (f32)index * step;
        f32 t = RandomFloatInRange(lo, lo + step);
        switch (shape->mode) {
        default:
            if (curve->desc->eval) {
                curve->desc->eval(curve, t, pos, 0);
            }
            break;
        case DIR_ALONG_SHAPE:
            if (curve->desc->eval) {
                curve->desc->eval(curve, t, pos, axis);
            }
            goto normalize;
        case DIR_ACROSS_SHAPE: {
            Vec4 tangent;
            if (curve->desc->eval) {
                curve->desc->eval(curve, t, pos, &tangent);
            }
            Vu0::Set(*axis, Vu0::Cross(Vu0::Vec::Of(tangent), Vu0::Vec::Of(shape->dir)).q);
            goto normalize;
        }
        }
        break;
    }
    // A random distance along a ring of segments between objects, on a cone around the segment
    // whose radius and density change along it.
    case SHAPE_SEGMENTS: {
        f32 step = shape->ring.len / (f32)count;
        f32 along = RandomFloatInRange((f32)index * step, (f32)(index + 1) * step);
        SpawnSegment* seg;
        Vec4 offset;
        Mat3 frame;
        Vec4 at;
        Vec4 side;
        f32 roots[2];
        s32 i;
        for (i = 0; i < shape->ring.count; i++) {
            seg = &shape->ring.segs[i];
            along -= seg->len;
            if (along < 0.0f) {
                break;
            }
        }
        Vu0::Set(frame.r[2], NormalizedOr(Vu0::Sub(Vu0::Vec::Of(seg->to->worldPos), Vu0::Vec::Of(seg->from->worldPos)),
                                              Vu0::Vec::Of(g_unitXVector)).q);
        BuildPerpendicularPair(&frame.r[2], &frame.r[0], &g_unitXVector, &g_unitZVector);
        // The distance along the segment at which the cone's width, growing linearly from
        // widthStart to widthEnd, has covered `along` (a quadratic), as a fraction of the segment.
        along += seg->len;
        if (seg->widthEnd != seg->widthStart) {
            SolveQuadratic((seg->widthEnd - seg->widthStart) * 0.5f / seg->distance, seg->widthStart, -along, roots);
        } else {
            roots[0] = along / seg->widthStart;
        }
        f32 fraction = roots[0] / seg->distance;
        ComputePolarOffset((Vec3*)&offset, RandomFloatInRange(-PI, PI), (1.0f - fraction) * seg->radiusStart + fraction * seg->radiusEnd,
                           roots[0]);
        Vu0::Set(at, Vu0::Add(Vu0::Vec::Of(seg->from->worldPos), Vu0::Rotate(frame, Vu0::Vec::Of(offset))).q);
        TransformPointBetweenFrames(0, (PlacedObject*)shape->anchor, &at, pos);
        switch (shape->mode) {
        case DIR_ALONG_SHAPE:
            TransformDirectionBetweenFrames(0, (PlacedObject*)shape->anchor, &frame.r[2], axis);
            goto normalize;
        case DIR_ACROSS_SHAPE: {
            Vu0::Set(side, NormalizedOr(Vu0::Cross(Vu0::Vec::Of(frame.r[2]), Vu0::Vec::Of(shape->dir)),
                                            Vu0::Vec::Of(g_unitXVector)).q);
            TransformDirectionBetweenFrames(0, (PlacedObject*)shape->anchor, &side, axis);
            goto normalize;
        }
        }
        break;
    }
    // A random point on a mesh, its triangle picked by area.
    case SHAPE_MESH: {
        SpawnMesh* mesh = &shape->mesh;
        f32 areaLeft = RandomFloatInRange(0.0f, 1.0f) * mesh->area;
        SpawnTriangle* tri;
        Vec4 corner[3];
        s32 i;
        for (i = 0; i < mesh->count; i++) {
            tri = &mesh->tris[i];
            areaLeft -= tri->area;
            if (areaLeft <= 0.0f) {
                break;
            }
        }
        corner[0] = mesh->verts[tri->v[0]];
        corner[1] = mesh->verts[tri->v[1]];
        corner[2] = mesh->verts[tri->v[2]];
        // Random barycentric weights w0, w1, w2 (summing to 1) of the triangle's corners.
        f32 w0 = RandomFloatInRange(0.0f, 1.0f);
        f32 w1 = RandomFloatInRange(0.0f, 1.0f - w0);
        f32 w2 = 1.0f - w0 - w1;
        Vu0::Set(*pos, Vu0::MulXSum3(Vu0::Vec::Of(corner[0]), Vu0::Vec::Scalar(w0), Vu0::Vec::Of(corner[1]),
                                     Vu0::Vec::Scalar(w1), Vu0::Vec::Of(corner[2]), Vu0::Vec::Scalar(w2)).q);
        if (shape->mode == DIR_MESH_NORMAL) {
            Vec4 normal[3];
            Vu0::Set(normal[0], Vu0::Vec::Of(mesh->normals[tri->v[0]]).q);
            Vu0::Set(normal[1], Vu0::Vec::Of(mesh->normals[tri->v[1]]).q);
            Vu0::Set(normal[2], Vu0::Vec::Of(mesh->normals[tri->v[2]]).q);
            Vu0::Set(*axis, Vu0::MulXSum3(Vu0::Vec::Of(normal[0]), Vu0::Vec::Scalar(w0), Vu0::Vec::Of(normal[1]),
                                          Vu0::Vec::Scalar(w1), Vu0::Vec::Of(normal[2]), Vu0::Vec::Scalar(w2)).q);
            goto normalize;
        }
        break;
    }
    }
    // The direction by the shape's mode: fixed, away from a point, or turned with the camera.
    switch (shape->mode) {
    case DIR_FIXED:
        *axis = shape->dir;
        break;
    case DIR_AWAY_FROM_POINT:
        Vu0::Set(*axis, Vu0::Sub(Vu0::Vec::Of(*pos), Vu0::Vec::Of(shape->dir)).q);
        break;
    case DIR_FROM_CAMERA:
        if (shape->anchor != 0) {
            Vu0::Set(*axis, Vu0::RotateTransposed(((PlacedObject*)shape->anchor)->worldRot,
                                                  Vu0::Rotate(g_camera->rotationMatrix, Vu0::Vec::Of(shape->dir))).q);
        } else {
            Vu0::Set(*axis, Vu0::Rotate(g_camera->rotationMatrix, Vu0::Vec::Of(shape->dir)).q);
        }
        break;
    default:
        *axis = g_unitXVector;
        break;
    }
    // Unit length, and the point pushed along it by the jitter. The shapes that give their own
    // direction jump here.
normalize:
    Vu0::Vec unit = NormalizedOr(Vu0::Vec::Of(*axis), Vu0::Vec::Of(g_unitXVector));
    Vu0::Set(*axis, unit.q);
    Vu0::Set(*pos, Vu0::Add(Vu0::Vec::Of(*pos), Vu0::MulX(unit, Vu0::Vec::Scalar(RandomInRange(shape->jitter)))).q);
}

// Brings a spawn position and its velocity from the anchor's frame to the world. Unless
// ANCHOR_MOTION_NONE the velocity is turned too, and unless ANCHOR_MOTION_TURN_ONLY the anchor's
// own motion is added to it: at the spawn point (ANCHOR_MOTION_AT_POINT) or at the anchor's
// position (ANCHOR_MOTION_AT_ANCHOR).
void ConvertSpawnToAnchorSpace(AnchoredSpawn* self, Vec4* pos, Vec4* dir)
{
    Vec4 motion;
    if (self->anchor) {
        TransformPointBetweenFrames(self->anchor, 0, pos, pos);
        if (self->mode != ANCHOR_MOTION_NONE) {
            TransformDirectionBetweenFrames(self->anchor, 0, dir, dir);
            if (self->mode != ANCHOR_MOTION_TURN_ONLY) {
                Vec4* ref = pos;
                if (self->mode != ANCHOR_MOTION_AT_POINT)
                    ref = &self->anchor->worldPos;
                ComputeObjectMotionInFrame(self->anchor, 0, ref, &motion, 0, 0, 0);
                Vu0::Q(*dir) = Vu0::Add(Vu0::Q(*dir), Vu0::Q(motion));
            }
        }
    }
}

// Sets up a ring spawn over the span lo..hi: the slots of a ring (at most ringSize), the angle
// between slots (a full turn shared out), the step between rings, the first ring half a step in,
// and a random angle for each ring's first slot.
void InitSpawnRing(s32 ringSize, SpawnSpan* span, s32 spawnCount, SpawnRing* out)
{
    // The slots of a ring: the record's ring size, at most one per spawn (all of them when unset).
    if (ringSize > 0) {
        out->count = ringSize < spawnCount ? ringSize : spawnCount;
    } else {
        out->count = spawnCount;
    }
    // Enough rings for every spawn (rounded up), spread evenly over the span.
    s32 rings = spawnCount - 1;
    rings = (rings + out->count) / out->count;
    f32 spanAngle = WrapAngle(span->hi - span->lo);
    f32 slotAngle = TWO_PI / (f32)out->count;
    f32 ringStep = spanAngle / (f32)rings;
    out->slotAngle = slotAngle;
    out->ringStep = ringStep;
    out->firstRing = span->lo + ringStep * 0.5f;
    out->startAngle = RandomFloatInRange(0.0f, TWO_PI);
}

// Gives the direction of particle number index of a ring spawn: the index is split into a step
// along the ring (index / count) and one across it (index % count), each adds an angle (with
// optional random jitter), the angles become a direction of a random length (the speed) in the
// span, flattened in z, and turned into the frame of axis: a velocity.
void ComputeSpawnRingDirection(SpawnRing* ring, SpawnSpan* speed, Vec4* axis, s32 index, Vec4* out, f32 jitter, f32 flatten)
{
    Vec4 dir;
    Mat3 basis;
    s32 ringIndex = index / ring->count;
    s32 slot = index % ring->count;
    f32 across = ring->firstRing + (f32)ringIndex * ring->ringStep;
    f32 around = ring->startAngle + (f32)slot * ring->slotAngle;
    if (jitter != 0.0f) {
        across += jitter * RandomFloatInRange(-0.5f, 0.5f) * ring->ringStep;
        around += jitter * RandomFloatInRange(-0.5f, 0.5f) * ring->slotAngle;
    }
    // The angle across moved a quarter turn ([inference] ComputeDirectionFromAngles measures it
    // from the pole, the span from the axis's plane).
    across = WrapAngle(across + HALF_PI);
    around = WrapAngle(around);
    ComputeDirectionFromAngles((Vec3*)&dir, around, across, RandomFloatInRange(speed->lo, speed->hi));
    basis.r[2] = *axis;
    dir.z *= flatten;
    BuildPerpendicularPair(&basis.r[2], &basis.r[0], &g_unitXVector, &g_unitZVector);
    Vu0::Q(*out) = Vu0::Rotate(basis, Vu0::Q(dir));
}

// Picks the velocity, start time and end time of spawn index: the velocity from the ring (its
// length the speed), a start a random age before now, the end its life after the start, and the
// position moved along the velocity for a random travel time.
void ChooseSpawnDirectionAndLifetime(SpawnPlacement* self, SpawnRing* ring, s32 shape, s32 index, Vec4* pos, Vec4* axis,
                   Vec4* dir, f32* start, f32* end)
{
    Vec4 push;
    ComputeSpawnRingDirection(ring, &self->speed, axis, index, dir, self->jitter, self->flatten);
    *start = g_gameClock.time - RandomFloatInRange(self->age.lo, self->age.hi);
    *end = *start + self->life;
    f32 along = RandomFloatInRange(self->travelTime.lo, self->travelTime.hi);
    if (along != 0.0f) {
        Vu0::Q(push) = Vu0::FromFloat(along);
        Vu0::Q(*pos) = Vu0::MulAddX(Vu0::Q(*pos), Vu0::Q(*dir), Vu0::Q(push));
    }
}

// The part of the spawn record that SpawnRecordEffects reads, from 0x120 on (EffectSpawnerRecord, effect_spawner.h).
struct SpawnEffectParams {
    u8 pad00[0x90];
    s32 effectKind;         // 0x1B0: the kind of effect made for each point
    s32 trailKind;          // 0x1B4: the kind of effect that trails each one, -1 for none
    u8 pad98[0xA4 - 0x98];
    f32 sizeLinear;         // 0x1C4: the k1 and k2 of the size curve at 0x1C0 (effectSizeCurve), put in each
    f32 sizeSquare;         // 0x1C8: effect unless both are 0; its k0 is the scale drawn below
    u8 padAC[0xB0 - 0xAC];
    f32 scaleMin;           // 0x1D0: the range each effect's scale is drawn from
    f32 scaleMax;           // 0x1D4
    BaseObject* shownObject; // 0x1D8: the object each effect shows (found[0]); null keeps the kind's own
    u8 padBC[0xC0 - 0xBC];
    Collider* collider;     // 0x1E0: the collider each effect is tested against (found[2], Effect::target)
    s32 ownerExclusive;     // 0x1E4: AcquireEffectOwner's exclusive: 1 for an owner whose effects collide
};

// Makes n effects for a spawn record in effect mode, at the positions pos with the directions and
// times of the other arrays: finds (or acquires, sets up from the record and caches in slot) the
// effect owner, then makes each effect with its scale, motion, times, look and a trail when the
// record names one.
void SpawnRecordEffects(EffectSpawnerRecord* self, EffectOwnerSlot* slot, s32 n, Quad16* pos, Quad16* dirs, f32* starts, f32* ends)
{
    PlacedObject* followed = (PlacedObject*)self->target;
    EffectOwner* owner = 0;
    SpawnEffectParams* params = (SpawnEffectParams*)&self->effectMode;
    s32 i;
    // The effect owner: the slot's cached one, or a new one set up from the record.
    if (slot) {
        if (slot->effectOwnerCache) owner = (EffectOwner*)*slot->effectOwnerCache;
    }
    if (!owner) {
        owner = AcquireEffectOwner(g_currentWorld, params->ownerExclusive);
        if (!owner) return;
        if (slot) {
            if (slot->effectOwnerCache) *slot->effectOwnerCache = (s32)owner;
        }
        CopyEffectOwnerMargin(owner, self);
        if (slot) {
            if (slot->ownerArgument) {
                typedef void (*AddListenerFn)(EffectOwner*, void*);
                ((AddListenerFn)owner->desc->addListener)(owner, slot->ownerArgument);
            }
        }
    }
    if (owner) {
        for (i = 0; i < n; i++) {
            Effect* effect = CreateEffect(params->effectKind, owner);
            if (!effect) break;
            Quad16* at = pos + i;
            const EffectKindMethods* methods = effect->vt;
            f32 scale = RandomFloatInRange(params->scaleMin, params->scaleMax);
            methods->init(effect, at, scale, params->collider);
            f32 sizeLinear = params->sizeLinear;
            if (sizeLinear != 0.0f || params->sizeSquare != 0.0f) {
                effect->scaleCurve[1] = sizeLinear;
                effect->scaleCurve[2] = params->sizeSquare;
            }
            *(Quad16*)&effect->velocity = dirs[i];
            effect->start = starts[i];
            effect->life = ends[i] - starts[i];
            *(Quad16*)&effect->alphaCurve = self->effectAlphaCurve;
            FillVelocityStep(&effect->drag, (LookSource*)self);
            if (params->shownObject) effect->object = params->shownObject;
            // Turned as the followed object is.
            if (followed) {
                effect->rotation[0] = followed->worldRot.r[0];
                effect->rotation[1] = followed->worldRot.r[1];
                effect->rotation[2] = followed->worldRot.r[2];
            }
            // A trail half the effect's size, anchored to it.
            if (params->trailKind != -1) {
                EffectOwner* trail = (EffectOwner*)CreateEffect(params->trailKind, 0);
                if (!trail) break;
                ((Effect*)trail)->vt->init((Effect*)trail, &effect->pos, effect->scaleCurve[0] * 0.5f, 0);
                SetTrailSegmentAnchor(trail, 1, effect);
            }
            if (effect->vt->applySpawnerRecord) ((void (*)(Effect*, EffectSpawnerRecord*))effect->vt->applySpawnerRecord)(effect, self);
        }
        // An owner left with no effects is dropped.
        if (IsListEmpty(&owner->effects)) {
            owner->desc->removeFromParent(owner);
        }
    }
}

// One quadword of a particle: four words, read as integers or floats by what it holds.
union ParticleQuad {
    Quad16 q;
    s32 w[4];
    f32 f[4];
};

// A bank of a particle chunk (ParticleChunk::points[n]) as EmitParticleChunk writes it.
struct ParticleBank {
    ParticleQuad pos[PARTICLES_PER_CHUNK];  // 0x000: w: the time the particle was born (its start)
    ParticleQuad vel[PARTICLES_PER_CHUNK];  // 0x2C0: w: the time it ends
    ParticleQuad look[PARTICLES_PER_CHUNK]; // 0x580: its color index, first texture frame, turn rate and angle
};
// The second end of a particle of a curved system (motion mode 2), where its Hermite segment ends.
struct ParticleSecondEnd {
    Quad16 secondPos;
    Quad16 secondVel;
};
// A particle chunk (ParticleChunk) as EmitParticleChunk writes it.
struct EmittedChunk {
    ParticleBank bank0;     // 0x000
    ParticleBank bank1;     // 0x840
    s32 bank;               // 0x1080: the bank in use (ParticleChunk::bank)
    u32 count;              // 0x1084
    ParticleSecondEnd* secondEnds; // 0x1088
    s32 owner;              // 0x108C: ParticleChunk::owner
    EmittedChunk* next;     // 0x1090
};

// Adds n particles to the particle system the slot holds (or a free one set up from the record),
// chunk after chunk; each gets its position and start time, velocity and end time, a random color
// and first texture frame, a turn rate and angle for spinning sprites, and its second end in a
// curved system. A particle is written into both banks, so it is right whichever bank is in use;
// each array is written through its own pointer, the copy through the other bank's.
void EmitParticleChunk(EffectSpawnerRecord* self, EffectOwnerSlot* slot, s32 n, Quad16* pos, Quad16* vel, f32* starts, f32* ends, Quad16* secondPos, Quad16* secondVel)
{
    ParticleSystem* owner = 0;
    s32 i;
    EmittedChunk* chunk;
    // The particle system: the slot's cached one, or a free one set up from the record when the
    // world's pools have room.
    if (slot) {
        if (slot->particleOwnerCache) owner = (ParticleSystem*)*slot->particleOwnerCache;
    }
    if (!owner) {
        World* world = g_currentWorld;
        if (world->particleChunkPool.head == 0) return;
        if (self->motionMode == 2) {
            if (world->particleSecondEndPool.head == 0) return;
        }
        owner = AcquireParticleSystem(world);
        if (!owner) return;
        if (slot) {
            if (slot->particleOwnerCache) *slot->particleOwnerCache = (s32)owner;
        }
        ApplySpawnRecordLook(owner, (LookSource*)self);
        if (slot) {
            if (slot->ownerArgument) {
                typedef void (*AddListenerFn)(ParticleSystem*, void*);
                ((AddListenerFn)owner->desc->addListener)(owner, slot->ownerArgument);
            }
        }
        if (!owner) return;
    }
    // Fill the system's chunks in turn, taking a new chunk when one is full.
    chunk = (EmittedChunk*)owner->chunks.head;
    i = 0;
    while (i < n && (chunk != 0 || (chunk = (EmittedChunk*)AcquireParticleChunk(owner)) != 0)) {
        u32 index = chunk->count;
        ParticleBank* other = &chunk->bank1;
        while (index < PARTICLES_PER_CHUNK && i < n) {
            ParticleQuad* particlePos = &chunk->bank0.pos[index];
            ParticleQuad* particleVel = &chunk->bank0.vel[index];
            ParticleQuad* look = &chunk->bank0.look[index];
            particlePos->q = pos[i];
            particlePos->f[3] = starts[i];
            particleVel->q = vel[i];
            particleVel->f[3] = ends[i];
            FillMemory(look, 0, sizeof(*look));
            // A random color (an even one with paired colors) and, when the record asks, a random first texture frame.
            s32 color = RandomIntInRange(0, owner->colorCount - 1);
            look->w[0] = color;
            if (owner->pairedColors != 0) look->w[0] = color & ~1u;
            if (self->randomFirstFrame != 0) look->w[1] = RandomIntInRange(0, owner->frameCount - 1);
            // Spinning sprites: a random turn rate, reversed for one moving along the camera's
            // up axis unless the record says not to, and a random start angle.
            if (owner->spriteKind == 2) {
                f32 turnRate = RandomInRange(self->turnRateRange);
                look->f[2] = turnRate;
                if (self->fixedTurnDirection == 0) {
                    if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(g_camera->rotationMatrix.r[1]), Vu0::Q(particleVel->q)))) look->f[2] = -turnRate;
                }
                if (self->randomAngle != 0) look->f[3] = RandomFloatInRange(-PI, PI);
            }
            if (owner->motionMode == 2) {
                ParticleSecondEnd* end = &chunk->secondEnds[index];
                end->secondPos = secondPos[i];
                end->secondVel = secondVel[i];
            }
            // The other bank gets the same particle.
            other->pos[index] = *particlePos;
            other->vel[index] = *particleVel;
            other->look[index] = *look;
            chunk->count = chunk->count + 1;
            owner->particleCount = owner->particleCount + 1;
            i++;
            index++;
        }
        chunk = chunk->next;
    }
}

// The frame of the object a spawn record follows (at 0x78): its position, the rotation, and the
// velocity and spin it moves with.
struct SpawnFrame {
    Vec4 pos;              // 0x00
    Mat3 rot;              // 0x10
    Vec4 vel;              // 0x40
    Vec4 spin;             // 0x50
    SpawnFrame() { FillMemory(this, 0, sizeof(*this)); }
};

// Makes the count points of a spawn record, their directions and times, in the four arrays out
// holds (positions, directions, starts, ends; out[4] is SpawnSetup::flag, set to put the points in
// the record's anchor space), moved to the followed object's frame. Runs for each spawn
// (SpawnEffectsFromRecord) and for the second end of a setup pair (GenerateSpawnSetupPair).
void GenerateSpawnArrays(s32 count, void* record, sptr* out)
{
    SpawnArraysRecord* rec = (SpawnArraysRecord*)record;
    SpawnRing ring;
    Vec4 axis;
    out[0] = (sptr)AllocateBackMemory(count * sizeof(Vec4));
    out[1] = (sptr)AllocateBackMemory(count * sizeof(Vec4));
    out[2] = (sptr)AllocateBackMemory(count * sizeof(f32));
    out[3] = (sptr)AllocateBackMemory(count * sizeof(f32));
    InitSpawnRing(rec->placement.ringSize, &rec->placement.ringSpan, count, &ring);
    // Each point and its direction and times, then carried by the followed object's frame.
    for (s32 i = 0; i < count; i++) {
        ChooseSpawnPosition(&rec->shape, i, count, (Vec4*)out[0] + i, &axis);
        ChooseSpawnDirectionAndLifetime(&rec->placement, &ring, (s32)&rec->shape, i, (Vec4*)out[0] + i, &axis,
                      (Vec4*)out[1] + i, (f32*)out[2] + i, (f32*)out[3] + i);
        SpawnFrame* frame = ((EffectSpawnerRecord*)record)->frame;
        if (frame != 0) {
            // The point turned and moved with the frame; its velocity turned, plus the frame's
            // velocity and the spin's sweep at the point.
            Vec4* pos = (Vec4*)(i * 16 + out[0]);
            Vu0::Q(*pos) = Vu0::Add(Vu0::Rotate(frame->rot, Vu0::Q(*pos)), Vu0::Q(frame->pos));
            Vec4* vel = (Vec4*)(i * 16 + out[1]);
            u128 rel = Vu0::Sub(Vu0::Q(*(Vec4*)(i * 16 + out[0])), Vu0::Q(frame->pos));
            u128 spun = Vu0::Cross(Vu0::Q(frame->spin), rel);
            u128 moved = Vu0::Add(Vu0::Rotate(frame->rot, Vu0::Q(*vel)), Vu0::Q(frame->vel));
            Vu0::Q(*vel) = Vu0::Add(moved, spun);
        }
        if (out[4] != 0) {
            ConvertSpawnToAnchorSpace(&rec->anchored, (Vec4*)out[0] + i, (Vec4*)out[1] + i);
        }
    }
}

// Generates the second set of spawn arrays of a setup pair (for particles that travel between two
// ends, motion mode 2): from the record's member's own record, then moved, for each of the count
// entries, with the followed object as it will be at the first set's end time.
void GenerateSpawnSetupPair(s32 count, void* owner, SpawnSetup* first, SpawnSetup* second)
{
    SpawnFrame frame;
    Vec4 position;
    Vec4 velocity;
    Vec4 spinRate;
    Mat3 rotation;
    Vec4 rotated;
    RecordMember* member = ((EffectSpawnerRecord*)owner)->member;
    EffectSpawnerRecord* sub = (EffectSpawnerRecord*)member->rec;
    // The second set comes from the member's record, at the member's parent's frame.
    void* saved = sub->target;
    if (member->targetId == -1) {
        sub->target = member->parent;
    }
    if (member->rec->target == member->parent) {
        ComputeChainedWorldFrame(member, &frame.pos, &frame.rot);
        member->rec->frame = &frame;
    }
    second->flag = 0;
    GenerateSpawnArrays(count, member->rec, second->out);
    member->rec->frame = 0;
    // Move each second point with the followed object as it will be at the first set's end time
    // (sampled once per distinct time), adding its motion by the mode; the second velocity is
    // then reversed.
    f32 last = TIME_NEVER;
    for (s32 i = 0; i < count; i++) {
        if (member->rec->target != 0) {
            f32 timeLeft = ((f32*)first->out[3])[i] - g_gameClock.time;
            if (!AreFloatsNearlyEqual(timeLeft, last, 0.0001f)) {
                last = timeLeft;
                ComputeObjectFrameAtTime((PlacedObject*)member->rec->target, 0, last, &position, &rotation, &velocity, &spinRate);
            }
            Vec4* point = (Vec4*)(i * 16 + second->out[0]);
            Vu0::Set(rotated, Vu0::Rotate(rotation, Vu0::Q(*point)));
            Vu0::Q(*point) = Vu0::Add(Vu0::Q(position), Vu0::Vec::Of(rotated).q);
            s32 mode = member->rec->anchorMotionMode;
            if (mode != ANCHOR_MOTION_NONE) {
                Vec4* secondVel = (Vec4*)(i * 16 + second->out[1]);
                Vu0::Q(*secondVel) = Vu0::Rotate(rotation, Vu0::Q(*secondVel));
                if (mode != ANCHOR_MOTION_TURN_ONLY) {
                    // Plus the object's velocity and its spin's sweep, about the moved point
                    // (ANCHOR_MOTION_AT_POINT) or the turned offset.
                    u128 moved = Vu0::Add(Vu0::Q(*(Vec4*)(i * 16 + second->out[1])), Vu0::Q(velocity));
                    u128 spin = Vu0::Q(spinRate);
                    Vu0::Q(*(Vec4*)(i * 16 + second->out[1])) = Vu0::Add(moved,
                        Vu0::Cross(spin, Vu0::Q(mode == ANCHOR_MOTION_AT_POINT ? *(Vec4*)(second->out[0] + i * 16) : rotated)));
                }
            }
        }
        Vu0::Vec neg = Vu0::Vec::FromFloat(-1.0f);
        u128 negated = Vu0::MulX(Vu0::Q(*(Vec4*)(i * 16 + second->out[1])), neg.q);
        Vu0::Set(rotated, neg.q);
        Vu0::Q(*(Vec4*)(i * 16 + second->out[1])) = negated;
    }
    member->rec->target = (BaseObject*)saved;
}

// Generates the arrays for a spawn of count effects from rec, then spawns them as individual
// effects (effect mode 1) or as particle chunks (otherwise, with a second end for motion mode 2).
// The arrays live in back memory above a mark popped at the end.
void SpawnEffectsFromRecord(s32 count, EffectSpawnerRecord* rec, void* slot)
{
    SpawnSetup setup;
    if (count == 0) {
        return;
    }
    PushBackMemoryMark();
    setup.flag = 1;
    GenerateSpawnArrays(count, rec, setup.out);
    if (rec->effectMode == 1) {
        SpawnRecordEffects(rec, (EffectOwnerSlot*)slot, count, (Quad16*)setup.out[0], (Quad16*)setup.out[1], (f32*)setup.out[2], (f32*)setup.out[3]);
    } else {
        if (rec->motionMode == 2) {
            GenerateSpawnSetupPair(count, rec, &setup, (SpawnSetup*)setup.pair);
        } else {
            setup.pair[0] = 0;
            setup.pair[1] = 0;
        }
        EmitParticleChunk(rec, (EffectOwnerSlot*)slot, count, (Quad16*)setup.out[0], (Quad16*)setup.out[1], (f32*)setup.out[2], (f32*)setup.out[3], (Quad16*)setup.pair[0], (Quad16*)setup.pair[1]);
    }
    PopBackMemoryMark();
}

// Spawns count effects at point without a spawner: builds a temporary spawn record (effect mode 1)
// from the point, direction, block and tail, and calls SpawnEffectsFromRecord with it.
void SpawnEffectsAt(Quad16* point, Quad16* direction, s32 count, SpawnTail* tail, SpawnBlock* block, s32 effectOwnerCache, s32 ownerArgument)
{
    SpawnRecord record;
    InitSpawnRecord(&record);
    SpawnOwnerSlot slot;
    record.point = *point;
    record.direction = *direction;
    record.block = *block;
    slot.effectOwnerCache = effectOwnerCache;
    slot.ownerArgument = ownerArgument;
    record.effectMode = 1;
    record.tail = *tail;
    SpawnEffectsFromRecord(count, (EffectSpawnerRecord*)&record, &slot);
}

LINKER_REMNANT(func_00157FF0);

// Sends every member of the current world's keyed group 0 (record members) a spawn message at the
// point, where a collider falling fast has entered a liquid volume that splashes
// (UpdateLiquidVolume): a member whose record makes impact effects (EFFECT_KIND_IMPACT) takes the
// value as their scale, one that makes falling effects (EFFECT_KIND_FALLING) takes the liquid
// volume as the collider they end in, others only the point (HandleSpawnMessage).
void BroadcastSpawnAtPoint(void* point, void* liquid, f32 value)
{
    BroadcastMessage frame;
    MemberGroup* list = (MemberGroup*)g_currentWorld->keyedObjects[0];

    if (list == 0) return;
    for (s32 i = 0; i < list->count; i++) {
        RecordMember* member = (RecordMember*)list->members[i];
        frame.flags = SPAWN_MESSAGE_POINT;
        frame.point = *(Quad16*)point;
        if (member->rec->effectMode == 1) {
            switch (member->rec->effectKind) {
            case EFFECT_KIND_IMPACT:
                frame.flags = SPAWN_MESSAGE_POINT | SPAWN_MESSAGE_EFFECT_SCALE;
                frame.scale = value;
                break;
            case EFFECT_KIND_FALLING:
                frame.flags = SPAWN_MESSAGE_POINT | SPAWN_MESSAGE_FOUND;
                frame.found2 = liquid;
                break;
            }
        }
        member->desc->receiveMessage(member, &frame);
    }
}

// Creates an impact effect (EFFECT_KIND_IMPACT) at the given place and starts it with the given strength. It lives 0.75 and
// follows the source's oscillator if it has one.
void SpawnBriefEffectAt(void* pos, PlacedObject* source, f32 strength)
{
    Effect* effect = (Effect*)CreateEffect(EFFECT_KIND_IMPACT, 0);
    if (effect != 0) {
        effect->vt->init(effect, pos, strength, 0);
        effect->life = 0.75f;
        if (source->oscillatorPart != 0) {
            effect->oscillator = source->oscillatorPart->owner;
        }
    }
}

// The most entries a range emitter holds (RangeEmitter::entries).
#define RANGE_EMITTER_CAPACITY 0x20

// Adds an entry to the range emitter (at most RANGE_EMITTER_CAPACITY, allocating the table on first
// use): the two ids, the start widths and radii, and end ones, where a negative end takes the
// start's value.
void AddRangeEntry(RangeEmitter* self, s32 fromId, s32 toId, f32 radiusStart, f32 widthStart, f32 radiusEnd, f32 widthEnd, void* owner)
{
    self->kind = SHAPE_SEGMENTS;
    if (self->entries == 0) {
        self->entries = (RangeEntry*)AllocateZeroedFrontMemory(RANGE_EMITTER_CAPACITY * sizeof(RangeEntry));
    }
    if (self->count < RANGE_EMITTER_CAPACITY) {
        s32 index = self->count;
        RangeEntry* entry = self->entries + index;
        self->count = index + 1;
        entry->fromId = fromId;
        entry->toId = toId;
        entry->widthStart = widthStart;
        if (0.0f <= widthEnd) {
            entry->widthEnd = widthEnd;
        } else {
            entry->widthEnd = widthStart;
        }
        entry->radiusStart = radiusStart;
        if (0.0f <= radiusEnd) {
            entry->radiusEnd = radiusEnd;
        } else {
            entry->radiusEnd = radiusStart;
        }
    }
}

// Looks up the objects a spawn record names: its target by id and, for a segments shape (strips
// between two objects), the two ends of each link, with the distance between them and a weight
// (average width times half the distance) summed into total.
void ResolveSpawnRecordTargets(SpawnTargetRecord* rec, SpawnTargetOwner* owner)
{
    if (rec->effectMode == 0 && rec->targetId != -1) {
        rec->targetObject = (MemberTargetObject*)FindFirstObjectById((World*)owner->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, rec->targetId, owner);
    }
    if (rec->kind == SHAPE_SEGMENTS) {
        f32 total = 0.0f;
        for (s32 i = 0; i < rec->count; i++) {
            SpawnLink* link = &rec->links[i];
            for (s32 j = 0; j < 2; j++) {
                link->objs[j] = (PlacedObject*)FindFirstObjectById((World*)owner->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, link->ids[j], owner);
            }
            f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(link->objs[0]->worldPos), Vu0::Q(link->objs[1]->worldPos))));
            link->distance = distance;
            link->weight = (link->widthStart + link->widthEnd) * (distance * 0.5f);
            total += link->weight;
        }
        rec->total = total;
    }
}

// How a velocity changes over a step (BuildVelocityStepMatrix): a drag, an acceleration, and a
// swirl that turns the velocity about an axis, so that what moves by it curls around the axis.
// An effect keeps one at +0xB0 (Effect::drag), a particle system one for all its moving particles
// (its motion); FillVelocityStep fills both from a spawn record.
struct VelocityStep {
    f32 drag;           // 0x00: the velocity's change per second, as a share of it (negative slows it)
    u8 pad4[0xC];
    f32 ax, ay, az;     // 0x10: the acceleration, added per second
    u8 pad1C[4];
    f32 swirlRate;      // 0x20: the turn of the velocity about swirlAxis, in radians a second
    u8 pad24[0xC];
    Quad16 swirlAxis;   // 0x30: unit length
    s32 swirlMode;      // 0x40: 1 takes swirlAxis in swirlFrame's axes
    void* swirlFrame;   // 0x44: the object the axis is given in (the spawn record's target)
};

// Fills a velocity step from a spawn record: its drag, acceleration and swirl rate, its swirl axis
// made unit length (the z axis when it is too short), its swirl mode and the frame of the axis.
void FillVelocityStep(void* out, LookSource* src)
{
    VelocityStep* step = (VelocityStep*)out;
    step->drag = src->drag;
    *(Quad16*)&step->ax = *(Quad16*)&src->acceleration;
    step->swirlRate = src->swirlRate;
    Vu0::Q(step->swirlAxis) = Vu0::NormalizeOr(Vu0::Q(src->swirlAxis), Vu0::Q(g_unitZVector));
    step->swirlMode = src->swirlMode;
    step->swirlFrame = src->swirlFrame;
}

// Builds the matrix that carries a velocity through a step of dt: out = T + dt (P T), T the turn
// by swirlRate * dt about the swirl axis (in the swirl frame's world axes in mode 1), P the drag on
// the diagonal and the acceleration as the translation row (MultiplyMatrices(turn, place) is P T).
// A velocity v (w 1) through it, (v, 1) out, becomes ((1 + drag dt) v + acceleration dt) T:
// dragged and accelerated, then turned (MoveEffect, StepMovingParticles).
void BuildVelocityStepMatrix(VelocityStep* step, f32 dt, f32* out)
{
    Mat4A place = g_identityMatrix4.m;
    Mat4A turn;
    place.m[2][2] = place.m[1][1] = place.m[0][0] = step->drag;
    place.m[3][0] = step->ax;
    place.m[3][1] = step->ay;
    place.m[3][2] = step->az;
    turn = g_identityMatrix4.m;
    if (step->swirlRate != 0.0f) {
        Quad16 axis;
        if (step->swirlMode == 1 && step->swirlFrame != 0) {
            TransformDirectionBetweenFrames((PlacedObject*)step->swirlFrame, 0, (Vec4*)&step->swirlAxis, (Vec4*)&axis);
        } else {
            axis = step->swirlAxis;
        }
        BuildAxisAngleMatrix((const Vec4*)&axis, step->swirlRate * dt, (Mat3*)&turn);
    }
    Mat4A term;
    Mat4A scaled;
    Mat4A* result = &scaled;
    Mat4A product = MultiplyMatrices(turn, place);
    ScaleMatrix(result, &product, Vu0::ScalarInGpr(dt));
    term = scaled;
    AddMatrices((f32*)&turn, (f32*)&term, out);
}

// Starts the object, then takes it out of its parent's list (it lives in a member group instead).
void StartMemberObject(MemberObject* self)
{
    StartObject(self);
    self->desc->removeFromParent(self);
}

// Composes an object's world frame through its chain of groups: each group's rotation turns the
// position and rotation so far, and the topmost object's own position is added last.
void ComputeChainedWorldFrame(MemberObject* self, Vec4* pos, Mat3* rot)
{
    *pos = g_zeroVector;
    *rot = self->rot;
    while (self->group != 0) {
        Vu0::Q(*pos) = Vu0::Add(Vu0::Rotate(self->group->rot, Vu0::Q(*pos)), Vu0::Rotate(self->group->rot, Vu0::Q(self->pos)));
        MulRotationSetRows(rot, self->group->rot, *rot);
        self = self->group;
    }
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(self->pos));
}

// Sends a zeroed message to the member's receiveMessage slot.
void SendEmptyMessage(MemberObject* self)
{
    EmptyMessage message;
    FillMemory(&message, 0, sizeof(message));
    self->desc->receiveMessage(self, &message);
}

// Sends a message carrying two words, two vectors and two floats through slot 27.
void SendTwoVectorMessage(MemberObject* self, s32 kind, s32 owner, Quad16* firstVector, Quad16* secondVector, f32 scale, f32 radius)
{
    TwoVectorMessage message;
    message.kind = kind;
    message.owner = owner;
    message.firstVector = *firstVector;
    message.secondVector = *secondVector;
    message.scale = scale;
    message.radius = radius;
    self->desc->receiveMessage(self, &message);
}

// Slot 27 of class 0x77 (receive a message): does nothing; classes 0x78 and 0x7A override it.
void SendMemberObjectMessage()
{
}

// The most members a member group holds (MemberGroup::members).
#define MEMBER_GROUP_CAPACITY 8

// Slot 4 of class 0x78 (load): reads a group of objects from the stream: the transform, then for
// each member three ids that create it (by type) as a child of the group, and its own data. Where a
// member is itself a group, up to 8 of its members are gathered and registered.
void LoadGroupMembers(MemberGroup* self, void* src)
{
    void* created[MEMBER_GROUP_CAPACITY];
    s32 total;
    s32 i;
    ReadTransformObject(self, src);
    total = ReadBufferedS16((BufferedStream*)src);
    // Each member: created by kind and id, then reads its own data.
    for (i = 0; i < total; i++) {
        s32 kind = ReadBufferedS16((BufferedStream*)src);
        s32 id = ReadBufferedS16((BufferedStream*)src);
        s32 scriptEntry = ReadBufferedS16((BufferedStream*)src);
        BaseObject* obj = (BaseObject*)CreateTypedRecord(kind, self->world, self->parent, id, scriptEntry);
        s32 createdCount;
        obj->desc->load(obj, src);
        // A group brings its first eight members; anything else is a member itself.
        if (obj->desc->flags & CLASS_FLAG_OBJECT_GROUP) {
            GroupCell* cell = (GroupCell*)((ObjectGroup*)obj)->cells.first;
            createdCount = 0;
            while (cell != 0) {
                if ((u32)createdCount < MEMBER_GROUP_CAPACITY) {
                    created[createdCount] = cell->node;
                    createdCount++;
                }
                cell = cell->next;
            }
        } else {
            created[0] = obj;
            createdCount = 1;
        }
        // Members of kind 0x78 or 0x7A leave their parent and join this group, up to eight.
        if (createdCount > 0) {
            MemberObject** members = self->members;
            void** next = created;
            s32 left;
            for (left = createdCount; left != 0; left--, next++) {
                MemberObject* member = (MemberObject*)*next;
                if (IsObjectOfKind(member, CLASS_GROUP_MEMBERS) != 0 || IsObjectOfKind(member, CLASS_HOLDING_MEMBER) != 0) {
                    member->desc->removeFromParent(member);
                    u32 slot = self->count;
                    if (slot < MEMBER_GROUP_CAPACITY) {
                        *(MemberObject**)((u8*)members + (slot << 2)) = member;
                        self->count = slot + 1;
                        member->group = self;
                    }
                }
            }
        }
    }
}

// Copies the group's data, then replaces each member with a copy made on the group's world and
// parent, starts it and points it at this group.
void CopyGroupMembers(MemberGroup* self, MemberGroup* src)
{
    CopyObjectData(self, src);
    for (s32 i = 0; i < self->count; i++) {
        MemberObject* copy = (MemberObject*)CreateObjectCopy(self->members[i], self->world, self->parent);
        copy->desc->removeFromParent(copy);
        self->members[i] = copy;
        copy->group = self;
    }
}

// Calls slot 15 of each member that has one.
void ResolveGroupMembers(MemberGroup* self)
{
    for (s32 i = 0; i < self->count; i++) {
        MemberObject* it = self->members[i];
        void (*fn)(BaseObject*) = it->desc->postLoad;
        if (fn != 0) {
            fn(it);
        }
    }
}

// Sends the message to every member of the group through its slot-27 method.
void BroadcastMessageToMembers(MemberGroup* self, void* message)
{
    for (s32 i = 0; i < self->count; i++) {
        MemberObject* it = self->members[i];
        it->desc->receiveMessage(it, message);
    }
}

// Initializes the transform object and puts both target ids at -1.
void InitRecordMember(RecordMember* self)
{
    InitTransformObject(self);
    self->targetId = -1;
    self->memberTargetId = -1;
}

// Slot 4 of class 0x79 (load): allocates and initializes the member's spawn record, then reads the
// transform, an optional path curve (index byte, -1 for none), a mesh for kind 4, and the list of
// stream ids.
void LoadRecordMember(RecordMember* self, void* stream)
{
    EffectSpawnerRecord* fresh = (EffectSpawnerRecord*)AllocateZeroedFrontMemory(sizeof(EffectSpawnerRecord));
    self->rec = fresh;
    InitSpawnRecord(fresh);
    ReadTransformObject(self, stream);
    s32 curveIndex = ReadBufferedS8((BufferedStream*)stream);
    if (curveIndex != -1) {
        EffectSpawnerRecord* owned = GetOwnedSpawnRecord(self, 1);
        owned->keyCurve = CreatePathCurve(curveIndex);
        if (owned->keyCurve->vt->read != 0) {
            owned->keyCurve->vt->read(owned->keyCurve, (BufferedStream*)stream);
        }
    }
    EffectSpawnerRecord* rec = self->rec;
    if (rec->kind == SHAPE_MESH) {
        ReadSpawnMesh(&rec->keyCurve, stream);
    }
    s32 idCount = ReadBufferedU16((BufferedStream*)stream);
    if (idCount != 0) {
        EffectSpawnerRecord* owned = GetOwnedSpawnRecord(self, 1);
        ReadCappedWordList(&owned->streamIds, idCount, self, stream);
    }
}

// Copies the object's data and counts one more user on the shared spawn record.
void CopyRecordMember(RecordMember* self, RecordMember* src)
{
    CopyObjectData(self, src);
    self->rec->uses += 1;
}

// Slot 15 of class 0x79 (resolve after load): looks up the objects the member's two target ids name
// and stores them in its own copy of the spawn record (the member target also supplies the link
// count), then resolves the record's own targets. The copy is skipped when both ids are unset and
// the record has nothing of its own to resolve.
void ResolveRecordMemberTargets(RecordMember* self)
{
    EffectSpawnerRecord* owned;
    EffectSpawnerRecord* rec;

    // Without ids, a record needs an own copy only when it is a segments shape or a particle
    // record with a member id.
    if (self->targetId == -1 && self->memberTargetId == -1) {
        rec = self->rec;
        if (rec->kind != SHAPE_SEGMENTS) {
            if (rec->effectMode != 0) goto resolve;
            if (rec->memberId == -1) goto reload;
        }
    }

    owned = GetOwnedSpawnRecord(self, 1);
    if (self->targetId != -1) {
        owned->target = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->targetId, self);
    }
    if (self->memberTargetId != -1) {
        MemberTargetObject* memberTarget = (MemberTargetObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->memberTargetId, self);
        owned->linkCount = memberTarget->value;
        owned->target = (BaseObject*)memberTarget->target;
    }

reload:
    rec = self->rec;
resolve:
    ResolveSpawnRecordTargets((SpawnTargetRecord*)rec, (SpawnTargetOwner*)self);
}

// Slot 27 of class 0x79 (receive a message): does nothing.
void SendRecordMemberMessage(void)
{
}

// Adds a range entry to the member's own (copied if shared) spawn record.
void AddRecordMemberRangeEntry(RecordMember* self, s32 fromId, s32 toId, f32 radiusStart, f32 widthStart, f32 radiusEnd, f32 widthEnd)
{
    EffectSpawnerRecord* own = GetOwnedSpawnRecord(self, 1);
    AddRangeEntry((RangeEmitter*)&own->kind, fromId, toId, radiusStart, widthStart, radiusEnd, widthEnd, self);
}

// Gives the member's spawn record; with own 1 it first makes it the member's own copy.
EffectSpawnerRecord* GetOwnedSpawnRecord(RecordMember* self, s32 own)
{
    if (own == 1) {
        self->rec = CloneSharedSpawnRecord(self->rec);
    }
    return self->rec;
}

// Initializes the record member and puts its three held ids at -1.
void InitHoldingMember(HoldingMember* self)
{
    InitRecordMember(self);
    self->firstFoundId = -1;
    self->secondFoundId = -1;
    self->thirdFoundId = -1;
}

// Slot 15 of class 0x7A (resolve after load): resolves the record member's targets, then the up to
// three objects it holds (firstFoundId, secondFoundId and thirdFoundId, the last only if it is of class 3) into its own
// spawn record's found array.
void ResolveHoldingMemberTargets(HoldingMember* self)
{
    EffectSpawnerRecord* owned;
    void* third;

    ResolveRecordMemberTargets(self);
    if (self->firstFoundId == -1 && self->secondFoundId == -1 && self->thirdFoundId == -1) {
        return;
    }
    owned = GetOwnedSpawnRecord(self, 1);
    if (self->firstFoundId != -1) {
        owned->found[0] = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->firstFoundId, self);
    }
    if (self->secondFoundId != -1) {
        owned->found[1] = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->secondFoundId, self);
    }
    if (self->thirdFoundId != -1) {
        third = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->thirdFoundId, self);
        if (IsObjectOfKind((BaseObject*)third, CLASS_COLLIDER) != 0) {
            owned->found[2] = (BaseObject*)third;
        }
    }
}

// For notification kind 2 about one of the two held objects, tells it (slot 24) and forgets it.
void ReleaseHeldObject(HoldingMember* self, s32 kind, BaseObject* other)
{
    if (kind == 2) {
        if (other == self->effectOwner) {
            other->desc->removeListener(other, self);
            self->effectOwner = 0;
        } else if (other == self->particleOwner) {
            other->desc->removeListener(other, self);
            self->particleOwner = 0;
        }
    }
}

// Sends a spawn message to the member: queued with a due time of now plus its delay (in seconds)
// when the delay is positive and a pool slot is free, otherwise handled at once.
// DispatchDelayedMessages later handles the queued ones.
void SendMessageAfterDelay(HoldingMember* self, void* message)
{
    s32 queuedIt = 0;

    if (0.0f < self->delay) {
        QueuedDelayedMessage* queued = (QueuedDelayedMessage*)PopFreeSlot(&self->world->delayedMessagePool);
        if (queued != 0) {
            queued->owner = self;
            queued->body = *(DelayedMessageBody*)message;
            queuedIt = 1;
            queued->due = g_gameClock.time + self->delay;
            ClearListLinks((ListLink*)queued->link);
            AppendToList(&self->world->delayedMessages, queued);
        }
    }
    if (queuedIt == 0) {
        HandleSpawnMessage(self, message);
    }
}

// Gives the member's sound record, creating it on first use.
s32 GetOrCreateSoundParams(void* self)
{
    HoldingMember* member = (HoldingMember*)self;
    if (member->soundParams == 0) {
        InitSoundParams((SoundRecord**)&member->soundParams);
    }
    return member->soundParams;
}

// The 0x200-byte spawn record (EffectSpawnerRecord) as HandleSpawnMessage changes its copy, field
// by field.
struct __attribute__((aligned(16))) SpawnRecordView {
    u8 pad00[0x10];
    s32 kind;               // 0x10: where the sound plays (the switch below)
    u8 pad14[0x20 - 0x14];
    union {
        Quad16 pointQuad;   // 0x20: point as a quadword, as the message's point is copied in
        Vec4 point;         // 0x20: kind 0's point, kind 1's first corner of its box (EffectSpawnerRecord::box), where the sound plays
        u8* object;         // 0x20: an object whose point at +0x18 is used (kind 2)
    };
    Vec4 farCorner;        // 0x30: kind 1's other corner; the sound plays half-way between the two
    Vec4 meshExtent;       // 0x40: kind 4's mesh's extent (MeshData::extent, read last by ReadSpawnMesh), where the sound plays
    u8 pad50[0x60 - 0x50];
    Quad16 direction;       // 0x60: the spawn direction (SpawnShape::dir), which the message can replace
    u8 pad70[0x78 - 0x70];
    void* frame;            // 0x78: a frame the point is placed in
    s32 target;             // 0x7C: the object whose frame the point is in
    u8 pad80[0xA0 - 0x80];
    f32 speedMin;           // 0xA0: the range of a spawn's speed (SpawnPlacement::speed),
    f32 speedMax;           // 0xA4: both scaled with the message's scale
    u8 padA8[0x120 - 0xA8];
    s32 effectMode;         // 0x120: EffectSpawnerRecord::effectMode: 0 scales the spawn by the message's scale, 1 takes it as each effect's scale
    u8 pad124[0x140 - 0x124];
    Quad16 size;            // 0x140: the particles' size curve (EffectSpawnerRecord::sizeCurve), scaled by the message's scale, at least 0.5
    u8 pad150[0x1D0 - 0x150];
    f32 scaleMin;           // 0x1D0: the range each effect's scale is drawn from (SpawnEffectParams), both set to the message's scale
    f32 scaleMax;           // 0x1D4
    u8 pad1D8[0x1E0 - 0x1D8];
    Collider* found2;       // 0x1E0: the third object the ids name (SpawnEffectParams::found2), which the message can replace
    u8 pad1E4[0x200 - 0x1E4];
};
typedef char check_SpawnRecordView[sizeof(SpawnRecordView) == 0x200 ? 1 : -1];

// The message HandleSpawnMessage takes (a DelayedMessageBody): its flags say which fields to use.
struct SpawnMessage {
    s32 flags;              // 0x00
    s32 target;             // 0x04: SPAWN_MESSAGE_TARGET
    u8 pad08[0x10 - 0x08];
    Quad16 direction;       // 0x10: SPAWN_MESSAGE_DIRECTION
    Quad16 point;           // 0x20: SPAWN_MESSAGE_POINT
    f32 scale;              // 0x30: SPAWN_MESSAGE_SCALE and SPAWN_MESSAGE_EFFECT_SCALE
    f32 percent;            // 0x34: SPAWN_MESSAGE_SCALE, when scale is 0
    Collider* found2;       // 0x38: SPAWN_MESSAGE_FOUND: the record's third found object in effect mode 1
    void* frame;            // 0x3C: SPAWN_MESSAGE_FRAME
    s32 count;              // 0x40: SPAWN_MESSAGE_COUNT
};

// The chained world frame ComputeChainedWorldFrame writes: a position and the rotation after it.
struct __attribute__((aligned(16))) ChainFrame {
    Vec4 pos;               // 0x00
    Mat3 rot;               // 0x10
    u8 pad40[0x60 - 0x40];
    void Clear() { FillMemory(this, 0, sizeof(*this)); }
};
typedef char check_ChainFrame[sizeof(ChainFrame) == 0x60 ? 1 : -1];

// The sound a spawner member plays (HoldingMember::soundParams): the sound, two radii, a volume and a pitch.
struct SpawnSoundParams {
    s32 id;
    f32 outerRange;
    f32 innerRange;
    f32 baseVolume;
    f32 pitch;
};

// Handles a spawn message (from SendMessageAfterDelay, at once or when its delay is over): starts
// from a copy of the spawner's record, overrides it with what the message's flags carry (target,
// direction, a point or a frame, a scale), picks the count (the message's or random in the
// member's range), spawns the effects from the changed record and plays the member's sound at the
// spawn's center.
void HandleSpawnMessage(void* self, void* body)
{
    SpawnMessage* message = (SpawnMessage*)body;
    HoldingMember* member = (HoldingMember*)self;
    SpawnRecordView rec;
    ChainFrame frame;
    void* chain[3];
    Vec4 soundPos;
    Vec4 half;
    u128 scaleQuad;
    u128 original;
    rec = *(SpawnRecordView*)member->rec;

    s32 count;
    if (message->flags & SPAWN_MESSAGE_COUNT) {
        count = message->count;
    } else {
        count = (s32)RandomFloatInRange(member->countMin, member->countMax);
    }
    if (message->flags & SPAWN_MESSAGE_TARGET) rec.target = message->target;
    if (message->flags & SPAWN_MESSAGE_DIRECTION) rec.direction = message->direction;
    // The points: the message's single point, its frame in the member's parent, or the member's
    // own world frame.
    if (message->flags & SPAWN_MESSAGE_POINT) {
        rec.kind = SHAPE_POINT;
        rec.pointQuad = message->point;
    } else if (message->flags & SPAWN_MESSAGE_FRAME) {
        rec.frame = message->frame;
        rec.target = (s32)member->parent;
    } else {
        frame.Clear();
        ComputeChainedWorldFrame((MemberObject*)self, &frame.pos, &frame.rot);
        rec.frame = &frame;
        if (!(message->flags & SPAWN_MESSAGE_TARGET)) rec.target = (s32)member->parent;
    }
    // A scale (or a percent when it is 0) changes the spawn: fewer particles either way (count times
    // the scale below 1, over it above 1, never under half the member's most), the speed scaled by
    // the scale kept to 0.5..2 and the size curve by the scale (at least 0.5).
    if (message->flags & SPAWN_MESSAGE_SCALE) {
        if (rec.effectMode == 0) {
            f32 given = message->scale;
            f32 scale;
            if (given == 0.0f) scale = message->percent * 0.01f;
            else scale = given;
            if (scale < 1.0f) count = (s32)((f32)count * scale);
            else count = (s32)((f32)count / scale);
            s32 least = (s32)member->countMax / 2;
            count = least < count ? count : least;
            f32 ratio = ClampToRange((ValueRange*)g_spawnScaleRatioRange, scale);
            rec.speedMin = rec.speedMin * ratio;
            rec.speedMax = rec.speedMax * ratio;
            f32 smallest = 0.5f;
            scale = smallest >? scale;
            Quad16* size = &rec.size;
            StoreFloatAsQuadword(&scaleQuad, scale);
            u128 scaleBits = scaleQuad;
            CopyQuadword(&original, size);
            StoreQuadword((u128*)size, ScaleQuadword(scaleBits, original));
        }
    }
    if (rec.effectMode == 1) {
        if (message->flags & SPAWN_MESSAGE_EFFECT_SCALE) {
            rec.scaleMax = rec.scaleMin = message->scale;
        }
        if (message->flags & SPAWN_MESSAGE_FOUND) rec.found2 = message->found2;
    }
    // A chained member lets the spawn record its particle and effect owners.
    void* owners;
    if (member->chained != 0) {
        chain[0] = &member->particleOwner;
        chain[1] = &member->effectOwner;
        chain[2] = self;
        owners = chain;
    } else {
        owners = 0;
    }
    SpawnEffectsFromRecord(count, (EffectSpawnerRecord*)&rec, owners);
    // The sound plays at the spawn's center for its shape kind, carried to the world.
    if (member->soundParams != 0) {
        switch (rec.kind) {
        case SHAPE_POINT:
            soundPos = rec.point;
            break;
        case SHAPE_BOX:
            Vu0::Q(half) = Vu0::FromFloat(0.5f);
            Vu0::Q(soundPos) = Vu0::MulXSum(Vu0::Q(rec.point), Vu0::Q(half), Vu0::Q(rec.farCorner), Vu0::Q(half));
            break;
        case SHAPE_CURVE:
            // the curve's class is not known here: a pointer to its point at 0x18
            soundPos = **(Vec4**)(rec.object + 0x18);
            break;
        case SHAPE_SEGMENTS:
            soundPos = g_zeroVector;
            break;
        case SHAPE_MESH:
            soundPos = rec.meshExtent;
            break;
        }
        if (rec.frame != 0) {
            SpawnFrame* placed = (SpawnFrame*)rec.frame;
            Vu0::Q(soundPos) = Vu0::Add(Vu0::Rotate(placed->rot, Vu0::Q(soundPos)), Vu0::Q(placed->pos));
        }
        TransformPointBetweenFrames((PlacedObject*)rec.target, 0, &soundPos, &soundPos);
        SpawnSoundParams* sound = (SpawnSoundParams*)member->soundParams;
        StartSoundEffect(sound->id, 0, 0, &soundPos, sound->outerRange, sound->innerRange, sound->baseVolume, sound->pitch, 0.0f, 0, 0);
    }
}

// No common ancestor met yet in a nearest search (OBJECT_SEARCH_NEAREST).
#define SEARCH_NO_LEVEL 0x7FFFFFFF
// The finders' mark in bits 42 to 45 of PlacedObject::flags (PlacedObject::mark): on the asker's
// ancestors while a search runs, 1 + the ancestor's distance above the asker; 0 elsewhere.
#define SEARCH_MARK_SHIFT 42
#define SEARCH_MARK_BITS ((u64)0xF << SEARCH_MARK_SHIFT)

// Finds the member objects (class 0x77) among self's children: none gives *out = 0, one gives that
// one, and several are collected (up to MEMBER_GROUP_CAPACITY kept) in a new group object (class
// 0x78) made as a child of self.
void FindOrBuildMemberGroup(void** out, void* self)
{
    BaseObject* owner = (BaseObject*)self;
    void* found[32];
    s32 foundCount;
    s32 kept;
    s32 i;
    MemberGroup* group;

    foundCount = GatherObjectsOfClass(owner->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_CHILDREN, 0x77, self, sizeof(found) / sizeof(found[0]), found);
    switch (foundCount) {
    case 0:
        *out = 0;
        return;
    case 1:
        *out = found[0];
        return;
    }
    // Several: they go into a new group object (class 0x78) under self and leave their parents.
    group = (MemberGroup*)CreateTypedRecord(CLASS_GROUP_MEMBERS, owner->world, (BaseObject*)self, 0x202, -1);
    kept = MEMBER_GROUP_CAPACITY;
    if (foundCount < MEMBER_GROUP_CAPACITY) {
        kept = foundCount;
    }
    group->count = kept;
    CopyMemory(group->members, found, kept * sizeof(found[0]));
    for (i = 0; i < foundCount; i++) {
        MemberObject* member = (MemberObject*)found[i];
        if (i < group->count) {
            member->group = group;
        }
        member->desc->removeFromParent(member);
    }
    *out = group;
}

// Handles every queued message whose due time has arrived (HandleSpawnMessage on its owner) and
// returns the slot to the pool.
void DispatchDelayedMessages(World* self)
{
    ListFrame it;
    BeginListWalk::Of(&it, &self->delayedMessages);
    QueuedDelayedMessage* node;
    while ((node = NextInList<QueuedDelayedMessage>::Of(&it)) != 0) {
        if (!(g_gameClock.time < node->due)) {
            HandleSpawnMessage(node->owner, &node->body);
            RemoveFromList(&self->delayedMessages, node);
            PushFreeSlot(&self->delayedMessagePool, node);
        }
    }
    g_activeListFrames = it.prev;
}

LINKER_REMNANT(func_00159668);

// The modes of a crossfade animator (CrossfadeAnimator::mode).
enum CrossfadeMode {
    CROSSFADE_WAITING = 0,  // waits a random delay at the ratio's share of the frames
    CROSSFADE_FORWARD = 1,  // plays forward to the last frame
    CROSSFADE_HELD = 2,     // holds on the last frame
    CROSSFADE_BACK = 3      // plays back to the ratio's share of the frames
};

// Loads the base animator, then the second record key, scale, low and high limits and the limit.
void LoadCrossfadeAnimator(CrossfadeAnimator* self, AnimatorParams* src)
{
    LoadAnimatorBase(self, src);
    self->cursor2.flags = self->cursor.flags;
    self->recordKey2 = src->recordKey2;
    self->scale = src->crossfadeTime;
    self->lo = src->crossfadeWaitMin;
    self->hi = src->crossfadeWaitMax;
    self->limit = src->noWaitChance;
}

// Binds the first record, then looks up the second by its key (claiming it if the first one's owner
// is this animator), sets the frame count to the larger of the two and starts waiting.
void BindCrossfadeAnimator(CrossfadeAnimator* self)
{
    BindAnimatorRecord(self);
    AnimRecord* second = FindAnimRecord(self->recordKey2);
    self->cursor2.record = second;
    if (second != 0) {
        if (second->owner == 0) {
            if (self->cursor.record->owner == self) {
                second->owner = self;
            }
        }
    }
    s32 firstFrames = 0;
    if (self->cursor.record != 0) {
        firstFrames = self->cursor.record->count;
    }
    s32 secondFrames = 0;
    if (self->cursor2.record != 0) {
        secondFrames = self->cursor2.record->count;
    }
    self->mode = -1;
    self->count = (secondFrames < firstFrames) ? firstFrames : secondFrames;
    SetCrossfadeMode(self, CROSSFADE_WAITING);
}

// Switches the crossfade animator to a new mode, setting the position, step and level the new mode
// starts from, and stamps the time of the change.
void SetCrossfadeMode(CrossfadeAnimator* animator, s32 mode)
{
    if (animator->mode == mode) return;
    if (mode == CROSSFADE_FORWARD) goto store;
    if (mode < CROSSFADE_HELD) {
        if (mode == CROSSFADE_WAITING) goto waiting;
        animator->mode = mode;
        goto stamp;
    }
    if (mode == CROSSFADE_HELD) goto held;
    animator->mode = mode;
    goto stamp;

// Waiting: start at the ratio's share of the frames with a step that covers the rest, and wait a
// random time (none by the limit's chance).
waiting:
    {
        s32 frames = animator->count;
        f32 step = (f32)(frames << 1) * (1.0f - animator->ratio) / animator->scale;
        animator->pos = (f32)(frames - 1) * animator->ratio;
        animator->step = step;
        f32 chance = RandomFloatInRange(0.0f, 1.0f);
        if (chance < animator->limit) {
            animator->level = 0.0f;
        } else {
            animator->level = RandomFloatInRange(animator->lo, animator->hi);
        }
    }
    goto store;

// Held at the end: jump to the last frame.
held:
    {
        s32 last = animator->count - 1;
        if ((s32)animator->pos == last) {
            animator->mode = mode;
            goto stamp;
        }
        animator->pos = (f32)last;
    }

store:
    animator->mode = mode;

stamp:
    animator->modeChangeTime = g_gameTime;
}

// Per-frame step of a crossfade animator (count of 2 or more): waiting lasts level seconds,
// forward moves the position by step times dt to the last frame, held stays there while the ratio
// is 1 or more, and back moves down until the position falls to the ratio's share of the frames,
// then waits again. Each change goes through SetCrossfadeMode.
void StepCrossfadeAnimator(CrossfadeAnimator* animator, f32 dt)
{
    s32 count = animator->count;
    if (count < 2) return;
    s32 mode = animator->mode;
    switch (mode) {
    case CROSSFADE_WAITING:
        // Waiting out the random delay.
        if (animator->level <= g_gameTime - animator->modeChangeTime) mode = CROSSFADE_FORWARD;
        break;
    case CROSSFADE_FORWARD: {
        // Forward to the end, then hold on the last frame or, short of it, turn back.
        f32 step = animator->step * dt;
        f32 ahead = animator->pos + step;
        animator->pos = ahead;
        if ((f32)count <= ahead) {
            f32 back = ahead - step;
            animator->pos = back;
            mode = ((s32)back == count - 1) ? CROSSFADE_HELD : CROSSFADE_BACK;
        }
        break;
    }
    case CROSSFADE_HELD:
        // Held at the end while the ratio is 1 or more.
        if (animator->ratio < 1.0f) mode = CROSSFADE_BACK;
        break;
    case CROSSFADE_BACK: {
        // Back down to the ratio's share of the frames.
        f32 pos = animator->pos - animator->step * dt;
        animator->pos = pos;
        if (pos <= (f32)count * animator->ratio) mode = CROSSFADE_WAITING;
        break;
    }
    }
    // Change mode if asked and show the position's frame on both cursors.
    SetCrossfadeMode(animator, mode);
    SetCursorFrame(&animator->cursor, (s32)animator->pos);
    SetCursorFrame(&animator->cursor2, (s32)animator->pos);
}

// Sets the crossfade ratio; at 1 or more the animator holds on the last frame, otherwise it starts
// waiting again (the mode is cleared first so the wait restarts). Both cursors are put on the
// current frame.
void SetCrossfadeRatio(CrossfadeAnimator* self, f32 ratio)
{
    self->ratio = ratio;
    if (1.0f <= ratio) {
        SetCrossfadeMode(self, CROSSFADE_HELD);
    } else {
        self->mode = -1;
        SetCrossfadeMode(self, CROSSFADE_WAITING);
    }
    SetCursorFrame(&self->cursor, (s32)self->pos);
    SetCursorFrame(&self->cursor2, (s32)self->pos);
}

// Finds the cursor for a record in the base animator, else the second cursor if the key matches the
// second record's.
AnimCursor* FindCrossfadeCursor(CrossfadeAnimator* self, const AnimRecord* key)
{
    AnimCursor* cursor = FindAnimatorCursor(self, key);
    if (cursor == 0) {
        cursor = &self->cursor2;
        if ((key->key ^ self->recordKey2) != 0) {
            cursor = 0;
        }
    }
    return cursor;
}

// Per-frame step of a ramp of an object's level: adds rate times dt; it ends (and leaves the world)
// when the level reaches 0 (the owner then gets its slot 3, removeFromParent, called), when it reaches 1, or when
// the owner is no longer attached.
void StepObjectLevelRamp(WorldObjectNode* self, f32 dt)
{
    if (self->rate != 0.0f) {
        if (IsObjectAttached(self->owner) == 0) {
            RemoveObjectNodeFromWorld(self);
            return;
        }
    }
    f32 old = self->level;
    self->level = old + self->rate * dt;
    if (self->level <= 0.0f && old > 0.0f) {
        PlacedObject* owner = self->owner;
        owner->desc->removeFromParent(owner);
        RemoveObjectNodeFromWorld(self);
        return;
    }
    if (self->level >= 1.0f && old < 1.0f) {
        RemoveObjectNodeFromWorld(self);
    }
}

// Takes a node from the world's pool and appends it, with the object as owner, to the world's list
// for objects that run on the frame step clock or the one for those that do not.
WorldObjectNode* AddObjectNodeToWorld(PlacedObject* self)
{
    WorldObjectNode* node = (WorldObjectNode*)PopZeroedFreeSlot(&g_currentWorld->clockNodePool);
    node->owner = self;
    if (self->frameStepClock != 0) {
        AppendToList(&g_currentWorld->stepClockNodes, node);
    } else {
        AppendToList(&g_currentWorld->worldClockNodes, node);
    }
    return node;
}

// Unlinks the node from the world's list it is on, clears the owner's ramp node and returns the
// node to the pool.
void RemoveObjectNodeFromWorld(WorldObjectNode* node)
{
    if (node->owner->frameStepClock != 0) {
        RemoveFromList(&g_currentWorld->stepClockNodes, node);
    } else {
        RemoveFromList(&g_currentWorld->worldClockNodes, node);
    }
    node->owner->rampNode = 0;
    PushFreeSlot(&g_currentWorld->clockNodePool, node);
}

// Draws a full-screen color fill (a deferred request UpdateColorFade queues): builds the packet
// from the request's color and sends it to the VIF as a direct packet.
void DrawScreenFill(DeferredRequest* request)
{
    ScreenFillPacket packet;
    packet.value = *(s32*)&request->col;
    FillScreenColor(packet.buf, (Rgba4*)&packet.value, 0);
    PacketWriter* writer = &g_vifPacketWriter;
    BeginDmaTag(writer);
    WriteVifDirect(writer, sizeof(packet.buf) / 16, &packet, 0);  // in quadwords
    CloseDmaTag(writer);
}

// Per-frame step of a timed color fade: the color goes from the start color to the hold color
// over fadeInTime, stays for holdTime, then fades out over fadeOutTime; at the end it stops and
// leaves the world's fade list. Does nothing unless the element stack is in state 3 and the
// Binocucom screen is in neither state 1 nor 2 (its view up).
void UpdateColorFade(ColorFade* self)
{
    if (g_elementStack.state != ELEMENT_STACK_PLAY) return;
    s32 binocucomState = g_binocucomScreenState;
    if (binocucomState == 1) return;
    if (binocucomState == 2) return;
    FadeColor blended;
    Rgba4 from;
    Rgba4 to;

    // Which stretch of the fade the time is in; past the fade-out it stops.
    f32 elapsed = g_gameTime - self->startTime;
    f32 span;
    if (elapsed < self->fadeInTime) {
        from = self->startColor; to = self->holdColor;
        span = self->fadeInTime;
    } else {
        elapsed -= self->fadeInTime;
        if (elapsed < self->holdTime) {
            from = self->holdColor; to = self->holdColor;
            span = self->holdTime;
        } else {
            elapsed -= self->holdTime;
            if (!(elapsed < self->fadeOutTime)) {
                self->running = 0;
                RemoveFromList(&g_currentWorld->runningColorFades, self);
                return;
            }
            from = self->holdColor; to = self->endColor;
            span = self->fadeOutTime;
        }
    }
    // Blend the stretch's two colors and queue a full-screen fill of the result, at the stage
    // the fade's mode picks.
    f32 blend = elapsed / span;
    for (s32 i = 0; i < 4; i++)
        blended.c[i] = (s32)((1.0f - blend) * (&from.r)[i] + blend * (&to.r)[i]);
    FadeEffectRequest request;
    request.f = -1.0f;
    request.fn = (void*)DrawScreenFill;
    request.col = blended;
    switch (self->mode) {
    case 0: request.mode = 1; break;
    case 1: request.mode = 0x10; break;
    }
    QueueDeferredRequest((DeferredRequest*)&request);
}

// Starts the fade if it is not running: stamps the game time and appends it to the world's list of
// fades.
void StartColorFade(ColorFade* self)
{
    if (self->running == 0) {
        self->running = 1;
        self->startTime = g_gameTime;
        AppendToList(&g_currentWorld->runningColorFades, self);
    }
}

// Gives the world's hash list for the id n: the id times a large odd constant, masked to the 0x200
// lists.
ObjectList* GetHashedSlot(World* world, s32 n)
{
    return &world->hashLists[(n * 0x95675) & (sizeof(world->hashLists) / sizeof(world->hashLists[0]) - 1)];
}

// Tests one candidate against the search scope (see GatherObjectsWithId) and, if it passes,
// appends it to found (up to cap) and counts it. The marks the gather puts on root's ancestor chain
// (1 at root's own level) tell the walks up from the candidate where they meet that chain: the mark
// met first is the level of the candidate's nearest common ancestor with root. fromGroup is set
// for a member found through its group's id, which may then pass its own alias.
void CollectObjectInSearchScope(PlacedObject* self, s32 mode, s32 takeUnattached, s32 fromGroup, PlacedObject* root, s32 cap,
                   s32* count, PlacedObject** found, s32* nearestLevel)
{
    PlacedObject* up;
    PlacedObject* stop;
    switch (mode) {
    // A direct child of root.
    case OBJECT_SEARCH_CHILDREN:
        if (self->alias != 0 && fromGroup == 0) return;
        if (self->parent == root) goto add;
        return;
    // The nearest marked ancestor must be root's own level (mark 1), with no alias on the way.
    case OBJECT_SEARCH_DESCENDANTS:
        if (self->alias != 0 && fromGroup == 0) return;
        up = (PlacedObject*)self->parent;
        if (up == 0) return;
        do {
            u64 mark = up->mark;
            if (mark != 0) {
                if (mark == 1) goto add;
                return;
            }
            if (up->alias != 0) return;
            up = (PlacedObject*)up->parent;
        } while (up != 0);
        return;
    // root or one of its ancestors: the candidate carries a mark itself.
    case OBJECT_SEARCH_ANCESTORS:
        if (self->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            if (self->flags & SEARCH_MARK_BITS) goto add;
        }
        return;
    // The candidates whose nearest common ancestor with root is lowest (the lowest mark met going
    // up) win; a lower one restarts the list. Aliases on the way must be root's own group's, and a
    // candidate in no tree of root's counts only while nothing nearer has been found.
    case OBJECT_SEARCH_NEAREST:
        stop = 0;
        up = self;
        if ((self->desc->flags & CLASS_FLAG_PLACED_OBJECT) == 0) up = (PlacedObject*)self->parent;
        while (up != 0) {
            u64 upFlags = up->flags;
            if (upFlags & SEARCH_MARK_BITS) {
                s32 level = (s32)(up->flags >> SEARCH_MARK_SHIFT) & 0xF;
                u32 best = *nearestLevel;
                if (!(best < level)) {
                    if (!(level < best)) goto add;
                    *nearestLevel = level;
                    *count = 0;
                    *found = 0;
                    goto add;
                }
            }
            if (up == stop) return;
            if (up->alias != 0 && (up != self || fromGroup == 0)) {
                // The alias must be the one nearest root; the walk then stops at its parent.
                s32 rootAlias = -1;
                if (root != 0) {
                    for (PlacedObject* chain = root; chain; chain = (PlacedObject*)chain->parent) {
                        if (chain->alias != 0) { rootAlias = chain->alias->id; break; }
                    }
                }
                if (up->alias->id != rootAlias) return;
                stop = (PlacedObject*)up->parent;
            }
            up = (PlacedObject*)up->parent;
        }
        if (*nearestLevel != SEARCH_NO_LEVEL) return;
        goto add;
    // Any object (and where the tests above pass): attached unless unattached ones are wanted.
    case OBJECT_SEARCH_WORLD:
    add:
        if (takeUnattached == 0 && IsObjectAttached(self) == 0) return;
        if (*count < cap) found[*count] = self;
        (*count)++;
        return;
    default:
        return;
    }
}

// A member link of a group object's list at +0x2D0: the member and the next link.
struct GroupMemberLink {
    PlacedObject* obj;      // 0x00
    u8 pad04[4];
    GroupMemberLink* next;  // 0x08
};

// An object of a hashed id list (GetHashedSlot), read through the bucket's links (BaseObject's
// nextHashed): its id, the next in the bucket, and for a group (its class flag 0x100,
// ObjectGroup) the list of its members.
struct HashedObject {
    const BaseObjectDescriptor* desc;     // 0x00
    u8 pad04[4];
    s32 id;                 // 0x08
    HashedObject* nextHashed; // 0x0C
    u8 pad10[0x30 - 0x10];
    ObjectAlias* alias;         // 0x30
    u8 pad34[0x2D0 - 0x34];
    GroupMemberLink* members; // 0x2D0
};

// Collects the objects that have the given object id (from the world's hash table, a group counting
// through its members) and lie in the scope that flags' low byte names, up to max, and returns the
// count. Marks the scope's ancestor chain for the duration so CollectObjectInSearchScope can test it;
// OBJECT_SEARCH_UNATTACHED takes unattached objects, OBJECT_SEARCH_TRUE_COUNT returns the true count.
s32 GatherObjectsWithId(World* host, s32 flags, s32 id, void* root, s32 max, void* found)
{
    s32 count;
    s32 nearestLevel;
    PlacedObject* chainStart;
    PlacedObject* chain;
    ScopeMarker marker;
    // The id's hash slot is looked up here too, before the id is tested; the result goes unused.
    GetHashedSlot(host, id);
    if (id == -1) {
        return 0;
    }
    // The ancestor-walking scopes number root's ancestor chain (1 at root's own level); with no
    // root they take any object (none for the ancestors scope).
    s32 scope = flags & OBJECT_SEARCH_SCOPE_MASK;
    switch (scope) {
    case OBJECT_SEARCH_DESCENDANTS:
    case OBJECT_SEARCH_ANCESTORS:
    case OBJECT_SEARCH_NEAREST: {
        chainStart = (PlacedObject*)root;
        if (chainStart != 0 && !(chainStart->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            chainStart = (PlacedObject*)chainStart->parent;
        }
        chain = chainStart;
        s32 depth = 0;
        while (chain != 0) {
            depth++;
            chain->mark = depth;
            chain = (PlacedObject*)chain->parent;
        }
        nearestLevel = SEARCH_NO_LEVEL;
        if (root == 0) {
            if (scope == OBJECT_SEARCH_ANCESTORS) {
                return 0;
            }
            scope = OBJECT_SEARCH_WORLD;
        }
        break;
    }
    default:
        chainStart = 0;
        break;
    }
    // Test every object of the id in its hash chain; a group's members are tested in its place.
    count = 0;
    for (HashedObject* obj = (HashedObject*)GetHashedSlot(host, id)->head; obj != 0; obj = obj->nextHashed) {
        if (obj->id != id) {
            continue;
        }
        if (obj->desc->flags & CLASS_FLAG_OBJECT_GROUP) {
            for (GroupMemberLink* link = obj->members; link != 0; link = link->next) {
                CollectObjectInSearchScope(link->obj, scope, flags & OBJECT_SEARCH_UNATTACHED, 1, (PlacedObject*)root, max, &count, (PlacedObject**)found, &nearestLevel);
            }
        } else if (obj->alias == 0 || obj->alias->id != obj->id) {
            CollectObjectInSearchScope((PlacedObject*)obj, scope, flags & OBJECT_SEARCH_UNATTACHED, 0, (PlacedObject*)root, max, &count, (PlacedObject**)found, &nearestLevel);
        }
    }
    // Clear the marks again.
    for (chain = chainStart; chain != 0; chain = (PlacedObject*)chain->parent) {
        chain->mark = 0;
    }
    if (!(flags & OBJECT_SEARCH_TRUE_COUNT) && max < count) {
        count = max;
    }
    return count;
}

// Gathers the first object with the id in root's scope, with the given flags; null if none.
BaseObject* FindFirstObjectById(World* self, s32 flags, s32 id, void* root)
{
    BaseObject* out = 0;
    GatherObjectsWithId(self, flags | OBJECT_SEARCH_TRUE_COUNT, id, root, 1, &out);
    return out;
}

// Gathers the first attached object of the id nearest root in the tree (OBJECT_SEARCH_NEAREST; any
// in the world when root is 0); null if none.
BaseObject* FindNearestObjectById(World* self, s32 id, void* root)
{
    BaseObject* out = 0;
    GatherObjectsWithId(self, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_NEAREST, id, root, 1, &out);
    return out;
}

// Gathers the first attached object of the id below root, passing no alias
// (OBJECT_SEARCH_DESCENDANTS; any in the world when root is 0); null if none.
BaseObject* FindDescendantById(World* self, s32 id, void* root)
{
    BaseObject* out = 0;
    GatherObjectsWithId(self, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS, id, root, 1, &out);
    return out;
}

// True when the class at this index of the class descriptor table is the class id value or
// descends from it (as IsObjectOfKind, by index).
s32 IsClassOfKind(s32 index, s32 value)
{
    ClassKindNode* node = ((ClassKindNode**)g_classDescriptorTable)[index];
    while (node != 0) {
        if (node->id != value) {
            node = node->parent;
        } else {
            return 1;
        }
    }
    return 0;
}

// Collects the objects of the class id and its subclasses (IsObjectOfKind) that the search scope
// allows, up to max, into found, and returns how many there are (more than max with
// OBJECT_SEARCH_TRUE_COUNT). The ancestors' scope here walks up from an uninitialized local, the
// attached-children scope takes root's children, and the others scan the world's per-class chains
// (World::objectsByClass, from the class's index on while IsClassOfKind holds: a class's subclasses
// follow it in the table, except class 0x7D, which follows 0x6C, so a search for class 0x02 misses
// it), tested as GatherObjectsWithId does.
s32 GatherObjectsOfClass(World* world, u32 flags, s32 id, void* scope, s32 max, void* foundp)
{
    PlacedObject* root = (PlacedObject*)scope;
    PlacedObject** found = (PlacedObject**)foundp;
    s32 count;
    s32 nearestLevel;
    s32 kind;
    PlacedObject* obj;
    PlacedObject* chainStart;
    PlacedObject* chain;
    s32 depth;
    u32 classIndex;

    if (id == -1) {
        return 0;
    }
    // Without a root only scopes with bit 0 or 2 set (1, 4, 5) can find anything.
    if (root == 0 && (flags & 5) == 0) {
        return 0;
    }
    kind = flags & OBJECT_SEARCH_SCOPE_MASK;
    count = 0;
    // The ancestors scope: up the ancestors.
    if (kind == OBJECT_SEARCH_ANCESTORS) {
        // obj is read here before anything sets it: the walk starts from whatever it holds.
        if (!(obj->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            obj = (PlacedObject*)obj->parent;
        }
        for (; obj != 0; obj = (PlacedObject*)obj->parent) {
            if (IsObjectOfKind(obj, id) != 0 && ((flags & OBJECT_SEARCH_UNATTACHED) || IsObjectAttached(obj) != 0)) {
                if (count < max) {
                    found[count] = obj;
                }
                count++;
            }
        }
    } else if (kind == OBJECT_SEARCH_CHILDREN && !(flags & OBJECT_SEARCH_UNATTACHED)) {
        // The children scope (attached only): root's children.
        if (!(root->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            return 0;
        }
        for (obj = (PlacedObject*)root->children.head; obj != 0; obj = (PlacedObject*)obj->next) {
            if (IsObjectOfKind(obj, id) == 0) {
                continue;
            }
            if (count < max) {
                found[count] = obj;
            }
            count++;
        }
    } else {
        // Otherwise every object of the class and its subclasses (which follow it in the class
        // table, but for class 0x7D), tested as GatherObjectsWithId does, with root's ancestor
        // chain numbered.
        switch (kind) {
        case OBJECT_SEARCH_DESCENDANTS:
        case OBJECT_SEARCH_ANCESTORS:
        case OBJECT_SEARCH_NEAREST:
            chainStart = root;
            if (chainStart != 0 && !(chainStart->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
                chainStart = (PlacedObject*)chainStart->parent;
            }
            chain = chainStart;
            depth = 0;
            while (chain != 0) {
                depth++;
                chain->mark = depth;
                chain = (PlacedObject*)chain->parent;
            }
            nearestLevel = SEARCH_NO_LEVEL;
            break;
        default:
            chainStart = 0;
            break;
        }
        for (classIndex = id; classIndex < sizeof(world->objectsByClass) / sizeof(world->objectsByClass[0]) && IsClassOfKind(classIndex, id); classIndex++) {
            for (obj = (PlacedObject*)world->objectsByClass[classIndex]; obj != 0; obj = (PlacedObject*)obj->nextOfClass) {
                CollectObjectInSearchScope(obj, kind, flags & OBJECT_SEARCH_UNATTACHED, 0, root, max, &count, found, &nearestLevel);
            }
        }
        for (chain = chainStart; chain != 0; chain = (PlacedObject*)chain->parent) {
            chain->mark = 0;
        }
    }
    if (!(flags & OBJECT_SEARCH_TRUE_COUNT) && max < count) {
        count = max;
    }
    return count;
}

// The same as FindFirstObjectById, through the class-based gather.
PlacedObject* FindFirstObjectOfClass(World* self, s32 flags, s32 id, void* root)
{
    PlacedObject* out = 0;
    GatherObjectsOfClass(self, flags | OBJECT_SEARCH_TRUE_COUNT, id, root, 1, &out);
    return out;
}

// Gives the first object in the parent chain of list that is also in the parent chain of other.
BaseObject* FindCommonAncestor(BaseObject* list, BaseObject* other)
{
    for (BaseObject* mine = list; mine != 0; mine = mine->parent) {
        for (BaseObject* theirs = other; theirs != 0; theirs = theirs->parent) {
            if (mine == theirs) {
                return mine;
            }
        }
    }
    return 0;
}

LINKER_REMNANT(func_0015A8B0);

// Slot 0 of the scaling volume (init): initializes the placed object with current and target scale
// 1, and a scale ramp (the RampProfile's first three fields) of at most 1 a second, slowing to 0.2
// over the last 0.1 seconds.
void InitScalingVolume(ScalingVolume* self)
{
    InitPlacedObject(self);
    f32* ramp = self->v;
    self->targetScale = 1.0f;
    self->currentScale = 1.0f;
    ramp[0] = 1.0f;
    ramp[1] = 0.2f;
    ramp[2] = 0.1f;
}

// Loads the placed object, then its mesh tables (the volume's points and its face tree).
void LoadScalingVolume(ScalingVolume* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadMeshTables(stream, &self->pointCount, &self->points, &self->linkCount, &self->links);
}

// Updates the placed object and eases the scale toward its target with the ramp profile.
void UpdateScalingVolume(ScalingVolume* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    self->currentScale = ApproachValueWithRamp(self->currentScale, self->targetScale, g_frameDt, (RampProfile*)self->v, 0);
}

// Draws the placed object with its transform scaled uniformly by its current scale (at 0x2EC).
void DrawScalingVolume(ScalingVolume* self, void* camera, void* transform)
{
    ScaledDrawFrame frame;
    BuildUniformScaleAboutPoint(0, frame.scale, self->currentScale);
    BuildPlacedObjectTransform(self, (Quad16*)transform, (ScaledTransform*)frame.transform);
    // The product goes into the frame's own rows, then is copied over the transform.
    ((void (*)(Quad16*, Quad16*, Quad16*))MultiplyMatrices)(frame.product, frame.transform, frame.scale);
    frame.transform[0] = frame.product[0];
    frame.transform[1] = frame.product[1];
    frame.transform[2] = frame.product[2];
    frame.transform[3] = frame.product[3];
    DrawPlacedObject(self, camera, frame.transform);
}

// Tests a world point against the volume's face tree: the point is moved into the volume's frame
// and divided by its scale; false if the scale is almost zero.
s32 IsPointInsideObjectFaces(ScalingVolume* self, void* point)
{
    Vec4 localPoint;
    Vec4 inverseScale;
    if (self->currentScale < 0.0001f)
        return 0;
    TransformPointBetweenFrames(0, self, (Vec4*)point, &localPoint);
    Vu0::Q(inverseScale) = Vu0::FromFloat(1.0f / self->currentScale);
    Vu0::Q(localPoint) = Vu0::MulX(Vu0::Q(localPoint), Vu0::Q(inverseScale));
    return IsPointInsideFaceTree((FaceTreeNode*)self->links, (FacePoint*)&localPoint);
}

// The file's .data, 0x261F70 to 0x262180. The two packet streams (globals.h), whose labels are
// shorter than PacketWriter, are included from the disassembly. The spawn record's table is
// copied whole by InitSpawnRecord; the guards of that function's two statics (D_00261F70,
// D_00261F74) come ahead of it.
SpawnTable g_spawnRecordDefaults = { {
    { { 0, 0, 0, 0 } },
    { { 0, 45, 0, 0 } },
    { { 0x41C80000, 0, 0, 0 } },
    { { 0, 0, 0, 0 } },
    { { 0, 0x3F800000, 0, 0 } },
    { { 1, 0, 0, 0 } },
    { { 0, 0, 0xFFFFFFFF, 0 } },
    { { 0, 0x3F800000, 0, 0 } },
    { { 0, 0, 0, 0 } },
    { { 0xFFFFFFFF, 0xFFFFFFFF, 0, 0 } },
    { { 0x3F800000, 0, 0, 0 } },
    { { 0x3F800000, 0x3F800000, 0, 0 } },
    { { 0, 0, 0, 0 } },
} };
s32 g_surfaceContactSounds[74] = { 82, 83, 84, 85, 0, 46, 0, 0, 0x41F00000, 0, 0, 0, 0, 0, 0, 0, 0, 0x3F800000, 0, 0, 1, 0, 0, 0, 0, 0, 0xFFFFFFFF, 0, 0, 0x3F800000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 50, 0, 0, 0x41A00000, 0, 0, 0, 0, 0, 0, 0, 0, 0x3F800000, 0, 0, 1, 0, 0, 0, 0, 0, 0xFFFFFFFF, 0, 0, 0x3F800000, 0, 0, 0, 0, 0, 0, 0, 0 };
f32 g_spawnScaleRatioRange[2] = { 0.5f, 2.0f };
