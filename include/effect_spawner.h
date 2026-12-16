// SPDX-License-Identifier: CC0-1.0
// Class 0x50 (descriptor 0x350 bytes, parent 0x02), the effect spawner: a placed object that
// makes effects (include/effect.h) or particles (the particle system, class 0x4D) from a 0x200-byte
// spawn record (+0x2D0) shared with its copies, at a rate it paces by its mode
// (UpdateEffectSpawner), and resolves the objects its ids name after loading. Written for this
// project from what the game's code does.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every field at
// its offset. Class 0x4D's add-listener method also copies class 0x02's float at 0x80
// (include/placed_object.h) from it.
#ifndef EFFECT_SPAWNER_H
#define EFFECT_SPAWNER_H

#include "placed_object.h"
#include "path_curve.h"
#include "transform_object.h"
#include "shapes.h"   // Quad16
#include "functions/memory_set.h"

// A frame points are spawned in (EffectSpawnerRecord::frame, a spawn message's frame): a
// position, a rotation, and the velocity and spin it moves with (GenerateSpawnSetupPair). A record
// member fills the first two from its chained world frame (HandleSpawnMessage), a path follower's
// wheel the first three (EmitPathFollowerWheelParticles).
struct SpawnFrame {
    Vec4 pos;
    Mat3 rot;
    Vec4 vel;
    Vec4 spin;
    void Clear() { FillMemory(this, 0, sizeof(*this)); }
};

struct BufferedStream;
struct Collider;        // collider.h

// Two floats a random value is taken between (RandomFloatInRange), copied as one unaligned doubleword.
struct ParticleRange {
    f32 lo;
    f32 hi;
};

struct RecordMember;   // transform_object.h

// A triangle of a spawn mesh: its three vertex indexes and its area (ChooseSpawnPosition picks a
// triangle by area).
struct SpawnTriangle {
    s32 corner[3];
    f32 area;
};

// A mesh spawned on (a spawn record's kind 4 shape, ReadSpawnMesh reads it): its vertices with a
// unit normal each, its triangles and their summed area, and its extent.
struct SpawnMesh {
    s32 vertexCount;
    Vec4* vertices;
    s32 triangleCount;
    SpawnTriangle* triangles;
    Vec4* normals;
    f32 totalArea;
    u8 totalAreaPadding[8];
    Vec4 extent;            // where a spawn message's sound plays (HandleSpawnMessage)
};

// A link of a kind 3 spawn record (a segment between two objects points are spawned along):
// AddRangeEntry writes the ids, widths and radii, ResolveSpawnRecordTargets the objects, their
// distance and the weight, and ChooseSpawnPosition picks a link by weight.
struct SpawnLink {
    s32 ids[2];             // the ids of its two end objects
    f32 widthStart;         // the width at the first object
    f32 widthEnd;           // the width at the second object
    f32 radiusStart;        // the radius points are placed at around the first object
    f32 radiusEnd;          // and around the second
    PlacedObject* objs[2];  // the objects the ids name
    f32 distance;           // the distance between them
    f32 weight;             // the average width times the distance (the strip's area)
};

// The spawn record from its effect kind on (0x1B0..0x1F0) as SpawnEffectsAt copies it in, given
// brace-initialized by the splash burst (SpawnSurfaceContactEffects) with the spawn block
// (EffectSpawnData) as the other part, and by switched_collider.cpp's charm effect
// (g_switchedEffectParams).
struct __attribute__((aligned(16))) SpawnTail {
    s32 effectKind;         // (0x1B0)
    s32 trailKind;          // (0x1B4)
    s32 trailKindPadding[2];
    union {
        f32 curve0;         // (0x1C0): the effects' size curve (effectSizeCurve): k0, replaced by the scale
        u32 curve0Bits;
    };
    f32 curve1;             // (0x1C4): k1
    s32 curve2;             // (0x1C8): k2
    s32 curvePadding;
    union {
        f32 scaleMin;       // (0x1D0): the range each effect's scale is drawn from
        u32 scaleMinBits;
    };
    f32 scaleMax;           // (0x1D4)
    BaseObject* shownObject; // (0x1D8): the object each effect shows (found[0]); null keeps the kind's own
    BaseObject* hitMarkObject; // (0x1DC)
    Collider* collider;     // (0x1E0): the collider each effect is tested against (found[2], Effect::target);
                            //       the splash burst gives its liquid volume (SpawnSurfaceContactEffects)
    s32 ownerExclusive;     // (0x1E4): AcquireEffectOwner's exclusive (0: the shared owner, no collisions)
    s32 boundsMargin;       // (0x1E8): EffectSpawnerRecord::boundsMargin, left 0
    s32 boundsMarginPadding;
};

