// SPDX-License-Identifier: CC0-1.0
// Class 0x50 (descriptor 0x350 bytes, parent 0x02), the effect spawner: a placed object that
// makes effects (include/effect.h) or particles (the particle system, class 0x4D) from a 0x200-byte
// spawn record (+0x2D0) shared with its copies, at a rate it paces by its mode
// (UpdateEffectSpawner), and resolves the objects its ids name after loading. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every field at
// its retail offset. Class 0x4D's add-listener method also copies class 0x02's float at 0x80
// (include/placed_object.h) from it.
#ifndef EFFECT_SPAWNER_H
#define EFFECT_SPAWNER_H

#include "placed_object.h"
#include "path_curve.h"
#include "transform_object.h"
#include "shapes.h"   // Quad16

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// A frame points are spawned in (EffectSpawnerRecord::frame, a spawn message's frame): a
// position, a rotation, and the velocity and spin it moves with (GenerateSpawnSetupPair). A record
// member fills the first two from its chained world frame (HandleSpawnMessage), a path follower's
// wheel the first three (EmitPathFollowerWheelParticles).
struct SpawnFrame {
    Vec4 pos;               // 0x00
    Mat3 rot;               // 0x10
    Vec4 vel;               // 0x40
    Vec4 spin;              // 0x50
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
    s32 corner[3];          // 0x00
    f32 area;               // 0x0C
};

// A mesh spawned on (a spawn record's kind 4 shape, ReadSpawnMesh reads it): its vertices with a
// unit normal each, its triangles and their summed area, and its extent.
struct SpawnMesh {
    s32 vertexCount;        // 0x00
    Vec4* vertices;         // 0x04
    s32 triangleCount;      // 0x08
    SpawnTriangle* triangles; // 0x0C
    Vec4* normals;          // 0x10
    f32 totalArea;          // 0x14
    u8 pad18[0x20 - 0x18];
    Vec4 extent;            // 0x20: where a spawn message's sound plays (HandleSpawnMessage)
};

// A link of a kind 3 spawn record (a segment between two objects points are spawned along):
// AddRangeEntry writes the ids, widths and radii, ResolveSpawnRecordTargets the objects, their
// distance and the weight, and ChooseSpawnPosition picks a link by weight.
struct SpawnLink {
    s32 ids[2];             // 0x00: the ids of its two end objects
    f32 widthStart;         // 0x08: the width at the first object
    f32 widthEnd;           // 0x0C: the width at the second object
    f32 radiusStart;        // 0x10: the radius points are placed at around the first object
    f32 radiusEnd;          // 0x14: and around the second
    PlacedObject* objs[2];  // 0x18: the objects the ids name
    f32 distance;           // 0x20: the distance between them
    f32 weight;             // 0x24: the average width times the distance (the strip's area)
};

