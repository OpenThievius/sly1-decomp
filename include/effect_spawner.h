// SPDX-License-Identifier: CC0-1.0
// What spawns effects (effect.h) and particles (particle_system.h): the settings both the effect spawners and the
// triggered effects (triggered_effect.h) spawn from, and the effect spawner, a placed object that spawns
// at a rate of its own.
#ifndef EFFECT_SPAWNER_H
#define EFFECT_SPAWNER_H

#include "class_id.h"
#include "placed_object.h"
#include "path_curve_object.h"
#include "object_finder.h"
#include "transform_object.h"
#include "shapes.h"
#include "value_range.h"
#include "functions/math_helpers.h"
#include "functions/memory_set.h"
#include "functions/object_class.h"

// A moving frame points are spawned in (SpawnShape::frame).
struct SpawnFrame {
    Vec4 pos;
    Mat3 rot;
    Vec4 vel;
    Vec4 spin;
    void Clear() { FillMemory(this, 0, sizeof(*this)); }
};

struct BufferedStream;  // buffered_stream.h
struct Collider;        // collider.h
struct EffectSystem;    // effect_system.h
struct ParticleSystem;  // particle_system.h

struct EffectSource;   // triggered_effect.h

// A triangle of a spawn mesh: its three vertex indexes and its area.
struct SpawnTriangle {
    s32 corner[3];
    f32 area;
};

// A mesh whose surface is spawned on (SPAWN_SHAPE_MESH).
struct SpawnMesh {
    s32 vertexCount;
    Vec4* vertices;
    s32 triangleCount;
    SpawnTriangle* triangles;
    Vec4* normals;          // a unit normal a vertex
    f32 totalArea;          // of its triangles, which are picked by area
    Vec4 center;            // where a burst's sound plays (SpawnEffectBurst)
};

// A segment between two objects that is spawned along (SPAWN_SHAPE_SEGMENTS): a cone around the line between
// them, whose spawn density changes along it too.
struct SpawnSegment {
    s32 ids[2];             // the ids of its two end objects
    f32 densityStart;       // the spawns per unit of length at the first object, relative to the other segments
    f32 densityEnd;         // and at the second
    f32 radiusStart;        // the cone's radius at the first object
    f32 radiusEnd;          // and at the second
    PlacedObject* objects[2]; // the objects the ids name
    f32 distance;           // between them
    f32 weight;             // its share of the spawns: the average density times the distance
};

// The effects that are spawned (SpawnOutput::effects, SPAWN_EFFECT_MODE_EFFECTS).
struct SpawnEffectParams {
    s32 kind;               // their EffectKind, or EFFECT_KIND_NONE; an effect spawner with a kind spawns effects whatever its
                            // effectMode
    s32 trailKind;          // the kind of effect that trails each one, or EFFECT_KIND_NONE
    Quadratic16 sizeCurve;  // each effect's size over its life: x is replaced by a scale from scaleRange, and y and
                            // z replace the kind's own unless both are 0
    ValueRange scaleRange;
    BaseObject* shownObject; // the object each effect shows; null keeps the kind's own
    BaseObject* hitMarkObject; // the object a splatter's hit marks show
    Collider* collider;     // the collider a droplet ends in, or a bubble leaves (Effect::target)
    s32 exclusiveSystem;    // set, they go in an effect system of their own, which collides them with the world
    f32 boundsMargin;       // EffectSystem::boundsMargin
};

typedef char check_SpawnEffectParams[sizeof(SpawnEffectParams) == 0x40 ? 1 : -1];