// The kinds of spawn shape (EffectSpawnerRecord::kind, ChooseSpawnPosition).
enum SpawnShapeKind {
    SPAWN_SHAPE_POINT,      // one point (sourcePoint)
    SPAWN_SHAPE_BOX,        // a random point in a box (box)
    SPAWN_SHAPE_CURVE,      // a stretch of a curve (keyCurve)
    SPAWN_SHAPE_SEGMENTS,   // cones along links between objects (links)
    SPAWN_SHAPE_MESH        // a mesh's surface (mesh)
};

// How a shape gives each spawn's direction (EffectSpawnerRecord::directionMode).
enum SpawnDirectionMode {
    SPAWN_DIRECTION_FIXED,              // the shape's direction
    SPAWN_DIRECTION_AWAY_FROM_POINT,    // from the shape's direction taken as a point to the spawn point
    SPAWN_DIRECTION_ALONG_SHAPE,        // along the curve or segment
    SPAWN_DIRECTION_ACROSS_SHAPE,       // across it: its tangent crossed with the shape's direction
    SPAWN_DIRECTION_FROM_CAMERA,        // the shape's direction turned with the camera
    SPAWN_DIRECTION_MESH_NORMAL         // the mesh's normal at the point
};

// How much of the anchor's (the record's target's) motion a spawn takes
// (EffectSpawnerRecord::anchorMotionMode, ConvertSpawnToAnchorSpace, GenerateSpawnSetupPair).
enum AnchorMotionMode {
    ANCHOR_MOTION_AT_ANCHOR = 0,    // turned, plus the anchor's velocity and spin at its own position
    ANCHOR_MOTION_AT_POINT = 1,     // turned, plus the anchor's velocity and spin at the spawn point
    ANCHOR_MOTION_TURN_ONLY = 2,    // turned with the anchor only
    ANCHOR_MOTION_NONE = 3          // the velocity left as generated (only the position is carried)
};

// How an effect spawner paces its spawns (EffectSpawner::mode; -1 until StartEffectSpawner picks).
enum SpawnerMode {
    SPAWNER_UNSET = -1,
    SPAWNER_STEADY,         // rate spawns a second
    SPAWNER_KEEP_COUNT,     // tops the live particles or effects up to targetCount
    SPAWNER_BURST,          // rate spawns at once, then a new rate (the next burst's count)
    SPAWNER_BURST_RATE      // rate (60 times a value of rateRange) * dt a frame: that value a frame at 60 frames a second, until a hold or a stop
};

// The flags of a spawn message (the first word of the message a member object's receive-message
// method takes, HandleSpawnMessage): which of its fields replace the spawner's record. Senders
// outside effect_spawner.cpp: agent.cpp, rat.cpp, panda_king_boss.cpp, bee.cpp,
// path_follower_helpers.cpp, chest_hunt.cpp, collectible.cpp, dart.cpp and effect.cpp.
enum SpawnMessageFlag {
    SPAWN_MESSAGE_TARGET = 0x01,    // the object whose frame the points are in
    SPAWN_MESSAGE_DIRECTION = 0x02, // the spawn direction
    SPAWN_MESSAGE_POINT = 0x04,     // a single point (shape kind 0)
    SPAWN_MESSAGE_SCALE = 0x08,     // scales the count, speed and size (effect mode 0)
    SPAWN_MESSAGE_EFFECT_SCALE = 0x10, // each effect's scale (effect mode 1)
    SPAWN_MESSAGE_FOUND = 0x20,     // the collider each effect is tested against (found[2], effect mode 1)
    SPAWN_MESSAGE_FRAME = 0x40,     // a frame the points are placed in
    SPAWN_MESSAGE_COUNT = 0x80      // the number of effects
};

