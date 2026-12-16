// SPDX-License-Identifier: CC0-1.0
// EffectSpawner (descriptor 0x350 bytes, parent PlacedObject), the effect spawner: a placed object
// that makes effects (include/effect.h) or particles (the particle system) from a 0x200-byte spawn
// record (rec) shared with its copies, at a rate it paces by its mode (UpdateEffectSpawner), and
// resolves the objects its ids name after loading.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every field at
// its offset. ParticleSystem's add-listener method also copies PlacedObject::fadeDistanceFar
// (include/placed_object.h) from it.
#ifndef EFFECT_SPAWNER_H
#define EFFECT_SPAWNER_H

#include "placed_object.h"
#include "path_curve.h"
#include "transform_object.h"
#include "shapes.h"   // Quad16
#include "functions/memory_set.h"

// A frame points are spawned in (SpawnShape::frame, a spawn message's frame): a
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
struct EffectOwner;     // effect_owner.h
struct ParticleSystem;  // particle_system.h

// Two floats a random value is taken between (RandomFloatInRange), copied as one unaligned
// doubleword. Its first float is a union's member, as Quadratic16's is (include/shapes.h).
struct ParticleRange {
    union {
        f32 lo;
        u32 loBits;
    };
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

// How each effect of a spawn record in effect mode is made (EffectSpawnerRecord::output.effects,
// SpawnRecordEffects). SpawnEffectsAt copies one whole into its record: the splash burst's
// (SpawnSurfaceContactEffects) or the charm effect's (g_switchedEffectParams).
struct SpawnEffectParams {
    s32 kind;               // the EffectKind each spawn is made as, -1 for particles; set, starting the
                            // spawner sets effectMode (StartEffectSpawner). A record member's spawn message where
                            // a body crosses a liquid volume's surface also sets the scale for kind 4 and the
                            // collider for kind 2 (BroadcastSpawnAtPoint, UpdatePlayerWaterContact)
    s32 trailKind;          // the kind of effect trailing each effect (SetTrailSegmentAnchor), -1 for none
    u8 trailKindPadding[8];
    Quadratic16 sizeCurve;  // each effect's size over the fraction of its life: x is replaced by a scale drawn
                            // from scaleRange, y and z are given to the effect unless both are 0
                            // (SpawnRecordEffects, AimEffectAtNearestObject)
    ParticleRange scaleRange; // the range each effect's scale is drawn from
    BaseObject* shownObject; // the object each effect shows (Effect::object); null keeps the kind's own
    BaseObject* hitMarkObject; // the object a projectile's hit mark shows (CopyEffectSourceIds)
    Collider* collider;     // the collider each effect is tested against (Effect::target); the splash
                            // burst gives its liquid volume (SpawnSurfaceContactEffects)
    s32 ownerExclusive;     // AcquireEffectOwner's exclusive: 1 takes an owner whose effects collide (CollideEffects)
    f32 boundsMargin;       // the margin of the effect owner's bounds (CopyEffectOwnerMargin)
    u8 boundsMarginPadding[4];
};

typedef char check_SpawnEffectParams[sizeof(SpawnEffectParams) == 0x40 ? 1 : -1];

// The kinds of spawn shape (SpawnShape::kind, ChooseSpawnPosition).
enum SpawnShapeKind {
    SPAWN_SHAPE_POINT,      // one point (point)
    SPAWN_SHAPE_BOX,        // a random point in a box (box)
    SPAWN_SHAPE_CURVE,      // a stretch of a curve (keyCurve)
    SPAWN_SHAPE_SEGMENTS,   // cones along links between objects (links)
    SPAWN_SHAPE_MESH        // a mesh's surface (mesh)
};

// How a shape gives each spawn's direction (SpawnShape::directionMode).
enum SpawnDirectionMode {
    SPAWN_DIRECTION_FIXED,              // the shape's direction
    SPAWN_DIRECTION_AWAY_FROM_POINT,    // from the shape's direction taken as a point to the spawn point
    SPAWN_DIRECTION_ALONG_SHAPE,        // along the curve or segment
    SPAWN_DIRECTION_ACROSS_SHAPE,       // across it: its tangent crossed with the shape's direction
    SPAWN_DIRECTION_FROM_CAMERA,        // the shape's direction turned with the camera
    SPAWN_DIRECTION_MESH_NORMAL         // the mesh's normal at the point
};

// How much of the anchor's (the record's target's) motion a spawn takes
// (SpawnShape::anchorMotionMode, ConvertSpawnToAnchorSpace, GenerateSpawnSetupPair).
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
    SPAWN_MESSAGE_FOUND = 0x20,     // the collider each effect is tested against (SpawnEffectParams::collider, effect mode 1)
    SPAWN_MESSAGE_FRAME = 0x40,     // a frame the points are placed in
    SPAWN_MESSAGE_COUNT = 0x80      // the number of effects
};