// Where spawns start (SpawnShape::kind).
enum SpawnShapeKind {
    SPAWN_SHAPE_POINT,      // at one point
    SPAWN_SHAPE_BOX,        // at random points in a box
    SPAWN_SHAPE_CURVE,      // spread along a curve
    SPAWN_SHAPE_SEGMENTS,   // spread along segments between objects
    SPAWN_SHAPE_MESH        // at random points of a mesh's surface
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

// How much of its target's motion a spawn takes (SpawnShape::anchorMotionMode).
enum AnchorMotionMode {
    ANCHOR_MOTION_AT_ANCHOR = 0,    // turned with the target, plus its velocity at its own position
    ANCHOR_MOTION_AT_POINT = 1,     // turned with the target, plus its velocity at the spawn point
    ANCHOR_MOTION_TURN_ONLY = 2,    // turned with the target
    ANCHOR_MOTION_NONE = 3          // only the spawn's position is taken in the target's frame
};

// How an effect spawner paces its spawns (EffectSpawner::mode).
enum SpawnerMode {
    SPAWNER_UNSET = -1,     // StartEffectSpawner picks one
    SPAWNER_STEADY,         // rate spawns a second
    SPAWNER_KEEP_COUNT,     // tops the live particles or effects up to targetCount
    SPAWNER_BURST,          // rate spawns at once
    SPAWNER_BURST_RATE      // a value of rateRange a frame (at 60 a second), until a hold or a stop
};

// The flags of a spawn message (ObjectMessage::flags), which triggers an effect: the fields that replace the
// effect's own settings.
enum SpawnMessageFlag {
    SPAWN_MESSAGE_TARGET = 0x01,    // the object whose frame the points are in
    SPAWN_MESSAGE_DIRECTION = 0x02, // the spawn direction
    SPAWN_MESSAGE_POINT = 0x04,     // a single point
    SPAWN_MESSAGE_SCALE = 0x08,     // scales the speed and size of particles, fewer of them the farther it is from 1
    SPAWN_MESSAGE_EFFECT_SCALE = 0x10, // the scale of each effect
    SPAWN_MESSAGE_LINKED_OBJECT = 0x20, // SpawnEffectParams::collider
    SPAWN_MESSAGE_FRAME = 0x40,     // a moving frame the points are placed in
    SPAWN_MESSAGE_COUNT = 0x80      // how many are spawned
};

// What is spawned (SpawnOutput::effectMode).
enum SpawnEffectMode {
    SPAWN_EFFECT_MODE_PARTICLES = 0,    // particles, in a particle system
    SPAWN_EFFECT_MODE_EFFECTS = 1,      // effects, in an effect system
};

// Where spawns start and the way they set off.
struct SpawnShape {
    s32 kind;               // SpawnShapeKind
    union {
        Vec4 point;         // SPAWN_SHAPE_POINT
        Vec4 box[2];        // SPAWN_SHAPE_BOX: two corners
        struct {
            union {
                PathCurve* curve;       // SPAWN_SHAPE_CURVE
                s32 segmentCount;       // SPAWN_SHAPE_SEGMENTS
            };
            SpawnSegment* segments;     // SPAWN_SHAPE_SEGMENTS
            f32 segmentWeight;          // the sum of their weights
        };
        SpawnMesh mesh;     // SPAWN_SHAPE_MESH
    };
    s32 directionMode;      // SpawnDirectionMode
    Vec4 direction;         // a direction, or a point for SPAWN_DIRECTION_AWAY_FROM_POINT
    ValueRange jitter;      // how far a point is pushed along its direction
    SpawnFrame* frame;      // a moving frame around the points, or null
    PlacedObject* target;   // the object whose frame the points (and the swirl axis) are in, or null for the world's
    s32 anchorMotionMode;   // how much of the target's motion a spawn takes (AnchorMotionMode)
    Vec4 reserved;
};

typedef char check_SpawnShape[sizeof(SpawnShape) == 0x90 ? 1 : -1];

// How spawns move and how long they live. They set off spread in rings around their direction, or to all sides
// with a wide enough span.
struct SpawnMotion {
    ValueRange speed;
    f32 flatten;            // scales the velocity along the direction
    Vec4 acceleration;      // a second
    f32 drag;               // the velocity's change a second as a share of it, negative to slow down
    f32 swirlRate;          // the turn of the velocity about swirlAxis, in radians a second
    Vec4 swirlAxis;
    s32 swirlMode;          // SwirlMode
    ValueRange ringSpan;    // the angles from the direction the rings spread over
    s32 ringSize;           // the spawns of one ring; 0 puts all in one
    f32 ringJitter;         // how far a spawn may stray from its place, as a share of the room it has
    f32 life;               // in seconds
    ValueRange travelTime;  // how long a spawn has already moved when it appears
    ValueRange age;         // how much of its life is already gone when it appears, in seconds
    Quadratic16 opacityCurve; // over the fraction of life gone
};

typedef char check_SpawnMotion[sizeof(SpawnMotion) == 0x80 ? 1 : -1];

// The particles that are spawned (SpawnOutput::particles, SPAWN_EFFECT_MODE_PARTICLES). The curves are
// quadratics of the fraction of a particle's life gone.
struct SpawnParticleParams {
    s32 motionMode;         // ParticleMotionMode; a curved particle ends where endSource spawns
    s32 materialKey;        // the key of their material
    u8 materialKeyPadding[8];
    QuadraticCurve sizeCurve;
    u8 sizeCurvePadding[4];
    PaddedQuadratic frameCurve; // the texture frame over its age in seconds, when neither frame rate below is set
    QuadraticCurve colorWeightCurve; // the weight of the second color of a particle's pair, with pairedColors
    u8 colorWeightCurvePadding[4];
    s32 framesOverLife;     // set, the texture frames run through once over the life
    f32 frameCycleTime;     // or, when not 0, once in this time
    s32 randomFirstFrame;   // set, each particle starts at a random texture frame
    s32 colorCount;
    Rgba* colors;           // one is picked at random for each particle
    s32 pairedColors;       // set, the colors go in pairs
    s32 endSourceId;        // -1 for none
    EffectSource* endSource; // where curved particles end
    s32 spriteKind;         // ParticleSpriteKind
    f32 stretchScale;       // scales the length of a stretched particle
    s32 fixedTurnDirection; // clear, a spinning sprite that moves to the left of the screen turns the other way
    ValueRange turnRateRange; // a spinning sprite's, in radians a second
    s32 randomAngle;        // set, each spinning sprite starts at a random angle
};

typedef char check_SpawnParticleParams[sizeof(SpawnParticleParams) == 0x80 ? 1 : -1];

// What is spawned.
struct SpawnOutput {
    s32 effectMode;         // SpawnEffectMode
    SpawnParticleParams particles;
    SpawnEffectParams effects;
};

typedef char check_SpawnOutput[sizeof(SpawnOutput) == 0xD0 ? 1 : -1];

// The settings that only one kind of effect has, by kind, read by its EffectMethods::applySpawnSettings.
union SpawnKindParams {
    struct {
        f32 radius;         // Effect::radius
        f32 bounce;         // Effect::bounce
        f32 friction;       // Effect::friction
    } debris;
    struct {
        s32 facesCamera;    // Effect::facesCamera
    } splatter;
    struct {
        s32 strikes;        // Effect::strikes
        s32 bounces;        // Effect::bounces
    } shard;
    struct {
        s32 effectId;       // the id of the effect it triggers along its way
        f32 rate;           // Effect::trailRate
    } trailEmitter;
};

// Everything about a spawn but its count. An object's copies share its settings until one is changed
// (UnshareSpawnSettings).
struct __attribute__((aligned(16))) SpawnSettings {
    s32 uses;               // the objects sharing them
    SpawnShape shape;
    SpawnMotion motion;
    SpawnOutput output;
    SpawnKindParams kindParams;
};

typedef char check_SpawnSettings[sizeof(SpawnSettings) == 0x200 ? 1 : -1];

// The systems a spawn goes in: where they are kept from one spawn to the next, and the object that listens to a new
// one. Each may be null.
struct SpawnSystems {
    ParticleSystem** particleSystem;
    EffectSystem** effectSystem;
    BaseObject* listener;
};

// The number of spawns left (EffectSpawner::remaining) of a spawner without a limit.
#define SPAWN_LIMIT_NONE (-1)

// An effect spawner. Spawners that name one shared spawner by its id (sharedId) spawn nothing themselves: the
// shared one spawns once, and its particles are drawn at each of them, its instances.
struct EffectSpawner : PlacedObject {
    SpawnSettings* settings;
    s32 mode;               // SpawnerMode
    s32 remaining;          // the spawns left, or SPAWN_LIMIT_NONE
    ValueRange rateRange;   // what rate is drawn from: spawns a second, a burst's count (SPAWNER_BURST) or
                            // spawns a frame (SPAWNER_BURST_RATE)
    s32 scaleByVolume;      // set, the box's volume scales targetCount or, when that is 0, the area of the box's yz side
                            // scales the rate
    f32 chance;             // the chance that a burst is followed by a hold
    ValueRange holdTime;    // how long such a hold lasts
    f32 targetCount;        // the live particles or effects to keep up (SPAWNER_KEEP_COUNT), 0 for none
    s32 targetId;           // the object the points are placed in, -1 for the spawner itself
    s32 shownObjectId;      // SpawnEffectParams::shownObject
    s32 colliderId;         // SpawnEffectParams::collider
    s32 hitMarkId;          // SpawnEffectParams::hitMarkObject
    s32 triggered;          // set, it bursts only once each time it is resumed
    s32 pathCurveId;        // a path curve object whose curve the shape takes, its parent becoming the shape's target
    s32 sharedId;           // the id of a shared spawner, -1 for none
    ObjectList instances;   // a shared spawner's
    EffectSpawner* instanceLink[2]; // in the shared spawner's instances: next, previous
    f32 rate;               // drawn from rateRange: spawns a second, or a burst's count (SPAWNER_BURST)
    f32 rateInterval;       // how often a new rate is drawn, in seconds
    f32 nextRateTime;       // when it next is
    f32 rateScale;          // scales the rate or targetCount: 1.0, from the box (scaleByVolume), or set by its owner (a
                            // vehicle's nitro)
    f32 wrapMargin;         // half the side of the box around the target its particles are wrapped into, 0 for none
    f32 spawnRemainder;     // the fraction of a spawn carried to the next frame
    f32 heldUntil;          // the game time it spawns nothing until; -1 for no hold, TIME_NEVER once stopped
    EffectSystem* effectSystem; // the systems its spawns go in, until they end
    ParticleSystem* particleSystem;
    s32 changed;            // set when a setting changes, for the next update (ApplyEffectSpawnerChanges)
};

typedef char check_EffectSpawner[sizeof(EffectSpawner) == 0x350 ? 1 : -1];

// Lets go of the effect or particle system a spawner or burst keeps when it ends.
template <class Holder>
static inline void ForgetDetachedSystem(Holder* self, s32 kind, BaseObject* other)
{
    if (kind == OBJECT_NOTIFY_DETACHED) {
        if (other == self->effectSystem) {
            other->desc->removeListener(other, self);
            self->effectSystem = NULL;
        } else if (other == self->particleSystem) {
            other->desc->removeListener(other, self);
            self->particleSystem = NULL;
        }
    }
}

// Looks up the objects an effect spawner or an effect burst names by ids for the effects it spawns.
template <class Spawner>
inline void ResolveSpawnEffectLinks(Spawner* self, SpawnSettings* settings)
{
    if (self->shownObjectId != OBJECT_ID_NONE) {
        settings->output.effects.shownObject = FindNearestObjectEvenUnattached(self, self->shownObjectId);
    }
    if (self->hitMarkId != OBJECT_ID_NONE) {
        settings->output.effects.hitMarkObject = FindNearestObjectEvenUnattached(self, self->hitMarkId);
    }
    if (self->colliderId != OBJECT_ID_NONE) {
        BaseObject* collider = FindNearestObjectEvenUnattached(self, self->colliderId);
        if (IsObjectOfKind(collider, CLASS_COLLIDER)) {
            settings->output.effects.collider = (Collider*)collider;
        }
    }
}

// Looks up the path curve object an effect spawner or an effect source names by its id. Its curve becomes the shape's, and
// its parent the shape's target.
template <class Spawner>
inline void ResolveSpawnShapeCurve(Spawner* self, SpawnSettings* settings)
{
    if (self->pathCurveId != OBJECT_ID_NONE) {
        PathCurveObject* object = (PathCurveObject*)FindNearestObjectEvenUnattached(self, self->pathCurveId);
        settings->shape.curve = object->curve;
        settings->shape.target = object->parent;
    }
}

#endif