// What a spawn record spawns (EffectSpawnerRecord::effectMode).
enum SpawnEffectMode {
    SPAWN_EFFECT_MODE_PARTICLES = 0,    // particles, in a particle system (EmitParticleChunk)
    SPAWN_EFFECT_MODE_EFFECTS = 1,      // individual effects of effectKind (SpawnRecordEffects); starting
                                        // a spawner with an effectKind sets it
};

// The spawn record the spawner points to (LoadEffectSpawner makes it, GetOwnSpawnRecord makes it
// the spawner's own before a change, ResolveEffectSpawnerLinks fills it from the ids). Its parts,
// in order: the shape the points are chosen on (0x10..0x84, SpawnShape in effect_spawner.cpp), the
// placement and motion block (0xA0..0x120, EffectSpawnData), the particles' look (0x130..0x1AC,
// the particle system's, ApplySpawnRecordLook) and the effects' parameters (0x1B0..0x200,
// SpawnRecordEffects). Several views of it exist in effect_spawner.cpp, each naming the part its
// reader uses (LookSource, SpawnRecordParts, SpawnArraysRecord, ...).
struct __attribute__((aligned(16))) EffectSpawnerRecord {
    s32 uses;               // objects sharing it
    u8 usesPadding[12];
    s32 kind;               // the shape the points are chosen on (SpawnShapeKind)
    u8 kindPadding[12];
    union {
        struct {
            union {
                PathCurve* keyCurve;     // the key-frame curve found by index (LoadEffectSpawner)
                s32 linkCount;           // kind 3's links (AddRangeEntry), or a value taken from another
                                         // object (ResolveEffectSpawnerLinks)
            };
            SpawnLink* links;       // kind 3's links
            f32 linkWeight;         // the sum of the links' weights (ResolveSpawnRecordTargets)
            u8 linksPadding[20];
        };
        Vec4 sourcePoint;   // a point (PlaceEffectAtSource)
        Vec4 box[2];        // kind 1's box: two corners (WrapSpawnerParticlesIntoBox)
        SpawnMesh mesh;     // kind 4's mesh (ReadSpawnMesh)
    };
    s32 directionMode;      // how each point's direction is chosen (SpawnDirectionMode, ChooseSpawnPosition)
    u8 directionModePadding[12];
    Vec4 direction;         // the shape's direction (a point for SPAWN_DIRECTION_AWAY_FROM_POINT)
    ParticleRange jitter;   // how far each point is pushed along its direction (ChooseSpawnPosition)
    SpawnFrame* frame;      // a frame the record's points are placed in (GenerateSpawnSetupPair)
    BaseObject* target;     // the object whose frame the points are given in (the spawner itself unless an id names another)
    s32 anchorMotionMode;   // how much of the target's motion a spawn takes (AnchorMotionMode: ConvertSpawnToAnchorSpace, GenerateSpawnSetupPair)
    u8 anchorMotionModePadding[28];
    ParticleRange speed;    // the range of each spawn's speed (SpawnPlacement::speed)
    u8 spawnBlockRest[104]; // the rest of the spawn block (EffectSpawnData from the flatten on),
                            // read through SpawnPlacement, LookSource and SpawnRecordParts
    Quad16 effectAlphaCurve; // the opacity over the fraction of life: each effect's alpha curve (SpawnRecordEffects), a particle's opacity (the particle system's first curve)
    s32 effectMode;         // what the record spawns (SpawnEffectMode)
    u8 effectModePadding[12];
    union {
        struct {
            s32 motionMode;         // how its particles move (ParticleMotionMode, the particle system's motionMode,
                                    // ApplySpawnRecordLook); PARTICLE_MOTION_CURVED needs the second ends
                                    // (GenerateSpawnSetupPair) and an extra record (EmitParticleChunk)
            s32 textureKey;         // the key of the particles' texture record (SetParticleTextureRecord)
            u8 textureKeyPadding[8];
            f32 sizeCurve[4];       // a particle's size over the fraction of its life (LookSourceTail::sizeCurve)
            f32 frameCurve[4];      // its texture frame over its age (LookSourceTail::frameCurve)
            f32 colorWeightCurve[4]; // its color's weight with pairedColors (LookSourceTail::colorWeightCurve)
            s32 framesOverLife;     // nonzero, the texture frames run through once over the life
            f32 frameCycleTime;     // nonzero, the time the texture frames run through once in
            s32 randomFirstFrame;   // set, each particle starts at a random texture frame (EmitParticleChunk)
            s32 colorCount;
            u8* colors;             // four bytes each; each particle takes one at random
            s32 pairedColors;       // the colors go in pairs (ParticleSystem::pairedColors)
            s32 memberId;           // the id of the member object (0x18C) ResolveSpawnRecordTargets looks up while effectMode is SPAWN_EFFECT_MODE_PARTICLES; -1 for none
        };
        SpawnRecordColors colorList; // colorCount, colors and pairedColors as ReadSpawnRecordColors fills them
    };
    RecordMember* member;   // the member object the record belongs to (its rec at 0x90 is this record)
    s32 spriteKind;         // how its particles are drawn (ParticleSpriteKind: plain, stretched, spinning)
    f32 stretchScale;       // a stretched particle spans its velocity times this times the frame step
    s32 fixedTurnDirection; // clear, a spinning sprite moving up the screen turns the other way (EmitParticleChunk)
    ParticleRange turnRateRange; // the range of a spinning sprite's turn rate, in radians a second
    s32 randomAngle;        // set, each spinning sprite starts at a random angle
    u8 randomAnglePadding[8];
    s32 effectKind;         // the EffectKind each spawn is made as, -1 for particles; set, starting the
                            // spawner sets effectMode (StartEffectSpawner). A record member's spawn message where
                            // a body crosses a liquid volume's surface also sets the scale for kind 4 and the
                            // collider for kind 2 (BroadcastSpawnAtPoint, UpdatePlayerWaterContact)
    s32 trailKind;          // the kind of effect trailing each effect (SetTrailSegmentAnchor), -1 for none
    u8 trailKindPadding[8];
    f32 effectSizeCurve[3]; // each effect's size curve over the fraction of its life, k0 replaced by a scale drawn from effectScaleRange (SpawnRecordEffects, AimEffectAtNearestObject)
    u8 effectSizeCurvePadding[4];
    ParticleRange effectScaleRange; // the range each effect's scale is drawn from (SpawnRecordEffects)
    BaseObject* found[3];   // the objects the spawner's ids name: the object each effect shows (Effect::object),
                            // the object a projectile's hit mark shows (CopyEffectSourceIds) and the
                            // collider each effect is tested against (Effect::target)
    s32 ownerExclusive;     // AcquireEffectOwner's exclusive: 1 takes an owner whose effects collide (CollideEffects)
    f32 boundsMargin;
    u8 boundsMarginPadding[4];
    union {
        f32 radius;         // kind 24's radius, the effect's own (RandomizeEffectSpin); 25 by default (SetSpawnRecordKind)
        s32 kindFlag;       // kinds 19 and 23: the effect's facesCamera or strikes (CopyEffectSourceIds, PlaceEffectAtSource)
        s32 targetId;       // kind 27: the id of the object it sends messages to (ResolveEffectTarget); -1 by default
    };
    union {
        s32 placedMode;     // kind 23: the effect's mode (PlaceEffectAtSource)
        f32 bounce;         // kind 24's bounce, the effect's own (RandomizeEffectSpin); 0.8 by default
        f32 messageRate;    // kind 27's messages per unit of time, the effect's own (ResolveEffectTarget); 10 by default
    };
    f32 friction;           // kind 24's friction, the effect's own (RandomizeEffectSpin); 0.8 by default
    u8 reserved[4];
};