// What a spawn record spawns (SpawnOutput::effectMode).
enum SpawnEffectMode {
    SPAWN_EFFECT_MODE_PARTICLES = 0,    // particles, in a particle system (EmitParticleChunk)
    SPAWN_EFFECT_MODE_EFFECTS = 1,      // individual effects of effectKind (SpawnRecordEffects); starting
                                        // a spawner with an effectKind sets it
};

// The shape a spawn record's points are chosen on (EffectSpawnerRecord::shape; ChooseSpawnPosition,
// AddRangeEntry and ConvertSpawnToAnchorSpace take it), the direction each point is given and the
// object whose frame they are in. InitSpawnRecord copies a default one whole: a point at the
// origin with the unit x direction.
struct SpawnShape {
    s32 kind;               // the shape the points are chosen on (SpawnShapeKind)
    u8 kindPadding[12];
    union {
        Vec4 point;         // kind 0's point (PlaceEffectAtSource)
        Vec4 box[2];        // kind 1's box: two corners (WrapSpawnerParticlesIntoBox)
        struct {
            union {
                PathCurve* keyCurve;     // kind 2's key-frame curve found by index (LoadEffectSpawner)
                s32 linkCount;           // kind 3's links (AddRangeEntry), or a value taken from another
                                         // object (ResolveEffectSpawnerLinks)
            };
            SpawnLink* links;       // kind 3's links
            f32 linkWeight;         // the sum of the links' weights (ResolveSpawnRecordTargets)
            u8 linksPadding[20];
        };
        SpawnMesh mesh;     // kind 4's mesh (ReadSpawnMesh)
    };
    s32 directionMode;      // how each point's direction is chosen (SpawnDirectionMode, ChooseSpawnPosition)
    u8 directionModePadding[12];
    Vec4 direction;         // the shape's direction (a point for SPAWN_DIRECTION_AWAY_FROM_POINT)
    ParticleRange jitter;   // how far each point is pushed along its direction (ChooseSpawnPosition)
    SpawnFrame* frame;      // a frame the record's points are placed in (GenerateSpawnArrays, GenerateSpawnSetupPair)
    PlacedObject* target;   // the object whose frame the points are given in (the spawner itself unless an id
                            // names another), and the frame of the swirl axis (FillVelocityStep)
    s32 anchorMotionMode;   // how much of the target's motion a spawn takes (AnchorMotionMode: ConvertSpawnToAnchorSpace, GenerateSpawnSetupPair)
    u8 anchorMotionModePadding[28];
};

typedef char check_SpawnShape[sizeof(SpawnShape) == 0x90 ? 1 : -1];

// How a spawn record's points set off and move (EffectSpawnerRecord::spawn), and the block effects
// are spawned from without a spawner (SpawnEffectsAt): each spawn's velocity is a direction on the
// rings about the shape's axis (ComputeSpawnRingDirection) at a random speed, flattened in z; a
// drag, an acceleration and a swirl change it as it moves (FillVelocityStep); it lives life seconds
// from a random age ago and fades by opacityCurve. SwitchedColliderData is built and copied whole
// as one (include/switched_collider.h).
struct EffectSpawnData {
    ParticleRange speed;    // the range of each spawn's speed
    f32 flatten;            // scales the velocity's z before it is turned to the axis
    u8 flattenPadding[4];
    Vec4 acceleration;      // added to the velocity per second (VelocityStep); the world's gravity
                            // makes particles fall. The particles are still when it, drag and swirlRate are 0
    f32 drag;               // the velocity's change per second as a share of it (VelocityStep::drag)
    f32 swirlRate;          // the turn of the velocity about swirlAxis, radians a second (VelocityStep)
    u8 swirlRatePadding[8];
    Quad16 swirlAxis;         // made unit length (the z axis when too short) by FillVelocityStep
    s32 swirlMode;          // 1 takes the axis in the shape's target's axes (VelocityStep::swirlMode)
    ParticleRange ringSpan; // the angles from the axis the rings spread over (InitSpawnRing)
    s32 ringSize;           // the directions of one ring; 0 puts every spawn in one ring
    f32 ringJitter;         // the share of a ring step and a slot each direction is moved by at random
    f32 life;               // how long each spawn lives, in seconds: the curves run over it
    ParticleRange travelTime; // the time the position is moved along the velocity before the spawn starts
    ParticleRange age;      // how long before now it started (spawns born already partly through their life)
    u8 agePadding[8];
    Quadratic16 opacityCurve; // the opacity over the fraction of life: each effect's alpha curve
                            // (SpawnRecordEffects), a particle's opacity (ApplySpawnRecordLook)
};