// The spawn record from its effect kind on (0x1B0..0x1F0) as SpawnEffectsAt copies it in, given
// brace-initialized by the splash burst (SpawnSurfaceContactEffects) with the spawn block
// (EffectSpawnData) as the other part, and by switched_collider.cpp's charm effect
// (g_switchedEffectParams).
struct __attribute__((aligned(16))) SpawnTail {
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
    BaseObject* shownObject; // 0x28 (0x1D8): the object each effect shows (found[0]); null keeps the kind's own
    BaseObject* hitMarkObject; // 0x2C (0x1DC)
    Collider* collider;     // 0x30 (0x1E0): the collider each effect is tested against (found[2], Effect::target);
                            //       the splash burst gives its liquid volume (SpawnSurfaceContactEffects)
    s32 ownerExclusive;     // 0x34 (0x1E4): AcquireEffectOwner's exclusive (0: the shared owner, no collisions)
    s32 boundsMargin;       // 0x38 (0x1E8): EffectSpawnerRecord::boundsMargin, left 0 (its bits)
    s32 f3C;                // 0x3C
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
// outside effect_spawner.cpp: agent.cpp, object_gatherer.cpp, panda_king_boss.cpp,
// path_follower_helpers.cpp, object_cycler.cpp, pair_controller.cpp and effect.cpp (the last four
// still write the flags as numbers).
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

// The spawn record the spawner points to (LoadEffectSpawner makes it, GetOwnSpawnRecord makes it
// the spawner's own before a change, ResolveEffectSpawnerLinks fills it from the ids). Its parts,
// in order: the shape the points are chosen on (0x10..0x84, SpawnShape in effect_spawner.cpp), the
// placement and motion block (0xA0..0x120, EffectSpawnData), the particles' look (0x130..0x1AC,
// the particle system's, ApplySpawnRecordLook) and the effects' parameters (0x1B0..0x200,
// SpawnRecordEffects). Several views of it exist in effect_spawner.cpp, each naming the part its
// reader uses (LookSource, SpawnRecordParts, SpawnArraysRecord, ...).
struct __attribute__((aligned(16))) EffectSpawnerRecord {
    s32 uses;               // 0x00: objects sharing it
    u8 pad04[0x10 - 0x04];
    s32 kind;               // 0x10: the shape the points are chosen on (SpawnShapeKind)
    u8 pad14[0x20 - 0x14];
    union {
        struct {
            union {
                PathCurve* keyCurve;     // 0x20: the key-frame curve found by index (LoadEffectSpawner)
                s32 linkCount;           // 0x20: kind 3's links (AddRangeEntry), or a value taken from another
                                         // object (ResolveEffectSpawnerLinks)
            };
            SpawnLink* links;       // 0x24: kind 3's links
            f32 linkWeight;         // 0x28: the sum of the links' weights (ResolveSpawnRecordTargets)
            u8 pad2C[0x40 - 0x2C];
        };
        Vec4 sourcePoint;   // 0x20: a point (PlaceEffectAtSource)
        f32 box[8];         // 0x20: kind 1's box: two corners (WrapSpawnerParticlesIntoBox)
        SpawnMesh mesh;     // 0x20: kind 4's mesh (ReadSpawnMesh)
    };
    s32 directionMode;      // 0x50: how each point's direction is chosen (SpawnDirectionMode, ChooseSpawnPosition)
    u8 pad54[0x60 - 0x54];
    Vec4 direction;         // 0x60: the shape's direction (a point for SPAWN_DIRECTION_AWAY_FROM_POINT)
    ParticleRange jitter;   // 0x70: how far each point is pushed along its direction (ChooseSpawnPosition)
    SpawnFrame* frame;      // 0x78: a frame the record's points are placed in (GenerateSpawnSetupPair)
    BaseObject* target;     // 0x7C: the object whose frame the points are given in (the spawner itself unless an id names another)
    s32 anchorMotionMode;   // 0x80: how much of the target's motion a spawn takes (AnchorMotionMode: ConvertSpawnToAnchorSpace, GenerateSpawnSetupPair)
    u8 pad84[0xA0 - 0x84];
    ParticleRange speed;    // 0xA0: the range of each spawn's speed (SpawnPlacement::speed)
    u8 padA8[0x110 - 0xA8];
    Quad16 effectAlphaCurve; // 0x110: the opacity over the fraction of life: each effect's alpha curve (SpawnRecordEffects), a particle's opacity (the particle system's first curve)
    s32 effectMode;         // 0x120: 1 when the record spawns individual effects
    u8 pad124[0x130 - 0x124];
    union {
        struct {
            s32 motionMode;         // 0x130: how its particles move (the particle system's motionMode, ApplySpawnRecordLook):
                                    // 0 by the velocity step, 1 still, 2 each along a curve to a second end
                                    // (GenerateSpawnSetupPair), which needs an extra record (EmitParticleChunk)
            s32 textureKey;         // 0x134: the key of the particles' texture record (SetParticleTextureRecord)
            u8 pad138[0x140 - 0x138];
            f32 sizeCurve[4];       // 0x140: a particle's size over the fraction of its life (LookSourceTail::sizeCurve)
            f32 frameCurve[4];      // 0x150: its texture frame over its age (LookSourceTail::frameCurve)
            f32 colorWeightCurve[4]; // 0x160: its color's weight with pairedColors (LookSourceTail::colorWeightCurve)
            s32 framesOverLife;     // 0x170: nonzero, the texture frames run through once over the life
            f32 frameCycleTime;     // 0x174: nonzero, the time the texture frames run through once in
            s32 randomFirstFrame;   // 0x178: set, each particle starts at a random texture frame (EmitParticleChunk)
            s32 colorCount;         // 0x17C
            u8* colors;             // 0x180: four bytes each; each particle takes one at random
            s32 pairedColors;       // 0x184: the colors go in pairs (ParticleSystem::pairedColors)
            s32 memberId;           // 0x188: the id of the member object (0x18C) ResolveSpawnRecordTargets looks up while effectMode is 0; -1 for none
        };
        CappedWordList streamIds;    // 0x130: the ids the record reads from the stream
    };
    RecordMember* member;   // 0x18C: the member object the record belongs to (its rec at 0x90 is this record)
    s32 spriteKind;         // 0x190: how its particles are drawn (ParticleSpriteKind: plain, stretched, spinning)
    f32 stretchScale;       // 0x194: a stretched particle spans its velocity times this times the frame step
    s32 fixedTurnDirection; // 0x198: clear, a spinning sprite moving up the screen turns the other way (EmitParticleChunk)
    ParticleRange turnRateRange; // 0x19C: the range of a spinning sprite's turn rate, in radians a second
    s32 randomAngle;        // 0x1A4: set, each spinning sprite starts at a random angle
    u8 pad1A8[0x1B0 - 0x1A8];
    s32 effectKind;         // 0x1B0: the EffectKind each spawn is made as, -1 for particles; set, starting the
                            // spawner sets effectMode (StartEffectSpawner). A record member's spawn message where
                            // a body crosses a liquid volume's surface also sets the scale for kind 4 and the
                            // collider for kind 2 (BroadcastSpawnAtPoint, UpdatePlayerWaterContact)
    s32 trailKind;          // 0x1B4: the kind of effect trailing each effect (SetTrailSegmentAnchor), -1 for none
    u8 pad1B8[0x1C0 - 0x1B8];
    f32 effectSizeCurve[3]; // 0x1C0: each effect's size curve over the fraction of its life, k0 replaced by a scale drawn from effectScaleRange (SpawnRecordEffects, AimEffectAtNearestObject)
    u8 pad1CC[0x1D0 - 0x1CC];
    ParticleRange effectScaleRange; // 0x1D0: the range each effect's scale is drawn from (SpawnRecordEffects)
    BaseObject* found[3];   // 0x1D8: the objects the spawner's ids name: the object each effect shows (Effect::object),
                            // the object a projectile's hit mark shows (CopyEffectSourceIds) and the
                            // collider each effect is tested against (Effect::target)
    s32 ownerExclusive;     // 0x1E4: AcquireEffectOwner's exclusive: 1 takes an owner whose effects collide (CollideEffects)
    f32 boundsMargin;       // 0x1E8
    u8 pad1EC[0x1F0 - 0x1EC];
    union {
        f32 radius;         // 0x1F0: kind 24's radius, the effect's own (RandomizeEffectSpin); 25 by default (SetSpawnRecordKind)
        s32 kindFlag;       // 0x1F0: kinds 19 and 23: the effect's facesCamera or strikes (CopyEffectSourceIds, PlaceEffectAtSource)
        s32 targetId;       // 0x1F0: kind 27: the id of the object it sends messages to (ResolveEffectTarget); -1 by default
    };
    union {
        s32 placedMode;     // 0x1F4: kind 23: the effect's mode (PlaceEffectAtSource)
        f32 bounce;         // 0x1F4: kind 24's bounce, the effect's own (RandomizeEffectSpin); 0.8 by default
        f32 messageRate;    // 0x1F4: kind 27's messages per unit of time, the effect's own (ResolveEffectTarget); 10 by default
    };
    f32 friction;           // 0x1F8: kind 24's friction, the effect's own (RandomizeEffectSpin); 0.8 by default
    u8 pad1FC[0x200 - 0x1FC];
};

typedef char check_Rec50[sizeof(EffectSpawnerRecord) == 0x200 ? 1 : -1];

struct EffectSpawner : PlacedObject {
    EffectSpawnerRecord* rec; // 0x2D0
    s32 mode;               // 0x2D4: SpawnerMode: SPAWNER_UNSET at setup, chosen when it starts (StartEffectSpawner)
    s32 remaining;          // 0x2D8: -1 at setup
    union {
        struct {
            f32 rateMin;    // 0x2DC: 10.0 at setup
            f32 rateMax;    // 0x2E0: 10.0 at setup
        };
        ParticleRange rateRange;  // 0x2DC: the range rate is drawn from: spawns a second, or a burst's count (SPAWNER_BURST)
    };
    s32 scaleByVolume;      // 0x2E4: set, the volume of the record's box scales the rate
    f32 chance;             // 0x2E8: the chance a burst is followed by a hold (StartEffectSpawner, UpdateEffectSpawner)
    ParticleRange holdTime; // 0x2EC: how long such a hold lasts
    f32 targetCount;        // 0x2F4: nonzero, the live particles or effects kept topped up to it (SPAWNER_KEEP_COUNT)
    union {
        s64 firstIds;       // 0x2F8: targetId and objectId, tested together against -1
        struct {
            s32 targetId;   // 0x2F8: the object the record's points are placed in (EffectSpawnerRecord::target); -1, the spawner itself
            s32 objectId;   // 0x2FC: the object each effect shows (EffectSpawnerRecord::found[0])
        };
    };
    s32 colliderId;         // 0x300: the collider each effect is tested against (found[2], kept only when of class 0x03)
    s32 hitMarkId;          // 0x304: the object a projectile effect's hit mark shows (found[1])
    s32 triggered;          // 0x308: set, a burst spawner starts stopped and stops again after each burst, so it bursts once per ResumeEffectSpawner
    s32 linkSourceId;       // 0x30C: an object whose word at 0x34 becomes the record's linkCount and whose object at 0x18 its target
    s32 sharedId;           // 0x310: -1 at setup
    ObjectList feeders;     // 0x314: the spawners that feed this shared one (StartEffectSpawner), linked through feederLink
    EffectSpawner* feederLink[2]; // 0x320: this spawner's link in a shared spawner's feeder list: next, previous
    f32 rate;               // 0x328: spawns a second (SPAWNER_STEADY, SPAWNER_KEEP_COUNT), a burst's count (SPAWNER_BURST) or 60 times
                            // the spawns a second (SPAWNER_BURST_RATE), drawn from rateRange (StartEffectSpawner, RandomizeEffectSpawnerRate)
    f32 rateInterval;       // 0x32C: how often a steady spawner draws a new rate (1.0)
    f32 nextRateTime;       // 0x330: when it next does (TIME_NEVER for a burst spawner)
    f32 rateScale;          // 0x334: the spawn rate's factor: 1.0, the volume of the record's box scaled, or a path follower's nitro fade (EmitPathFollowerWheelParticles)
    f32 margin;             // 0x338: half the side of the box around the target its points wrap in (WrapSpawnerParticlesIntoBox)
    f32 spawnRemainder;     // 0x33C: the fraction of a spawn carried to the next frame (UpdateEffectSpawner)
    f32 heldUntil;          // 0x340: the game time it spawns nothing until (IsEffectSpawnerHeld); -1.0 at setup
    BaseObject* effectOwner; // 0x344: the effect owner (class 0x1E) its effects go to, which it listens to; let go when it ends (the notification handler)
    BaseObject* particleOwner; // 0x348: the particle system (class 0x4D) its particles go to, likewise
    s32 changed;            // 0x34C: set when its record or settings change; the next update hands the record's look to its owners and redraws the rate (RandomizeEffectSpawnerRate)
};

typedef char check_EffectSpawner[sizeof(EffectSpawner) == 0x350 ? 1 : -1];

void InitEffectSpawner(EffectSpawner* self);                       // init method
void CopyEffectSpawner(EffectSpawner* self, EffectSpawner* src);   // copy method
void LoadEffectSpawner(EffectSpawner* self, BufferedStream* stream); // load method
void ReleaseEffectSpawnerHeld(EffectSpawner* self, s32 mode, BaseObject* p); // notification handler
void ResolveEffectSpawnerLinks(EffectSpawner* self);               // post-load method

#endif