typedef char check_Rec50[sizeof(EffectSpawnerRecord) == 0x200 ? 1 : -1];

struct EffectSpawner : PlacedObject {
    EffectSpawnerRecord* rec;
    s32 mode;               // SpawnerMode: SPAWNER_UNSET at setup, chosen when it starts (StartEffectSpawner)
    s32 remaining;          // -1 at setup
    union {
        struct {
            f32 rateMin;    // 10.0 at setup
            f32 rateMax;    // 10.0 at setup
        };
        ParticleRange rateRange;  // the range rate is drawn from: spawns a second, or a burst's count (SPAWNER_BURST)
    };
    s32 scaleByVolume;      // set, the volume of the record's box scales the rate
    f32 chance;             // the chance a burst is followed by a hold (StartEffectSpawner, UpdateEffectSpawner)
    ParticleRange holdTime; // how long such a hold lasts
    f32 targetCount;        // nonzero, the live particles or effects kept topped up to it (SPAWNER_KEEP_COUNT)
    union {
        s64 firstIds;       // targetId and objectId, tested together against -1
        struct {
            s32 targetId;   // the object the record's points are placed in (EffectSpawnerRecord::target); -1, the spawner itself
            s32 objectId;   // the object each effect shows (EffectSpawnerRecord::found[0])
        };
    };
    s32 colliderId;         // the collider each effect is tested against (found[2], kept only when of class 0x03)
    s32 hitMarkId;          // the object a projectile effect's hit mark shows (found[1])
    s32 triggered;          // set, a burst spawner starts stopped and stops again after each burst, so it bursts once per ResumeEffectSpawner
    s32 linkSourceId;       // an object whose word at 0x34 becomes the record's linkCount and whose object at 0x18 its target
    s32 sharedId;           // -1 at setup
    ObjectList feeders;     // the spawners that feed this shared one (StartEffectSpawner), linked through feederLink
    EffectSpawner* feederLink[2]; // this spawner's link in a shared spawner's feeder list: next, previous
    f32 rate;               // spawns a second (SPAWNER_STEADY, SPAWNER_KEEP_COUNT), a burst's count (SPAWNER_BURST) or 60 times
                            // the spawns a second (SPAWNER_BURST_RATE), drawn from rateRange (StartEffectSpawner, RandomizeEffectSpawnerRate)
    f32 rateInterval;       // how often a steady spawner draws a new rate (1.0)
    f32 nextRateTime;       // when it next does (TIME_NEVER for a burst spawner)
    f32 rateScale;          // the spawn rate's factor: 1.0, the volume of the record's box scaled, or a path follower's nitro fade (EmitPathFollowerWheelParticles)
    f32 margin;             // half the side of the box around the target its points wrap in (WrapSpawnerParticlesIntoBox)
    f32 spawnRemainder;     // the fraction of a spawn carried to the next frame (UpdateEffectSpawner)
    f32 heldUntil;          // the game time it spawns nothing until (IsEffectSpawnerHeld); -1.0 at setup
    BaseObject* effectOwner; // the effect owner (class 0x1E) its effects go to, which it listens to; let go when it ends (the notification handler)
    BaseObject* particleOwner; // the particle system (class 0x4D) its particles go to, likewise
    s32 changed;            // set when its record or settings change; the next update hands the record's look to its owners and redraws the rate (RandomizeEffectSpawnerRate)
};

typedef char check_EffectSpawner[sizeof(EffectSpawner) == 0x350 ? 1 : -1];

#endif