typedef char check_EffectSpawnData[sizeof(EffectSpawnData) == 0x80 ? 1 : -1];

// How a spawn record in particle mode draws its particles (EffectSpawnerRecord::output.particles):
// ApplySpawnRecordLook copies it into a particle system, ReadSpawnRecordColors fills its colors and
// EmitParticleChunk reads the choices made for each particle. The curves are quadratics
// k0 + k1 t + k2 t^2 of the fraction t of a particle's life gone; ApplySpawnRecordLook remaps them
// to its age in seconds (t = age / life), the form the particle microprograms evaluate
// (src/vu/alternate.vsm).
struct SpawnParticleParams {
    s32 motionMode;         // how its particles move (ParticleMotionMode, the particle system's motionMode,
                            // ApplySpawnRecordLook); PARTICLE_MOTION_CURVED needs the second ends
                            // (GenerateSpawnSetupPair) and an extra record (EmitParticleChunk)
    s32 textureKey;         // the key of the particles' texture record (SetParticleTextureRecord)
    u8 textureKeyPadding[8];
    Vec3 sizeCurve;         // a particle's size over its life
    u8 sizeCurvePadding[4];
    Quad16 frameCurve;      // the texture frame added to a particle's first frame over its age, in
                            // seconds, taken as it is when neither frame rate is set
    Vec3 colorWeightCurve;  // the weight of a particle's color when pairedColors is set
    u8 colorWeightCurvePadding[4];
    s32 framesOverLife;     // nonzero, the texture frames run through once over the particle's life
    f32 frameCycleTime;     // nonzero, the time the texture frames run through once in (first choice)
    s32 randomFirstFrame;   // set, each particle starts at a random texture frame (EmitParticleChunk)
    s32 colorCount;         // the colors, at most 32 kept from the stream
    Rgba* colors;           // colorCount colors, one picked at random for each particle
    s32 pairedColors;       // the stream byte before the colors; set, the colors go in pairs (ParticleSystem::pairedColors)
    s32 memberId;           // the id of the member object ResolveSpawnRecordTargets looks up while effectMode
                            // is SPAWN_EFFECT_MODE_PARTICLES; -1 for none
    RecordMember* member;   // the member object the record belongs to (its rec is this record)
    s32 spriteKind;         // how its particles are drawn (ParticleSpriteKind: plain, stretched, spinning)
    f32 stretchScale;       // a stretched particle spans its velocity times this times the frame step
    s32 fixedTurnDirection; // clear, a spinning sprite moving up the screen turns the other way (EmitParticleChunk)
    ParticleRange turnRateRange; // the range of a spinning sprite's turn rate, in radians a second
    s32 randomAngle;        // set, each spinning sprite starts at a random angle
    u8 randomAnglePadding[8];
};

typedef char check_SpawnParticleParams[sizeof(SpawnParticleParams) == 0x80 ? 1 : -1];

// What a spawn record makes (EffectSpawnerRecord::output): particles or effects, and how each is
// made. InitSpawnRecord copies the defaults whole (g_spawnRecordDefaults).
struct SpawnOutput {
    s32 effectMode;         // what the record spawns (SpawnEffectMode)
    u8 effectModePadding[12];
    SpawnParticleParams particles;
    SpawnEffectParams effects;
};

typedef char check_SpawnOutput[sizeof(SpawnOutput) == 0xD0 ? 1 : -1];

// The spawn record the spawner points to (LoadEffectSpawner makes it, GetOwnSpawnRecord makes it
// the spawner's own before a change, ResolveEffectSpawnerLinks fills it from the ids): the shape
// its points are chosen on, how they set off and move, what is made of them, and the parameters
// of the effect kind it makes.
struct __attribute__((aligned(16))) EffectSpawnerRecord {
    s32 uses;               // objects sharing it
    u8 usesPadding[12];
    SpawnShape shape;
    EffectSpawnData spawn;
    SpawnOutput output;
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
            s32 targetId;   // the object the record's points are placed in (SpawnShape::target); -1, the spawner itself
            s32 objectId;   // the object each effect shows (SpawnEffectParams::shownObject)
        };
    };
    s32 colliderId;         // the collider each effect is tested against (SpawnEffectParams::collider, kept only when of Collider)
    s32 hitMarkId;          // the object a projectile effect's hit mark shows (SpawnEffectParams::hitMarkObject)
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
    EffectOwner* effectOwner; // the effect owner its effects go to, which it listens to; let go when it ends (the notification handler)
    ParticleSystem* particleOwner; // the particle system its particles go to, likewise
    s32 changed;            // set when its record or settings change; the next update hands the record's look to its owners and redraws the rate (RandomizeEffectSpawnerRate)
};

typedef char check_EffectSpawner[sizeof(EffectSpawner) == 0x350 ? 1 : -1];

#endif
