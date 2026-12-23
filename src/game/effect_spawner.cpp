// SPDX-License-Identifier: CC0-1.0
// The effect spawner and the triggered effects (transform_object.h), which spawn effects and particles
// from the same settings (effect_spawner.h); the crossfade animator; object fades and screen flashes;
// finding objects by id and by class; and the flashlight beam.
#include "common.h"
#include "class_id.h"
#include "oscillator.h"
#include "game_clock.h"
#include "screen_element.h"
#include "element_stack.h"
#include "effect_spawner.h"
#include "liquid_volume.h"
#include "controllable.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "effect_system.h"
#include "effect.h"
#include "shapes.h"
#include "list_iter.h"
#include "particle_chunk.h"
#include "particle_system.h"
#include "transform_object.h"
#include "object_group.h"
#include "material.h"
#include "flashlight_beam.h"
#include "world.h"
#include "packet_writer.h"
#include "camera.h"
#include "deferred_request.h"
#include "screen_flash.h"
#include "base_object.h"
#include "scope_marker.h"
#include "sound_params.h"
#include "object_finder.h"
#include "list_walk.h"
#include "playing_sound.h"
#include "functions/material.h"
#include "functions/display.h"
#include "functions/effect.h"
#include "functions/draw_requests.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/camera_zone.h"
#include "functions/path_curve.h"
#include "path_curve_object.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/script_builtins.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/particle_system.h"
#include "functions/world.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/vif_writer.h"
#include "functions/camera.h"
#include "functions/effect_spawner.h"
#include "functions/element_stack.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/oscillator.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "delayed_effect_burst.h"
#include "object_message.h"
#include "gs_display.h"
#include "math_constants.h"
#include "velocity_step.h"
#include "libm.h"
#include "scalar_math.h"
#include "normalize.h"
#include "scaled_quadword.h"
#include "sound_effect_id.h"

// The points of one spawn (GenerateSpawnPoints), one entry a spawn in each array.
struct SpawnPoints {
    Vec4* positions;
    Vec4* velocities;
    f32* starts;            // the game time each appears
    f32* ends;              // and ends
    s32 inWorld;            // set, the points are brought from the target's frame to the world
    s32 inWorldPadding[3];
};

// The rings around their direction the velocities of a spawn are spread over (InitSpawnRing).
struct SpawnRing {
    s32 count;              // the slots of one ring
    f32 ringStep;           // the angle from one ring to the next, across the span
    f32 slotAngle;          // the angle from one slot to the next, round the ring
    f32 firstRing;          // the first ring's angle, half a step into the span
    f32 startAngle;         // the random angle of each ring's first slot
};

struct ScreenFillPacket {
    u8 buf[SCREEN_CLEAR_PACKET_QWORDS * 16];
    AlignedRgba color;
};

// The settings of a splash's particles, laid out as SpawnParticleParams. SpawnLiquidSplashes does not use them: its
// splashes are effects.
struct SplashParticles {
    s32 motionMode;
    s32 materialKey;
    u8 materialKeyPadding[8];
    f32 sizeCurve[4];
    f32 frameCurve[4];
    f32 colorWeightCurve[4];
    s32 framesOverLife;
    f32 frameCycleTime;
    s32 randomFirstFrame;
    s32 colorCount;
    Rgba* colors;
    s32 pairedColors;
    s32 endSourceId;
    EffectSource* endSource;
    s32 spriteKind;
    f32 stretchScale;
    s32 fixedTurnDirection;
    ParticleRange turnRateRange;
    s32 randomAngle;
    u8 randomAnglePadding[16];
};

// The splashes of a body moving through a liquid (SpawnLiquidSplashes).
struct LiquidSplashSounds {
    s32 ids[4];             // the splash sounds, of which one is picked at random
    SplashParticles largeDrops;
    u8 largeDropsPadding[8];
    SplashParticles smallDrops;
};
typedef char check_LiquidSplashSounds[sizeof(LiquidSplashSounds) == 0x128 ? 1 : -1];

extern SpawnOutput g_defaultSpawnOutput;
extern LiquidSplashSounds g_liquidSplashSounds;

// The systems a spawn goes in: where they are kept from one spawn to the next, and the object that listens to a new
// one. Each may be null.
struct SpawnSystems {
    ParticleSystem** particleSystem;
    EffectSystem** effectSystem;
    BaseObject* listener;
};

struct ClearedSpawnSystems : SpawnSystems {
    ClearedSpawnSystems() { FillMemory(this, 0, sizeof(*this)); }
};

// A SpawnShape as its quadwords.
struct SpawnShapeDefaults {
    Quad16 q[9];
};

typedef char check_SpawnShapeDefaults[sizeof(SpawnShapeDefaults) == sizeof(SpawnShape) ? 1 : -1];

// Default settings: a point shape at the origin with the x direction, particles that fly off at 750
// units a second in rings of 200, fall and slow down, and fade out over 1 s.
void InitSpawnSettings(SpawnSettings* self)
{
    static SpawnShapeDefaults shape = { {
        { { 0, 0, 0, 0 } }, *(Quad16*)&g_zeroVector, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } },
        *(Quad16*)&g_unitXVector, { { 0, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, *(Quad16*)&g_zeroVector
    } };
    static SpawnMotion motion = {
        { 750.0f, 750.0f }, 1.0f, { 0 }, { 0.0f, 0.0f, -1500.0f }, -1.0f, 0.0f, { 0 }, *(Quad16*)&g_unitZVector, 0,
        { 0.0f, 0.0f }, 200, 1.0f, 1.0f, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0 }, { 1.0f, 0.0f, -1.0f }
    };
    FillMemory(self, 0, sizeof(*self));
    self->uses = 1;
    self->shape = *(SpawnShape*)&shape;
    self->motion = motion;
    self->output = g_defaultSpawnOutput;
}

// Initializer of the effect spawner: 10 spawns a second without a limit, no ids.
void InitEffectSpawner(EffectSpawner* self)
{
    InitPlacedObject(self);
    self->remaining = -1;
    self->rateMax = 10.0f;
    self->targetId = OBJECT_ID_NONE;
    self->shownObjectId = OBJECT_ID_NONE;
    self->hitMarkId = OBJECT_ID_NONE;
    self->colliderId = OBJECT_ID_NONE;
    self->pathCurveId = OBJECT_ID_NONE;
    self->mode = SPAWNER_UNSET;
    self->rateMin = 10.0f;
    self->heldUntil = -1.0f;
    self->sharedId = OBJECT_ID_NONE;
    SetListLinkOffset(&self->instances, offsetof(EffectSpawner, instanceLink));
}

// Reads a spawn mesh from the level stream and gives each vertex the normal of the faces around it.
void ReadSpawnMesh(SpawnMesh* mesh, BufferedStream* stream)
{
    mesh->vertexCount = ReadStreamU16(stream);
    mesh->vertices = (Vec4*)AllocateFrontMemory(mesh->vertexCount * sizeof(Vec4));
    mesh->normals = (Vec4*)AllocateZeroedFrontMemory(mesh->vertexCount * sizeof(Vec4));
    s32 i;
    for (i = 0; i < mesh->vertexCount; i++) {
        ReadStreamVector3(stream, &mesh->vertices[i]);
    }
    mesh->triangleCount = ReadStreamU16(stream);
    mesh->triangles = (SpawnTriangle*)AllocateFrontMemory(mesh->triangleCount * sizeof(SpawnTriangle));
    mesh->totalArea = 0.0f;
    for (s32 index = 0; index < mesh->triangleCount; index++) {
        SpawnTriangle* tri = &mesh->triangles[index];
        for (i = 0; i < 3; i++) {
            tri->corner[i] = ReadStreamU16(stream);
        }
        tri->area = ReadStreamFloat(stream);
        mesh->totalArea += tri->area;
        u128 first = Vu0::Q(mesh->vertices[tri->corner[0]]);
        u128 edge1 = Vu0::Sub(Vu0::Q(mesh->vertices[tri->corner[1]]), first);
        u128 edge2 = Vu0::Sub(Vu0::Q(mesh->vertices[tri->corner[2]]), first);
        u128 normal = Vu0::Cross(edge1, edge2);
        for (i = 0; i < 3; i++) {
            Vec4* sum = &mesh->normals[tri->corner[i]];
            Vu0::Q(*sum) = Vu0::Add(Vu0::Q(*sum), normal);
        }
    }
    ReadStreamVector3(stream, &mesh->center);
    for (i = 0; i < mesh->vertexCount; i++) {
        Vu0::Q(mesh->normals[i]) = Vu0::NormalizeOr(Vu0::Q(mesh->normals[i]), Vu0::Q(g_unitZVector));
    }
}

// Reads count colors, of which the first PARTICLE_COLOR_CAPACITY are kept.
void ReadParticleColors(SpawnParticleParams* self, s32 count, BaseObject* owner, BufferedStream* stream)
{
    s32 limit = PARTICLE_COLOR_CAPACITY - 1;
    s32 cap = (limit < count) ? PARTICLE_COLOR_CAPACITY : count;
    self->colorCount = cap;
    self->colors = (Rgba*)AllocateFrontMemory(cap * sizeof(Rgba));
    self->pairedColors = ReadStreamU8(stream);
    for (s32 i = 0; i < count; i++) {
        Rgba color;
        color.word = ReadStreamU32(stream);
        if (i < self->colorCount) {
            self->colors[i] = color;
        }
    }
}

// The effect spawner's load method: default settings, the properties, then the shape's curve or mesh and
// the particles' colors.
void LoadEffectSpawner(EffectSpawner* self, BufferedStream* stream)
{
    SpawnSettings* settings = (SpawnSettings*)AllocateFrontMemory(sizeof(SpawnSettings));
    self->settings = settings;
    InitSpawnSettings(settings);
    LoadPlacedObject(self, stream);
    s32 curveIndex = ReadStreamS8(stream);
    if (curveIndex != -1) {
        PathCurve* curve = CreatePathCurve(curveIndex);
        self->settings->shape.curve = curve;
        void (*read)(PathCurve* self, BufferedStream* stream) = curve->vt->read;
        if (read) {
            read(curve, stream);
        }
    }
    if (self->settings->shape.kind == SPAWN_SHAPE_MESH) {
        ReadSpawnMesh(&self->settings->shape.mesh, stream);
    }
    s32 colorCount = ReadStreamU16(stream);
    if (colorCount != 0) {
        SpawnSettings* own = GetEffectSpawnerSettings(self, 1);
        ReadParticleColors(&own->output.particles, colorCount, self, stream);
    }
}

// The effect spawner's copy method. The copy shares the settings.
void CopyEffectSpawner(EffectSpawner* self, EffectSpawner* src)
{
    CopyPlacedObject(self, src);
    self->settings->uses++;
}

// Makes the spawner a child of its shape's target, so that it moves, sleeps and is removed with it.
void ReparentEffectSpawnerToTarget(EffectSpawner* self)
{
    self->desc->reparent(self, self->settings->shape.target);
}

// The effect spawner's post-load method: looks up the objects its ids name.
void ResolveEffectSpawnerLinks(EffectSpawner* self)
{
    PostLoadPlacedObject(self);
    if (self->targetId != OBJECT_ID_NONE || self->shownObjectId != OBJECT_ID_NONE || self->hitMarkId != OBJECT_ID_NONE
        || self->pathCurveId != OBJECT_ID_NONE || self->colliderId != OBJECT_ID_NONE
        || self->settings->shape.kind == SPAWN_SHAPE_SEGMENTS
            || (self->settings->output.effectMode == SPAWN_EFFECT_MODE_PARTICLES
                && self->settings->output.particles.endSourceId != OBJECT_ID_NONE)) {
        SpawnSettings* own = GetEffectSpawnerSettings(self, 1);
        if (self->targetId != OBJECT_ID_NONE) {
            BaseObject* target = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                     self->targetId, self);
            own->shape.target = (PlacedObject*)target;
            if (target) {
                AppendQueuedCall(self->world, (QueuedCallFn)ReparentEffectSpawnerToTarget, self, 0, 0);
            }
        }
        if (self->shownObjectId != OBJECT_ID_NONE) {
            own->output.effects.shownObject =
                FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->shownObjectId, self);
        }
        if (self->hitMarkId != OBJECT_ID_NONE) {
            own->output.effects.hitMarkObject =
                FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->hitMarkId, self);
        }
        if (self->colliderId != OBJECT_ID_NONE) {
            BaseObject* collider = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                       self->colliderId, self);
            if (IsObjectOfKind(collider, CLASS_COLLIDER)) {
                own->output.effects.collider = (Collider*)collider;
            }
        }
        if (self->pathCurveId != OBJECT_ID_NONE) {
            PathCurveObject* object =
                (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                      self->pathCurveId, self);
            own->shape.curve = object->curve;
            own->shape.target = object->parent;
        }
    }
    ResolveSpawnSettingsLinks(self->settings, self);
}

// The effect spawner's start method: picks a mode if it has none, draws the first rate, works out the
// box spawner's wrap margin and rate scale and, with a shared id, joins the shared spawner of that id,
// which the first spawner to start makes as a copy of itself.
void StartEffectSpawner(EffectSpawner* self)
{
    StartPlacedObject(self);
    if (self->settings->output.effects.kind != -1) {
        self->settings->output.effectMode = SPAWN_EFFECT_MODE_EFFECTS;
    }
    if (self->mode == SPAWNER_UNSET) {
        if (self->chance != 0.0f || self->triggered != 0) {
            self->mode = SPAWNER_BURST_RATE;
        } else if (self->targetCount != 0.0f) {
            self->mode = SPAWNER_KEEP_COUNT;
        } else {
            self->mode = SPAWNER_STEADY;
        }
    }
    switch (self->mode) {
    case SPAWNER_BURST:
        self->nextRateTime = TIME_NEVER;
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
        if (self->triggered != 0) {
            StopEffectSpawner(self);
        } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
            HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
        }
        break;
    case SPAWNER_BURST_RATE:
        self->nextRateTime = TIME_NEVER;
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi) * 60.0f;
        if (self->triggered != 0) {
            StopEffectSpawner(self);
        } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
            HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
        }
        break;
    case SPAWNER_STEADY:
    case SPAWNER_KEEP_COUNT:
        self->nextRateTime = 1.0f;
        self->rateInterval = 1.0f;
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
        break;
    }
    self->rateScale = 1.0f;
    // A box scales its rate by its volume in cubic meters, or by the area of its yz side.
    SpawnSettings* settings = self->settings;
    if (settings->shape.kind == SPAWN_SHAPE_BOX) {
        Vec4* box = settings->shape.box;
        if (self->targetId != OBJECT_ID_NONE) {
            f32 dx = fabsf(box[1].x - box[0].x);
            f32 dy = fabsf(box[1].y - box[0].y);
            f32 dz = fabsf(box[1].z - box[0].z);
            f32 largest = dy < dx ? MaxF(dz, dx) : MaxF(dz, dy);
            self->wrapMargin = largest * 0.5f;
        }
        if (self->scaleByVolume != 0) {
            if (self->targetCount != 0.0f) {
                self->rateScale = (box[1].x - box[0].x) * (box[1].y - box[0].y) * (box[1].z - box[0].z) * 1e-6f;
            } else {
                self->rateScale = (box[1].y - box[0].y) * (box[1].z - box[0].z) * 1e-4f;
            }
        }
    }
    if (self->sharedId != OBJECT_ID_NONE) {
        EffectSpawner* copy = (EffectSpawner*)FindDescendantById(self->world, self->sharedId, NULL);
        if (!copy) {
            copy = (EffectSpawner*)CreateObject(CLASS_EFFECT_SPAWNER, self->world, NULL, self->sharedId, -1);
            copy->settings = (SpawnSettings*)AllocateFrontMemory(sizeof(SpawnSettings));
            *copy->settings = *self->settings;
            copy->settings->shape.target = NULL;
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
            if (copy->desc->postLoad) {
                copy->desc->postLoad(copy);
            }
        }
        self->changed = 0;
        AppendToList(&copy->instances, self);
        InheritAreaVisibilityMask(self);
    }
}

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

// The effect spawner's notification method.
void HandleEffectSpawnerNotification(EffectSpawner* self, s32 kind, BaseObject* other)
{
    ForgetDetachedSystem(self, kind, other);
}

// Returns settings the caller may change: the same ones when nothing else uses them, else a copy.
SpawnSettings* UnshareSpawnSettings(SpawnSettings* self)
{
    if (self->uses < 2) {
        return self;
    }
    SpawnSettings* copy = (SpawnSettings*)CopyToFrontMemory(sizeof(SpawnSettings), self);
    if (self->shape.kind == SPAWN_SHAPE_SEGMENTS && self->shape.segments) {
        copy->shape.segments = (SpawnSegment*)CopyToFrontMemory(sizeof(SpawnSegment) * self->shape.segmentCount,
                                                                self->shape.segments);
    }
    copy->uses = 1;
    self->uses -= 1;
    return copy;
}

// Returns the spawner's settings, its own copy if they are about to change (a property's target).
SpawnSettings* GetEffectSpawnerSettings(EffectSpawner* self, s32 forWrite)
{
    if (forWrite == 1) {
        self->changed = forWrite;
        self->settings = UnshareSpawnSettings(self->settings);
    }
    return self->settings;
}

// Returns the spawner itself as a property's target, marked as changed if it is about to be.
EffectSpawner* MarkEffectSpawnerChanged(EffectSpawner* self, s32 forWrite)
{
    if (forWrite == 1) {
        self->changed = forWrite;
    }
    return self;
}

// Adds a segment to the spawner's shape. A negative end radius or density takes the start's.
void AddEffectSpawnerSegment(EffectSpawner* self, s32 fromId, s32 toId, f32 radiusStart, f32 densityStart, f32 radiusEnd,
                             f32 densityEnd)
{
    SpawnSettings* own = GetEffectSpawnerSettings(self, 1);
    AddSpawnSegment(&own->shape, fromId, toId, radiusStart, densityStart, radiusEnd, densityEnd, self);
}

// Keeps a spawner's particles in the box around its target, or without one around the world's origin (rain or snow
// around the player): one that leaves on one side comes back in on the other.
void WrapSpawnerParticlesIntoBox(EffectSpawner* self)
{
    if (!(self->wrapMargin > 1e-4f)) {
        return;
    }
    Vec4 size;
    Vec4 lo;
    u128 margin = Vu0::Splat(self->wrapMargin);
    SpawnSettings* settings = self->settings;
    u128 corner = margin;
    Vu0::Q(size) = corner;
    Vec4 hi;
    if (settings->shape.target) {
        Vu0::Q(lo) = Vu0::Sub(Vu0::Q(settings->shape.target->worldPos), corner);
        Vu0::Q(hi) = Vu0::Add(Vu0::Q(settings->shape.target->worldPos), corner);
    } else {
        Vu0::Q(hi) = corner;
        corner = Vu0::MulX(corner, Vu0::Scalar(-1.0f));
        Vu0::Q(lo) = corner;
    }
    Vu0::Q(size) = Vu0::Splat(2.0f * self->wrapMargin);
    if (self->settings->output.effectMode != SPAWN_EFFECT_MODE_PARTICLES) {
        return;
    }
    ParticleSystem* particles = self->particleSystem;
    if (!particles) {
        return;
    }
    for (ParticleChunk* chunk = (ParticleChunk*)particles->chunks.head; chunk; chunk = chunk->next) {
        ParticleBank* bank = &chunk->banks[chunk->bank];
        for (s32 i = 0; i < chunk->count; i++) {
            Vec4* point = &bank->pos[i];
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
    f32 range = obj->outerFadeDistance * cam->zoomedDistanceScale;
    return range * range < Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(obj->worldPos), Vu0::Q(cam->position)),
                                                 Vu0::Sub(Vu0::Q(obj->worldPos), Vu0::Q(cam->position))));
}

// Whether an object is within its fade distance of the camera.
static inline bool IsInCameraRange(PlacedObject* obj)
{
    Camera* cam = g_camera;
    f32 range = obj->outerFadeDistance * cam->zoomedDistanceScale;
    u128 offset = Vu0::Sub(Vu0::Q(obj->worldPos), Vu0::Q(cam->position));
    return range * range > Vu0::ToFpuFloat(Vu0::Dot(offset, offset));
}

// Limits n spawns to the ones the spawner has left and takes them off.
static inline void TakeFromRemaining(EffectSpawner* self, s32& n)
{
    if (self->remaining >= 0) {
        if (n >= self->remaining) {
            n = self->remaining;
        }
        self->remaining -= n;
    }
}

// The effect spawner's update method: spawns by its mode what is due this frame. A spawner spawns only
// while it, or for a shared one an instance, is within range of the camera; one with a shared id leaves
// it to the shared spawner.
void UpdateEffectSpawner(EffectSpawner* self, f32 dt)
{
    ListFrame frame;

    if (self->changed != 0) {
        ApplyEffectSpawnerChanges(self);
    }
    UpdatePlacedObject(self, dt);
    if (self->sharedId != OBJECT_ID_NONE) {
        return;
    }
    if (!IsListEmpty(&self->instances)) {
        for (EffectSpawner* instance = (EffectSpawner*)self->instances.head; instance; instance = instance->instanceLink[0]) {
            if (!(instance->flags & PLACED_FLAG_FROZEN) && IsObjectAttached(instance)
                && (!instance->parent || IsInCameraRange(instance))) {
                goto spawn;
            }
        }
        return;
    } else if (self->parent && IsBeyondCameraRange(self)) {
        return;
    }
spawn:
    if (IsEffectSpawnerHeld(self)) {
        return;
    }
    s32 n = 0;
    switch (self->mode) {
    case SPAWNER_BURST_RATE: {
        f32 acc = self->spawnRemainder + self->rate * self->rateScale * dt;
        n = (s32)acc;
        self->spawnRemainder = acc - (f32)n;
        // Bug: a burst of a single spawn does not count, so the spawner goes on without a hold or a stop.
        if ((f32)n > 1.0f) {
            TakeFromRemaining(self, n);
            if (self->triggered != 0) {
                StopEffectSpawner(self);
                self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi) * 60.0f;
            } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
                HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
                self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi) * 60.0f;
            }
        }
        break;
    }
    case SPAWNER_BURST:
        n = (s32)self->rate;
        TakeFromRemaining(self, n);
        if (self->triggered != 0) {
            StopEffectSpawner(self);
        } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
            HoldEffectSpawnerFor(self, RandomFloatInRange(self->holdTime.lo, self->holdTime.hi));
        }
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
        break;
    case SPAWNER_STEADY: {
        f32 acc = self->spawnRemainder + self->rate * self->rateScale * dt;
        n = (s32)acc;
        self->spawnRemainder = acc - (f32)n;
        if (n != 0) {
            TakeFromRemaining(self, n);
        }
        break;
    }
    case SPAWNER_KEEP_COUNT: {
        n = (s32)(self->targetCount * self->rateScale);
        s32 have;
        if (self->settings->output.effectMode == SPAWN_EFFECT_MODE_PARTICLES) {
            have = self->particleSystem ? self->particleSystem->particleCount : 0;
        } else {
            have = self->effectSystem ? CountListItems(&self->effectSystem->effects) : 0;
        }
        n = MaxInt(0, n - have);
        break;
    }
    }
    if (n != 0) {
        ClearedSpawnSystems systems;
        systems.particleSystem = &self->particleSystem;
        systems.effectSystem = &self->effectSystem;
        systems.listener = self;
        PlacedObject* prev = self->settings->shape.target;
        if (self->targetId == OBJECT_ID_NONE) {
            self->settings->shape.target = self;
        }
        SpawnFromSettings(n, self->settings, &systems);
        self->settings->shape.target = prev;
    }
    if (self->nextRateTime <= g_gameClock.time) {
        self->rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
        self->nextRateTime = g_gameClock.time + self->rateInterval;
    }
    WrapSpawnerParticlesIntoBox(self);
}

// Takes the areas the spawner is visible in from its nearest ancestor culled by area, unless it has its
// own.
void InheritAreaVisibilityMask(EffectSpawner* self)
{
    if (self->areaCullMode == PLACED_AREA_CULL_WHOLE) {
        return;
    }
    PlacedObject* ancestor = self->parent;
    while (ancestor) {
        if (ancestor->areaCullMode == PLACED_AREA_CULL_WHOLE) {
            break;
        }
        ancestor = ancestor->parent;
    }
    if (ancestor) {
        self->visibilityMask = ancestor->visibilityMask;
    }
}

// Holds the spawner: it spawns nothing for the duration.
void HoldEffectSpawnerFor(EffectSpawner* self, f32 duration)
{
    self->heldUntil = g_gameClock.time + duration;
}

// Holds the spawner until it is resumed.
void StopEffectSpawner(EffectSpawner* self)
{
    self->heldUntil = TIME_NEVER;
}

// Ends any hold.
void ResumeEffectSpawner(EffectSpawner* self)
{
    self->heldUntil = -1.0f;
}

// Whether the spawner spawns nothing now: it is held or, unless it spawns in bursts, has no spawns left.
s32 IsEffectSpawnerHeld(EffectSpawner* self)
{
    if (g_gameClock.time < self->heldUntil) {
        return 1;
    }
    switch (self->mode) {
    case SPAWNER_STEADY:
    case SPAWNER_KEEP_COUNT:
        if (self->remaining == 0) {
            return 1;
        }
        break;
    }
    return 0;
}

// Resumes or stops the spawner (a script property).
void SetEffectSpawnerEnabled(EffectSpawner* self, s32 enabled)
{
    if (enabled != 0) {
        ResumeEffectSpawner(self);
    } else {
        StopEffectSpawner(self);
    }
}

// Whether the spawner is not held (a script property).
void GetEffectSpawnerEnabled(EffectSpawner* self, s32* out)
{
    *out = IsEffectSpawnerHeld(self) == 0;
}

// Whether the spawner is held (a script property).
void GetEffectSpawnerHeld(EffectSpawner* self, s32* out)
{
    *out = IsEffectSpawnerHeld(self);
}

// Hands changed settings to the systems the spawner keeps, and draws a new rate.
void ApplyEffectSpawnerChanges(EffectSpawner* self)
{
    self->changed = 0;
    if (self->particleSystem) {
        SetParticleSystemLook(self->particleSystem, self->settings);
    }
    if (self->effectSystem) {
        SetEffectSystemBoundsMargin(self->effectSystem, self->settings);
    }
    f32 rate;
    if (self->mode == SPAWNER_BURST_RATE) {
        rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi) * 60.0f;
    } else {
        rate = RandomFloatInRange(self->rateRange.lo, self->rateRange.hi);
    }
    self->rate = rate;
}

// Sets how many more things the spawner spawns, -1 for no limit (a script property). Once it has started
// this works in SPAWNER_STEADY only.
void SetEffectSpawnerLimit(EffectSpawner* self, s32 limit)
{
    if (self->mode == SPAWNER_UNSET) {
        self->remaining = limit;
    } else if (self->mode == SPAWNER_STEADY) {
        if (limit == 0) {
            // Bug: the spawner is not passed.
            ((void (*)())StopEffectSpawner)();
        } else if (limit == -1) {
            // Bug: a limit set before stays in force.
            ResumeEffectSpawner(self);
        } else {
            self->remaining = limit;
        }
    }
    self->changed = 1;
}

// Sets whether the spawner bursts only when it is resumed (a script property).
void SetEffectSpawnerTriggered(EffectSpawner* self, s32 triggered)
{
    self->triggered = triggered;
    self->changed = 1;
}

// Sets the kind of effects spawned and the defaults of what the kind reads.
void SetSpawnEffectKind(SpawnSettings* self, s32 kind)
{
    self->output.effects.kind = kind;
    FillMemory(&self->radius, 0, 3 * sizeof(f32));
    if (kind != EFFECT_KIND_DEBRIS) {
        if (kind == EFFECT_KIND_TRAIL_EMITTER) {
            self->trailEffectId = OBJECT_ID_NONE;
            self->trailRate = 10.0f;
        }
    } else {
        self->radius = 25.0f;
        self->bounce = 0.8f;
        self->friction = 0.8f;
    }
}

// Sets the kind of effects a spawner spawns (a script property).
void SetEffectSpawnerEffectKind(EffectSpawner* self, s32 kind)
{
    SetSpawnEffectKind(GetEffectSpawnerSettings(self, 1), kind);
}

// Sets the kind of effects a burst spawns (a script property).
void SetEffectSourceEffectKind(EffectSource* self, s32 kind)
{
    SetSpawnEffectKind(GetEffectSourceSettings(self, 1), kind);
}

// Makes the splashes of an object in a liquid, each frame of the contact. The faster it moves against the
// liquid's flow the louder its splash sound and the more often it makes a ripple; past 500 units a
// second it also throws up droplets.
void SpawnLiquidSplashes(BaseObject* self, LiquidVolume* liquid, Vec4* flowVelocity, f32 dt, Vec4* contactPoint,
                         f32 fastestPeriod, f32 effectScale)
{
    if (liquid->splashes == 0) {
        return;
    }
    f32 speed = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*flowVelocity), Vu0::Q(((PlacedObject*)self)->velocity))));
    // A splash by chance: about dt / 3 a frame, once every 3 seconds.
    s32 splashNow = RandomFloatInRange(0.0f, 3.0f) < dt;
    Controllable* controllable = NULL;
    if (self->desc->flags & CLASS_FLAG_CONTROLLABLE) {
        controllable = (Controllable*)self;
    }
    // It splashes when it moves faster than 10, or by chance; the strength goes from 0 at speed 10 to 1 at
    // speed 800.
    if (speed > 10.0f || splashNow) {
        f32 excess = (speed - 10.0f) * (1.0f / 790.0f);
        f32 strength = ClampBetween(excess, 0.0f, 1.0f);
        // The splash sound, from a tenth of full volume to full by the strength.
        if (controllable && liquid->splashSoundEnabled != 0) {
            f32 volume = strength * 0.9f + 0.1f;
            PlayingSound* sound = controllable->splashSound;
            if (sound) {
                sound->baseVolume = volume;
            } else {
                StartSoundEffect(g_liquidSplashSounds.ids[RandomIntInRange(0, ARRAY_COUNT(g_liquidSplashSounds.ids) - 1)],
                                 &controllable->splashSound, controllable, NULL, 10.0f, 1.0f, volume,
                                 0.0f, 0.0f, NULL, NULL);
            }
        }
        // Unless chance made one, there is a ripple once a period, which is a second when it is slow and
        // fastestPeriod at full strength. The period runs from the controllable's last ripple; for anything
        // else, a ripple comes when this frame crosses the end of a period of the clock.
        if (!splashNow) {
            f32 period = 1.0f - strength * (1.0f - fastestPeriod);
            if (controllable) {
                splashNow = period < g_gameClock.time - controllable->splashTime;
            } else {
                f32 now = g_gameClock.time;
                s32 periodsBefore = (s32)(now / period);
                s32 periodsAfter = (s32)((now + dt) / period);
                splashNow = periodsBefore != periodsAfter;
            }
            if (!splashNow) {
                return;
            }
        }
        Effect* ripple = CreateEffect(EFFECT_KIND_RIPPLE, NULL);
        if (!ripple) {
            return;
        }
        ripple->vt->init(ripple, contactPoint, effectScale, NULL);
        if (controllable) {
            controllable->splashTime = g_gameClock.time;
        }
        // A fast hit throws 4 to 6 droplets up from 30 above the contact, as fast as half to
        // three quarters of the speed, falling with the world's gravity.
        if (liquid->splashBurstEnabled != 0 && speed > 500.0f) {
            SpawnEffectParams effects = { EFFECT_KIND_DROPLET, -1, { 0 }, { 1.0f, 0.0f, 0.0f }, { 8.0f, 12.0f }, NULL, NULL,
                                          liquid };
            SpawnMotion motion = {
                { speed * 0.5f, speed * 0.75f }, 1.0f, { 0 }, self->world->gravity, 0.0f, 0.0f, { 0 },
                *(Quad16*)&g_unitZVector, 0, { DEGREES_TO_RADIANS(22.5f), DEGREES_TO_RADIANS(60.0f) }, 0, 1.0f, 5.0f,
                { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0 }, { 1.0f, 0.0f, -1.0f }
            };
            Vec4 pos = *contactPoint;
            pos.z += 30.0f;
            SpawnEffectsAt(&pos, &g_unitZVector, RandomIntInRange(4, 6), &effects, &motion, NULL, NULL);
        }
    } else if (controllable) {
        EndPlayingSound(controllable->splashSound, 0);
    }
}

// Sets off the level's smoke puffs at a point, at a size in percent.
void SpawnSmokePuff(Vec4* point, f32 percent)
{
    BaseObject* obj = g_currentWorld->keyedObjects[WORLD_KEYED_SMOKE_PUFF];
    if (obj) {
        ObjectMessage message;
        message.flags = SPAWN_MESSAGE_POINT | SPAWN_MESSAGE_SCALE;
        Vu0::Q(message.point) = Vu0::Q(*point);
        message.percent = percent;
        message.scale = 0.0f;
        obj->desc->receiveMessage(obj, &message);
    }
}

// A random value in a range.
static inline f32 RandomInRange(const ParticleRange& r)
{
    return RandomFloatInRange(r.lo, r.hi);
}

// A random value from lo to hi.
static inline f32 RandomInRange(const f32& lo, const f32& hi)
{
    return RandomFloatInRange(lo, hi);
}

// Points a frame's third row along a segment, from its first object to its second, and returns the frame.
static inline Mat3* AimFrameAlongSegment(SpawnSegment* seg, Mat3* frame)
{
    Vu0::Set(frame->r[2], NormalizeOrElse(Vu0::Sub(Vu0::Vec::Of(seg->objects[1]->worldPos),
                                                   Vu0::Vec::Of(seg->objects[0]->worldPos)),
                                          Vu0::Vec::Of(g_unitXVector)).q);
    return frame;
}

// Stores and returns the world position of an offset from a segment's start, given in the segment's frame.
static inline Vec4* OffsetFromSegment(SpawnSegment* seg, const Mat3& frame, const Vec4& offset, Vec4* point)
{
    Vu0::Set(*point, Vu0::Add(Vu0::Vec::Of(seg->objects[0]->worldPos), Vu0::Rotate(frame, Vu0::Vec::Of(offset))).q);
    return point;
}

// Chooses where spawn number index of count starts, and its direction (axis), of any length.
static inline void ChoosePointAndDirection(SpawnShape* shape, s32 index, s32 count, Vec4* pos, Vec4* axis)
{
    switch (shape->kind) {
    case SPAWN_SHAPE_POINT:
        *pos = shape->point;
        break;
    case SPAWN_SHAPE_BOX:
        pos->x = RandomInRange(shape->box[0].x, shape->box[1].x);
        pos->y = RandomInRange(shape->box[0].y, shape->box[1].y);
        pos->z = RandomInRange(shape->box[0].z, shape->box[1].z);
        break;
    case SPAWN_SHAPE_CURVE: {
        PathCurve* curve = shape->curve;
        f32 step = curve->lengths[curve->count - 1] / (f32)count;
        f32 lo = (f32)index * step;
        f32 t = RandomInRange(lo, lo + step);
        switch (shape->directionMode) {
        default:
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, t, pos, NULL);
            }
            break;
        case SPAWN_DIRECTION_ALONG_SHAPE:
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, t, pos, axis);
            }
            return;
        case SPAWN_DIRECTION_ACROSS_SHAPE: {
            Vec4 tangent;
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, t, pos, &tangent);
            }
            Vu0::Set(*axis, Vu0::Cross(Vu0::Vec::Of(tangent), Vu0::Vec::Of(shape->direction)).q);
            return;
        }
        }
        break;
    }
    case SPAWN_SHAPE_SEGMENTS: {
        f32 step = shape->segmentWeight / (f32)count;
        f32 along = RandomInRange((f32)index * step, (f32)(index + 1) * step);
        Vec4 offset;
        Mat3 frame;
        Vec4 at;
        Vec4 side;
        SpawnSegment* seg;
        for (s32 i = 0; i < shape->segmentCount; i++) {
            seg = &shape->segments[i];
            along -= seg->weight;
            if (along < 0.0f) {
                break;
            }
        }
        Vec4* direction = &AimFrameAlongSegment(seg, &frame)->r[2];
        BuildPerpendicularPair(direction, &frame.r[0], &g_unitXVector, &g_unitZVector);
        // How far along the segment its share of the spawns, whose density changes linearly from densityStart to
        // densityEnd, reaches what is left.
        along += seg->weight;
        f32 roots[2];
        if (seg->densityEnd != seg->densityStart) {
            SolveQuadratic((seg->densityEnd - seg->densityStart) * 0.5f / seg->distance, seg->densityStart, -along, roots);
        } else {
            roots[0] = along / seg->densityStart;
        }
        f32 fraction = roots[0] / seg->distance;
        ComputePolarOffset(&offset, RandomInRange(-PI, PI), (1.0f - fraction) * seg->radiusStart + fraction * seg->radiusEnd,
                           roots[0]);
        TransformPointBetweenFrames(NULL, shape->target, OffsetFromSegment(seg, frame, offset, &at), pos);
        switch (shape->directionMode) {
        case SPAWN_DIRECTION_ALONG_SHAPE:
            TransformDirectionBetweenFrames(NULL, shape->target, direction, axis);
            return;
        case SPAWN_DIRECTION_ACROSS_SHAPE: {
            Vu0::Set(side, NormalizeOrElse(Vu0::Cross(Vu0::Vec::Of(frame.r[2]), Vu0::Vec::Of(shape->direction)),
                                            Vu0::Vec::Of(g_unitXVector)).q);
            TransformDirectionBetweenFrames(NULL, shape->target, &side, axis);
            return;
        }
        }
        break;
    }
    case SPAWN_SHAPE_MESH: {
        SpawnMesh* mesh = &shape->mesh;
        f32 areaLeft = RandomInRange(0.0f, 1.0f) * mesh->totalArea;
        SpawnTriangle* tri;
        for (s32 i = 0; i < mesh->triangleCount; i++) {
            tri = &mesh->triangles[i];
            areaLeft -= tri->area;
            if (areaLeft <= 0.0f) {
                break;
            }
        }
        Vec4 corner[3];
        corner[0] = mesh->vertices[tri->corner[0]];
        corner[1] = mesh->vertices[tri->corner[1]];
        corner[2] = mesh->vertices[tri->corner[2]];
        f32 w0 = RandomInRange(0.0f, 1.0f);
        f32 w1 = RandomInRange(0.0f, 1.0f - w0);
        f32 w2 = 1.0f - w0 - w1;
        Vu0::Set(*pos, Vu0::MulXSum3(Vu0::Vec::Of(corner[0]), Vu0::Vec::Scalar(w0), Vu0::Vec::Of(corner[1]),
                                     Vu0::Vec::Scalar(w1), Vu0::Vec::Of(corner[2]), Vu0::Vec::Scalar(w2)).q);
        if (shape->directionMode == SPAWN_DIRECTION_MESH_NORMAL) {
            Vec4 normal[3];
            Vu0::Set(normal[0], Vu0::Vec::Of(mesh->normals[tri->corner[0]]).q);
            Vu0::Set(normal[1], Vu0::Vec::Of(mesh->normals[tri->corner[1]]).q);
            Vu0::Set(normal[2], Vu0::Vec::Of(mesh->normals[tri->corner[2]]).q);
            Vu0::Set(*axis, Vu0::MulXSum3(Vu0::Vec::Of(normal[0]), Vu0::Vec::Scalar(w0), Vu0::Vec::Of(normal[1]),
                                          Vu0::Vec::Scalar(w1), Vu0::Vec::Of(normal[2]), Vu0::Vec::Scalar(w2)).q);
            return;
        }
        break;
    }
    }
    switch (shape->directionMode) {
    case SPAWN_DIRECTION_FIXED:
        *axis = shape->direction;
        break;
    case SPAWN_DIRECTION_AWAY_FROM_POINT:
        Vu0::Set(*axis, Vu0::Sub(Vu0::Vec::Of(*pos), Vu0::Vec::Of(shape->direction)).q);
        break;
    case SPAWN_DIRECTION_FROM_CAMERA:
        if (shape->target) {
            Vu0::Set(*axis, Vu0::RotateTransposed(shape->target->worldRot,
                                                  Vu0::Rotate(g_camera->rotationMatrix, Vu0::Vec::Of(shape->direction))).q);
        } else {
            Vu0::Set(*axis, Vu0::Rotate(g_camera->rotationMatrix, Vu0::Vec::Of(shape->direction)).q);
        }
        break;
    default:
        *axis = g_unitXVector;
        break;
    }
}

// Chooses where spawn number index of count starts and its unit direction (axis), in the target's frame. The spawns
// are spread evenly along a curve or along segments, and are at random places of a box or a mesh.
void ChooseSpawnPosition(SpawnShape* shape, s32 index, s32 count, Vec4* pos, Vec4* axis)
{
    ChoosePointAndDirection(shape, index, count, pos, axis);
    Vu0::Vec unit = NormalizeOrElse(Vu0::Vec::Of(*axis), Vu0::Vec::Of(g_unitXVector));
    Vu0::Set(*axis, unit.q);
    Vu0::Set(*pos, Vu0::Add(Vu0::Vec::Of(*pos), Vu0::MulX(unit, Vu0::Vec::Scalar(RandomInRange(shape->jitter)))).q);
}

// Brings a spawn from the target's frame to the world, its velocity with as much of the target's motion
// as anchorMotionMode says.
void ConvertSpawnToWorld(SpawnShape* self, Vec4* pos, Vec4* velocity)
{
    if (self->target) {
        TransformPointBetweenFrames(self->target, NULL, pos, pos);
        if (self->anchorMotionMode != ANCHOR_MOTION_NONE) {
            TransformDirectionBetweenFrames(self->target, NULL, velocity, velocity);
            if (self->anchorMotionMode != ANCHOR_MOTION_TURN_ONLY) {
                Vec4* ref = pos;
                if (self->anchorMotionMode != ANCHOR_MOTION_AT_POINT) {
                    ref = &self->target->worldPos;
                }
                Vec4 motion;
                ComputeObjectMotionInFrame(self->target, NULL, ref, &motion, NULL, NULL, NULL);
                Vu0::Q(*velocity) = Vu0::Add(Vu0::Q(*velocity), Vu0::Q(motion));
            }
        }
    }
}

// Lays spawnCount spawns out in rings of ringSize (0 for one ring) spread evenly over the span of
// angles.
void InitSpawnRing(s32 ringSize, ParticleRange* span, s32 spawnCount, SpawnRing* out)
{
    if (ringSize > 0) {
        out->count = ringSize < spawnCount ? ringSize : spawnCount;
    } else {
        out->count = spawnCount;
    }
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

// Computes the velocity of spawn number index: the direction of its slot in its ring around the axis, strayed by
// the jitter, at a random speed.
void ComputeSpawnRingVelocity(SpawnRing* ring, ParticleRange* speed, Vec4* axis, s32 index, Vec4* velocity, f32 jitter,
                              f32 flatten)
{
    Vec4 localVelocity;
    s32 ringIndex = index / ring->count;
    s32 slot = index % ring->count;
    f32 across = ring->firstRing + (f32)ringIndex * ring->ringStep;
    f32 around = ring->startAngle + (f32)slot * ring->slotAngle;
    if (jitter != 0.0f) {
        across += jitter * RandomFloatInRange(-0.5f, 0.5f) * ring->ringStep;
        around += jitter * RandomFloatInRange(-0.5f, 0.5f) * ring->slotAngle;
    }
    across = WrapAngle(across + HALF_PI);
    around = WrapAngle(around);
    ComputeDirectionFromAngles((Vec3*)&localVelocity, around, across, RandomFloatInRange(speed->lo, speed->hi));
    Mat3 basis;
    basis.r[2] = *axis;
    localVelocity.z *= flatten;
    BuildPerpendicularPair(&basis.r[2], &basis.r[0], &g_unitXVector, &g_unitZVector);
    Vu0::Q(*velocity) = Vu0::Rotate(basis, Vu0::Q(localVelocity));
}

// Chooses the velocity of spawn number index, the time it appears (in the past, by its starting age) and the
// time it ends, and moves it by the time it has already traveled.
void ChooseSpawnVelocityAndLifetime(SpawnMotion* self, SpawnRing* ring, SpawnShape* shape, s32 index, Vec4* pos, Vec4* axis,
                                    Vec4* velocity, f32* start, f32* end)
{
    ComputeSpawnRingVelocity(ring, &self->speed, axis, index, velocity, self->ringJitter, self->flatten);
    *start = g_gameClock.time - RandomFloatInRange(self->age.lo, self->age.hi);
    *end = *start + self->life;
    f32 travelTime = RandomFloatInRange(self->travelTime.lo, self->travelTime.hi);
    if (travelTime != 0.0f) {
        Vec4 travelTimes;
        Vu0::Q(travelTimes) = Vu0::FromFloat(travelTime);
        Vu0::Q(*pos) = Vu0::MulAddX(Vu0::Q(*pos), Vu0::Q(*velocity), Vu0::Q(travelTimes));
    }
}

// Makes count effects at the points given, each with its trail, in the effect system kept in systems or
// a new one.
void SpawnEffects(SpawnSettings* settings, SpawnSystems* systems, s32 count, Vec4* positions, Vec4* velocities, f32* starts,
                  f32* ends)
{
    PlacedObject* target = settings->shape.target;
    EffectSystem* system = NULL;
    SpawnOutput* output = &settings->output;
    if (systems) {
        if (systems->effectSystem) {
            system = *systems->effectSystem;
        }
    }
    if (!system) {
        system = AcquireEffectSystem(g_currentWorld, output->effects.exclusiveSystem);
        if (!system) {
            return;
        }
        if (systems) {
            if (systems->effectSystem) {
                *systems->effectSystem = system;
            }
        }
        SetEffectSystemBoundsMargin(system, settings);
        if (systems && systems->listener) {
            system->desc->addListener(system, systems->listener);
        }
    }
    if (system) {
        for (s32 i = 0; i < count; i++) {
            Effect* effect = CreateEffect(output->effects.kind, system);
            if (!effect) {
                break;
            }
            Vec4* at = positions + i;
            const EffectMethods* methods = effect->vt;
            f32 scale = RandomFloatInRange(output->effects.scaleRange.lo, output->effects.scaleRange.hi);
            methods->init(effect, at, scale, output->effects.collider);
            f32 sizeLinear = output->effects.sizeCurve.y;
            if (sizeLinear != 0.0f || output->effects.sizeCurve.z != 0.0f) {
                effect->sizeCurve.y = sizeLinear;
                effect->sizeCurve.z = output->effects.sizeCurve.z;
            }
            Vu0::Q(effect->velocity) = Vu0::Q(velocities[i]);
            effect->start = starts[i];
            effect->life = ends[i] - starts[i];
            Vu0::Q(effect->alphaCurve) = Vu0::Q(settings->motion.opacityCurve);
            FillVelocityStep((VelocityStep*)&effect->drag, settings);
            if (output->effects.shownObject) {
                effect->object = output->effects.shownObject;
            }
            if (target) {
                effect->rotation = target->worldRot;
            }
            if (output->effects.trailKind != -1) {
                Effect* trail = CreateEffect(output->effects.trailKind, NULL);
                if (!trail) {
                    // Bug: the effect stays, without the settings of its kind.
                    break;
                }
                trail->vt->init(trail, &effect->pos, effect->sizeCurve.x * 0.5f, NULL);
                SetTrailSegmentAnchor(trail, TRAIL_ANCHOR_EFFECT, effect);
            }
            if (effect->vt->applySpawnSettings) {
                effect->vt->applySpawnSettings(effect, settings);
            }
        }
        if (IsListEmpty(&system->effects)) {
            system->desc->removeFromParent(system);
        }
    }
}

// Adds count particles at the points given to the particle system kept in systems or a new one. A new
// particle is written to both banks of its chunk, as the chunk may be moving from one to the other this
// frame.
void SpawnParticles(SpawnSettings* settings, SpawnSystems* systems, s32 count, Vec4* positions, Vec4* velocities, f32* starts,
                    f32* ends, Vec4* secondPositions, Vec4* secondVelocities)
{
    ParticleSystem* system = NULL;
    if (systems) {
        if (systems->particleSystem) {
            system = *systems->particleSystem;
        }
    }
    if (!system) {
        World* world = g_currentWorld;
        if (!world->particleChunkPool.head) {
            return;
        }
        if (settings->output.particles.motionMode == PARTICLE_MOTION_CURVED) {
            if (!world->particleSecondEndPool.head) {
                return;
            }
        }
        system = AcquireParticleSystem(world);
        if (!system) {
            return;
        }
        if (systems) {
            if (systems->particleSystem) {
                *systems->particleSystem = system;
            }
        }
        SetParticleSystemLook(system, settings);
        if (systems && systems->listener) {
            system->desc->addListener(system, systems->listener);
        }
        if (!system) {
            return;
        }
    }
    ParticleChunk* chunk = (ParticleChunk*)system->chunks.head;
    s32 i = 0;
    while (i < count && (chunk || (chunk = AcquireParticleChunk(system)))) {
        u32 index = chunk->count;
        ParticleBank* other = &chunk->banks[1];
        while (index < PARTICLE_CHUNK_CAPACITY && i < count) {
            Vec4* particlePos = &chunk->banks[0].pos[index];
            Vec4* particleVel = &chunk->banks[0].vel[index];
            ParticleLook* look = &chunk->banks[0].look[index];
            *particlePos = positions[i];
            particlePos->w = starts[i];
            *particleVel = velocities[i];
            particleVel->w = ends[i];
            FillMemory(look, 0, sizeof(*look));
            s32 color = RandomIntInRange(0, system->colorCount - 1);
            look->color = color;
            if (system->pairedColors != 0) {
                look->color = color & ~1u;
            }
            if (settings->output.particles.randomFirstFrame != 0) {
                look->firstFrame = RandomIntInRange(0, system->frameCount - 1);
            }
            if (system->spriteKind == PARTICLE_SPRITE_SPINNING) {
                f32 turnRate = RandomInRange(settings->output.particles.turnRateRange);
                look->turnRate = turnRate;
                if (settings->output.particles.fixedTurnDirection == 0) {
                    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(g_camera->rotationMatrix.r[1]), Vu0::Q(*particleVel))) > 0.0f) {
                        look->turnRate = -turnRate;
                    }
                }
                if (settings->output.particles.randomAngle != 0) {
                    look->angle = RandomFloatInRange(-PI, PI);
                }
            }
            if (system->motionMode == PARTICLE_MOTION_CURVED) {
                ParticleSecondEnd* end = &chunk->secondEnds[index];
                Vu0::Q(end->pos) = Vu0::Q(secondPositions[i]);
                Vu0::Q(end->vel) = Vu0::Q(secondVelocities[i]);
            }
            other->pos[index] = *particlePos;
            other->vel[index] = *particleVel;
            other->look[index] = *look;
            chunk->count++;
            system->particleCount++;
            i++;
            index++;
        }
        chunk = chunk->next;
    }
}

// Makes the points of a spawn: count positions, velocities, starts and ends from the settings, placed in the
// settings' moving frame if they have one, then brought to the world if asked for.
void GenerateSpawnPoints(s32 count, SpawnSettings* settings, SpawnPoints* out)
{
    SpawnRing ring;
    out->positions = (Vec4*)AllocateBackMemory(count * sizeof(Vec4));
    out->velocities = (Vec4*)AllocateBackMemory(count * sizeof(Vec4));
    out->starts = (f32*)AllocateBackMemory(count * sizeof(f32));
    out->ends = (f32*)AllocateBackMemory(count * sizeof(f32));
    InitSpawnRing(settings->motion.ringSize, &settings->motion.ringSpan, count, &ring);
    for (s32 i = 0; i < count; i++) {
        Vec4 axis;
        ChooseSpawnPosition(&settings->shape, i, count, &out->positions[i], &axis);
        ChooseSpawnVelocityAndLifetime(&settings->motion, &ring, &settings->shape, i, &out->positions[i], &axis,
                                       &out->velocities[i], &out->starts[i], &out->ends[i]);
        SpawnFrame* frame = settings->shape.frame;
        if (frame) {
            u128* pos = &Vu0::Q(out->positions[i]);
            *pos = Vu0::Add(Vu0::Rotate(frame->rot, *pos), Vu0::Q(frame->pos));
            u128* vel = &Vu0::Q(out->velocities[i]);
            u128 rel = Vu0::Sub(Vu0::Q(out->positions[i]), Vu0::Q(frame->pos));
            u128 spun = Vu0::Cross(Vu0::Q(frame->spin), rel);
            u128 moved = Vu0::Add(Vu0::Rotate(frame->rot, *vel), Vu0::Q(frame->vel));
            *vel = Vu0::Add(moved, spun);
        }
        if (out->inWorld != 0) {
            ConvertSpawnToWorld(&settings->shape, &out->positions[i], &out->velocities[i]);
        }
    }
}

// Makes the second ends of curved particles from the points their end source spawns. Each point is carried along to
// where the source's target will be when its particle ends, and its velocity is reversed, because the particle arrives
// there instead of leaving.
void GenerateSpawnEndPoints(s32 count, SpawnSettings* settings, SpawnPoints* first, SpawnPoints* second)
{
    SpawnFrame frame;
    Vec4 position;
    Vec4 velocity;
    Vec4 spinRate;
    Mat3 rotation;
    frame.Clear();
    EffectSource* source = settings->output.particles.endSource;
    SpawnSettings* sourceSettings = source->settings;
    PlacedObject* savedTarget = sourceSettings->shape.target;
    if (source->targetId == OBJECT_ID_NONE) {
        sourceSettings->shape.target = source->parent;
    }
    if (source->settings->shape.target == source->parent) {
        ComputeTriggeredEffectFrame(source, &frame.pos, &frame.rot);
        source->settings->shape.frame = &frame;
    }
    second->inWorld = 0;
    GenerateSpawnPoints(count, source->settings, second);
    source->settings->shape.frame = NULL;
    f32 lastTimeLeft = TIME_NEVER;
    for (s32 i = 0; i < count; i++) {
        Vec4 rotated;
        if (source->settings->shape.target) {
            // The target's frame is worked out once for each run of equal end times.
            f32 timeLeft = first->ends[i] - g_gameClock.time;
            if (!AreFloatsNearlyEqual(timeLeft, lastTimeLeft, 0.0001f)) {
                lastTimeLeft = timeLeft;
                ComputeObjectFrameAhead(source->settings->shape.target, NULL, lastTimeLeft, &position, &rotation, &velocity,
                                         &spinRate);
            }
            Vu0::Set(rotated, Vu0::Rotate(rotation, Vu0::Q(second->positions[i])));
            Vu0::Q(second->positions[i]) = Vu0::Add(Vu0::Q(position), Vu0::Vec::Of(rotated).q);
            s32 mode = source->settings->shape.anchorMotionMode;
            if (mode != ANCHOR_MOTION_NONE) {
                Vu0::Q(second->velocities[i]) = Vu0::Rotate(rotation, Vu0::Q(second->velocities[i]));
                if (mode != ANCHOR_MOTION_TURN_ONLY) {
                    // Bug: for ANCHOR_MOTION_AT_POINT the arm of the spin is the point's place in the world, not its
                    // offset from the target. For ANCHOR_MOTION_AT_ANCHOR it is that offset, but the velocity at the
                    // target itself has no arm.
                    u128 moved = Vu0::Add(Vu0::Q(second->velocities[i]), Vu0::Q(velocity));
                    u128 spin = Vu0::Q(spinRate);
                    Vu0::Q(second->velocities[i]) = Vu0::Add(moved,
                        Vu0::Cross(spin, Vu0::Q(mode == ANCHOR_MOTION_AT_POINT ? second->positions[i] : rotated)));
                }
            }
        }
        Vu0::Vec neg = Vu0::Vec::FromFloat(-1.0f);
        u128 negated = Vu0::MulX(Vu0::Q(second->velocities[i]), neg.q);
        Vu0::Set(rotated, neg.q);
        Vu0::Q(second->velocities[i]) = negated;
    }
    source->settings->shape.target = savedTarget;
}

// Spawns count effects or particles from the settings, in the systems given (a new one when null).
void SpawnFromSettings(s32 count, SpawnSettings* settings, SpawnSystems* systems)
{
    SpawnPoints points;
    SpawnPoints endPoints;
    if (count == 0) {
        return;
    }
    PushBackMemoryMark();
    points.inWorld = 1;
    GenerateSpawnPoints(count, settings, &points);
    if (settings->output.effectMode == SPAWN_EFFECT_MODE_EFFECTS) {
        SpawnEffects(settings, systems, count, points.positions, points.velocities, points.starts, points.ends);
    } else {
        if (settings->output.particles.motionMode == PARTICLE_MOTION_CURVED) {
            GenerateSpawnEndPoints(count, settings, &points, &endPoints);
        } else {
            endPoints.positions = NULL;
            endPoints.velocities = NULL;
        }
        SpawnParticles(settings, systems, count, points.positions, points.velocities, points.starts, points.ends,
                       endPoints.positions, endPoints.velocities);
    }
    PopBackMemoryMark();
}

// Spawns count effects at a point without a spawner.
void SpawnEffectsAt(const Vec4* point, const Vec4* direction, s32 count, SpawnEffectParams* effects, SpawnMotion* motion,
                    EffectSystem** effectSystemCache, BaseObject* listener)
{
    SpawnSettings settings;
    InitSpawnSettings(&settings);
    ClearedSpawnSystems systems;
    settings.shape.point = *point;
    settings.shape.direction = *direction;
    settings.motion = *motion;
    systems.effectSystem = effectSystemCache;
    systems.listener = listener;
    settings.output.effectMode = SPAWN_EFFECT_MODE_EFFECTS;
    settings.output.effects = *effects;
    SpawnFromSettings(count, &settings, &systems);
}

// Makes the splash of something that falls into a liquid: triggers the world's splash effects at the point.
// Their ripples take rippleSize, and their droplets end in the liquid.
void SpawnSplashAtPoint(const Vec4* point, LiquidVolume* liquid, f32 rippleSize)
{
    TriggeredEffectGroup* group = (TriggeredEffectGroup*)g_currentWorld->keyedObjects[WORLD_KEYED_SPLASH_SPAWNERS];

    if (!group) {
        return;
    }
    for (s32 i = 0; i < group->count; i++) {
        EffectSource* burst = (EffectSource*)group->members[i];
        ObjectMessage message;
        message.flags = SPAWN_MESSAGE_POINT;
        message.point = *point;
        if (burst->settings->output.effectMode == SPAWN_EFFECT_MODE_EFFECTS) {
            switch (burst->settings->output.effects.kind) {
            case EFFECT_KIND_RIPPLE:
                message.flags = SPAWN_MESSAGE_POINT | SPAWN_MESSAGE_EFFECT_SCALE;
                message.scale = rippleSize;
                break;
            case EFFECT_KIND_DROPLET:
                message.flags = SPAWN_MESSAGE_POINT | SPAWN_MESSAGE_LINKED_OBJECT;
                message.linkedObject = liquid;
                break;
            }
        }
        burst->desc->receiveMessage(burst, &message);
    }
}

// Makes a ripple at a point that rides the oscillator of the object it is on.
void SpawnRippleEffect(const Vec4* pos, PlacedObject* source, f32 size)
{
    Effect* effect = CreateEffect(EFFECT_KIND_RIPPLE, NULL);
    if (effect) {
        effect->vt->init(effect, pos, size, NULL);
        effect->life = 0.75f;
        if (source->model.oscillatedParts) {
            effect->oscillator = source->model.oscillatedParts->oscillator;
        }
    }
}

// The most segments a shape holds.
#define SPAWN_SEGMENT_CAPACITY 32

// Adds a segment to a shape, making it one of segments. A negative end radius or density takes the
// start's.
void AddSpawnSegment(SpawnShape* self, s32 fromId, s32 toId, f32 radiusStart, f32 densityStart, f32 radiusEnd,
                     f32 densityEnd, BaseObject* owner)
{
    self->kind = SPAWN_SHAPE_SEGMENTS;
    if (!self->segments) {
        self->segments = (SpawnSegment*)AllocateZeroedFrontMemory(SPAWN_SEGMENT_CAPACITY * sizeof(SpawnSegment));
    }
    if (self->segmentCount < SPAWN_SEGMENT_CAPACITY) {
        s32 index = self->segmentCount;
        SpawnSegment* segment = self->segments + index;
        self->segmentCount = index + 1;
        segment->ids[0] = fromId;
        segment->ids[1] = toId;
        segment->densityStart = densityStart;
        if (densityEnd >= 0.0f) {
            segment->densityEnd = densityEnd;
        } else {
            segment->densityEnd = densityStart;
        }
        segment->radiusStart = radiusStart;
        if (radiusEnd >= 0.0f) {
            segment->radiusEnd = radiusEnd;
        } else {
            segment->radiusEnd = radiusStart;
        }
    }
}

// Looks up the objects the settings themselves name: where curved particles end, and the ends of
// segments.
void ResolveSpawnSettingsLinks(SpawnSettings* settings, BaseObject* owner)
{
    if (settings->output.effectMode == SPAWN_EFFECT_MODE_PARTICLES && settings->output.particles.endSourceId != OBJECT_ID_NONE) {
        settings->output.particles.endSource =
            (EffectSource*)FindFirstObjectById(owner->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                               settings->output.particles.endSourceId, owner);
    }
    if (settings->shape.kind == SPAWN_SHAPE_SEGMENTS) {
        f32 total = 0.0f;
        for (s32 i = 0; i < settings->shape.segmentCount; i++) {
            SpawnSegment* segment = &settings->shape.segments[i];
            for (s32 j = 0; j < 2; j++) {
                segment->objects[j] =
                    (PlacedObject*)FindFirstObjectById(owner->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                       segment->ids[j], owner);
            }
            f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(segment->objects[0]->worldPos),
                                                             Vu0::Q(segment->objects[1]->worldPos))));
            segment->distance = distance;
            segment->weight = (segment->densityStart + segment->densityEnd) * (distance * 0.5f);
            total += segment->weight;
        }
        settings->shape.segmentWeight = total;
    }
}

// Fills in how the velocity of a spawn changes, from its settings.
void FillVelocityStep(VelocityStep* step, SpawnSettings* settings)
{
    step->drag = settings->motion.drag;
    step->acceleration = settings->motion.acceleration;
    step->swirlRate = settings->motion.swirlRate;
    Vu0::Q(step->swirlAxis) = Vu0::NormalizeOr(Vu0::Q(settings->motion.swirlAxis), Vu0::Q(g_unitZVector));
    step->swirlMode = settings->motion.swirlMode;
    step->swirlFrame = settings->shape.target;
}

// Builds the matrix that takes a velocity through a step of dt: dragged and accelerated, then turned by the
// swirl.
void BuildVelocityStepMatrix(VelocityStep* step, f32 dt, Mat4A* out)
{
    Mat4A change = g_identityMatrix4.m;
    change.m[2][2] = change.m[1][1] = change.m[0][0] = step->drag;
    change.m[3][0] = step->acceleration.x;
    change.m[3][1] = step->acceleration.y;
    change.m[3][2] = step->acceleration.z;
    Mat4A turn = g_identityMatrix4.m;
    if (step->swirlRate != 0.0f) {
        Vec4 axis;
        if (step->swirlMode == 1 && step->swirlFrame) {
            TransformDirectionBetweenFrames(step->swirlFrame, NULL, &step->swirlAxis, &axis);
        } else {
            axis = step->swirlAxis;
        }
        BuildAxisAngleMatrix(&axis, step->swirlRate * dt, (Mat3*)&turn);
    }
    Mat4A term;
    Mat4A scaled;
    Mat4A* result = &scaled;
    Mat4A product = MultiplyMatrices(turn, change);
    ScaleMatrix(result, &product, Vu0::ScalarInGpr(dt));
    term = scaled;
    AddMatrices(&turn, &term, out);
}

// The triggered effect's start method: takes it out of the world, as only its owner triggers it.
void StartTriggeredEffect(TriggeredEffect* self)
{
    StartObject(self);
    self->desc->removeFromParent(self);
}

// Computes the frame of a triggered effect in its parent's frame, through the groups it is in.
void ComputeTriggeredEffectFrame(TriggeredEffect* self, Vec4* pos, Mat3* rot)
{
    *pos = g_zeroVector;
    *rot = self->rot;
    while (self->group) {
        Vu0::Q(*pos) = Vu0::Add(Vu0::Rotate(self->group->rot, Vu0::Q(*pos)), Vu0::Rotate(self->group->rot, Vu0::Q(self->pos)));
        MulRotationInto(rot, self->group->rot, *rot);
        self = self->group;
    }
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(self->pos));
}

// Triggers an effect with its own settings.
void TriggerEffect(TriggeredEffect* self)
{
    ObjectMessage message;
    FillMemory(&message, 0, sizeof(message));
    self->desc->receiveMessage(self, &message);
}

// Triggers an effect with some of its settings replaced (SpawnMessageFlag).
void TriggerEffectWithMessage(TriggeredEffect* self, s32 flags, PlacedObject* owner, Vec4* direction, Vec4* point, f32 scale,
                              f32 radius)
{
    ObjectMessage message;
    message.flags = flags;
    message.owner = owner;
    Vu0::Q(message.direction) = Vu0::Q(*direction);
    Vu0::Q(message.point) = Vu0::Q(*point);
    message.scale = scale;
    message.radius = radius;
    self->desc->receiveMessage(self, &message);
}

// The triggered effect's message method: this class spawns nothing.
void ReceiveTriggeredEffectMessage()
{
}

// The group's load method: creates and loads its members. The members of an object group are taken in its
// place. Only bursts and triggered effect groups are taken.
void LoadTriggeredEffectGroup(TriggeredEffectGroup* self, BufferedStream* stream)
{
    void* created[TRIGGERED_EFFECT_GROUP_CAPACITY];
    ReadTransformObject(self, stream);
    s32 total = ReadStreamS16(stream);
    for (s32 i = 0; i < total; i++) {
        s32 kind = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptEntry = ReadStreamS16(stream);
        BaseObject* obj = CreateObject(kind, self->world, self->parent, id, scriptEntry);
        s32 createdCount;
        obj->desc->load(obj, stream);
        if (obj->desc->flags & CLASS_FLAG_OBJECT_GROUP) {
            ObjectGroupMember* link = (ObjectGroupMember*)((ObjectGroup*)obj)->members.head;
            createdCount = 0;
            while (link) {
                if ((u32)createdCount < TRIGGERED_EFFECT_GROUP_CAPACITY) {
                    created[createdCount] = link->object;
                    createdCount++;
                }
                link = link->next;
            }
        } else {
            created[0] = obj;
            createdCount = 1;
        }
        for (s32 j = 0; j < createdCount; j++) {
            TriggeredEffect* member = (TriggeredEffect*)created[j];
            if (IsObjectOfKind(member, CLASS_TRIGGERED_EFFECT_GROUP) || IsObjectOfKind(member, CLASS_EFFECT_BURST)) {
                member->desc->removeFromParent(member);
                if ((u32)self->count < TRIGGERED_EFFECT_GROUP_CAPACITY) {
                    self->members[self->count++] = member;
                    member->group = self;
                }
            }
        }
    }
}

// The group's copy method: copies its members too.
void CopyTriggeredEffectGroup(TriggeredEffectGroup* self, TriggeredEffectGroup* src)
{
    CopyObjectData(self, src);
    for (s32 i = 0; i < self->count; i++) {
        TriggeredEffect* copy = (TriggeredEffect*)CreateObjectCopy(self->members[i], self->world, self->parent);
        copy->desc->removeFromParent(copy);
        self->members[i] = copy;
        copy->group = self;
    }
}

// The group's post-load method, which passes on to its members.
void ResolveTriggeredEffectGroupLinks(TriggeredEffectGroup* self)
{
    for (s32 i = 0; i < self->count; i++) {
        TriggeredEffect* member = self->members[i];
        void (*postLoad)(BaseObject*) = member->desc->postLoad;
        if (postLoad) {
            postLoad(member);
        }
    }
}

// The group's message method: triggers every member.
void ReceiveTriggeredEffectGroupMessage(TriggeredEffectGroup* self, ObjectMessage* message)
{
    for (s32 i = 0; i < self->count; i++) {
        TriggeredEffect* member = self->members[i];
        member->desc->receiveMessage(member, message);
    }
}

// Initializer of the effect source.
void InitEffectSource(EffectSource* self)
{
    InitTransformObject(self);
    self->targetId = OBJECT_ID_NONE;
    self->pathCurveId = OBJECT_ID_NONE;
}

// The effect source's load method, like the spawner's (LoadEffectSpawner).
void LoadEffectSource(EffectSource* self, BufferedStream* stream)
{
    self->settings = (SpawnSettings*)AllocateZeroedFrontMemory(sizeof(SpawnSettings));
    InitSpawnSettings(self->settings);
    ReadTransformObject(self, stream);
    s32 curveIndex = ReadStreamS8(stream);
    if (curveIndex != -1) {
        SpawnSettings* owned = GetEffectSourceSettings(self, 1);
        owned->shape.curve = CreatePathCurve(curveIndex);
        if (owned->shape.curve->vt->read) {
            owned->shape.curve->vt->read(owned->shape.curve, stream);
        }
    }
    if (self->settings->shape.kind == SPAWN_SHAPE_MESH) {
        ReadSpawnMesh(&self->settings->shape.mesh, stream);
    }
    s32 colorCount = ReadStreamU16(stream);
    if (colorCount != 0) {
        SpawnSettings* owned = GetEffectSourceSettings(self, 1);
        ReadParticleColors(&owned->output.particles, colorCount, self, stream);
    }
}

// The effect source's copy method. The copy shares the settings.
void CopyEffectSource(EffectSource* self, EffectSource* src)
{
    CopyObjectData(self, src);
    self->settings->uses += 1;
}

// The effect source's post-load method: looks up the objects its ids name.
void ResolveEffectSourceLinks(EffectSource* self)
{
    if (self->targetId != OBJECT_ID_NONE || self->pathCurveId != OBJECT_ID_NONE
        || self->settings->shape.kind == SPAWN_SHAPE_SEGMENTS
        || (self->settings->output.effectMode == SPAWN_EFFECT_MODE_PARTICLES
            && self->settings->output.particles.endSourceId != OBJECT_ID_NONE)) {
        SpawnSettings* own = GetEffectSourceSettings(self, 1);
        if (self->targetId != OBJECT_ID_NONE) {
            own->shape.target =
                (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                   self->targetId, self);
        }
        if (self->pathCurveId != OBJECT_ID_NONE) {
            PathCurveObject* object =
                (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                      self->pathCurveId, self);
            own->shape.curve = object->curve;
            own->shape.target = object->parent;
        }
    }
    ResolveSpawnSettingsLinks(self->settings, self);
}

// The effect source's message method: it spawns nothing itself.
void ReceiveEffectSourceMessage(void)
{
}

// Adds a segment to the source's shape.
void AddEffectSourceSegment(EffectSource* self, s32 fromId, s32 toId, f32 radiusStart, f32 densityStart, f32 radiusEnd,
                            f32 densityEnd)
{
    SpawnSettings* own = GetEffectSourceSettings(self, 1);
    AddSpawnSegment(&own->shape, fromId, toId, radiusStart, densityStart, radiusEnd, densityEnd, self);
}

// Returns the source's settings, its own copy if they are about to change (a property's target).
SpawnSettings* GetEffectSourceSettings(EffectSource* self, s32 forWrite)
{
    if (forWrite == 1) {
        self->settings = UnshareSpawnSettings(self->settings);
    }
    return self->settings;
}

// Initializer of the effect burst.
void InitEffectBurst(EffectBurst* self)
{
    InitEffectSource(self);
    self->shownObjectId = OBJECT_ID_NONE;
    self->hitMarkId = OBJECT_ID_NONE;
    self->colliderId = OBJECT_ID_NONE;
}

// The burst's post-load method: looks up the objects its ids name.
void ResolveEffectBurstLinks(EffectBurst* self)
{
    ResolveEffectSourceLinks(self);
    if (self->shownObjectId == OBJECT_ID_NONE && self->hitMarkId == OBJECT_ID_NONE && self->colliderId == OBJECT_ID_NONE) {
        return;
    }
    SpawnSettings* owned = GetEffectSourceSettings(self, 1);
    if (self->shownObjectId != OBJECT_ID_NONE) {
        owned->output.effects.shownObject =
            FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->shownObjectId, self);
    }
    if (self->hitMarkId != OBJECT_ID_NONE) {
        owned->output.effects.hitMarkObject =
            FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->hitMarkId, self);
    }
    if (self->colliderId != OBJECT_ID_NONE) {
        BaseObject* collider = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                   self->colliderId, self);
        if (IsObjectOfKind(collider, CLASS_COLLIDER)) {
            owned->output.effects.collider = (Collider*)collider;
        }
    }
}

// The burst's notification method.
void HandleEffectBurstNotification(EffectBurst* self, s32 kind, BaseObject* other)
{
    ForgetDetachedSystem(self, kind, other);
}

// The burst's message method: queues the message until the burst's delay is over, or spawns at once when it has no
// delay or the queue is full.
void ReceiveEffectBurstMessage(EffectBurst* self, ObjectMessage* message)
{
    s32 isQueued = 0;

    if (self->delay > 0.0f) {
        DelayedEffectBurst* queued = (DelayedEffectBurst*)PopFreeSlot(&self->world->delayedEffectBurstPool);
        if (queued) {
            queued->receiver = self;
            queued->body = *message;
            isQueued = 1;
            queued->due = g_gameClock.time + self->delay;
            ClearListLinks(&queued->link);
            AppendToList(&self->world->delayedEffectBursts, queued);
        }
    }
    if (isQueued == 0) {
        SpawnEffectBurst(self, message);
    }
}

// Returns the burst's sound settings, made on first use (a property's target).
SoundParams* EnsureEffectBurstSound(EffectBurst* self)
{
    if (!self->soundParams) {
        InitSoundParams(&self->soundParams);
    }
    return self->soundParams;
}

// Spawns a burst with the message's settings in place of the burst's own, and plays its sound where it
// is.
void SpawnEffectBurst(EffectBurst* self, ObjectMessage* message)
{
    SpawnSettings settings = *self->settings;
    SpawnFrame frame;
    SpawnSystems kept;
    Vec4 soundPos;
    s32 count;
    if (message->flags & SPAWN_MESSAGE_COUNT) {
        count = message->count;
    } else {
        count = (s32)RandomFloatInRange(self->countMin, self->countMax);
    }
    if (message->flags & SPAWN_MESSAGE_TARGET) {
        settings.shape.target = message->owner;
    }
    if (message->flags & SPAWN_MESSAGE_DIRECTION) {
        settings.shape.direction = message->direction;
    }
    if (message->flags & SPAWN_MESSAGE_POINT) {
        settings.shape.kind = SPAWN_SHAPE_POINT;
        settings.shape.point = message->point;
    } else if (message->flags & SPAWN_MESSAGE_FRAME) {
        settings.shape.frame = message->frame;
        settings.shape.target = self->parent;
    } else {
        frame.Clear();
        ComputeTriggeredEffectFrame(self, &frame.pos, &frame.rot);
        settings.shape.frame = &frame;
        if (!(message->flags & SPAWN_MESSAGE_TARGET)) {
            settings.shape.target = self->parent;
        }
    }
    // Particles take the scale (given as such or as a percentage) in their size and speed. Fewer are spawned the
    // farther it is from 1 either way, but never under half the most.
    if (message->flags & SPAWN_MESSAGE_SCALE && settings.output.effectMode == SPAWN_EFFECT_MODE_PARTICLES) {
        f32 given = message->scale;
        f32 scale;
        if (given == 0.0f) {
            scale = message->percent * 0.01f;
        } else {
            scale = given;
        }
        if (scale < 1.0f) {
            count = (s32)((f32)count * scale);
        } else {
            count = (s32)((f32)count / scale);
        }
        s32 least = (s32)self->countMax / 2;
        count = least < count ? count : least;
        f32 ratio = ClampToRange(&g_burstSpeedScaleRange, scale);
        settings.motion.speed.lo *= ratio;
        settings.motion.speed.hi *= ratio;
        scale = MaxF(0.5f, scale);
        Vec3* size = &settings.output.particles.sizeCurve;
        StoreScaledQuadword(size, scale, size);
    }
    if (settings.output.effectMode == SPAWN_EFFECT_MODE_EFFECTS) {
        if (message->flags & SPAWN_MESSAGE_EFFECT_SCALE) {
            settings.output.effects.scaleRange.hi = settings.output.effects.scaleRange.lo = message->scale;
        }
        if (message->flags & SPAWN_MESSAGE_LINKED_OBJECT) {
            settings.output.effects.collider = message->linkedObject;
        }
    }
    SpawnSystems* systems;
    if (self->keepsSystems != 0) {
        kept.particleSystem = &self->particleSystem;
        kept.effectSystem = &self->effectSystem;
        kept.listener = self;
        systems = &kept;
    } else {
        systems = NULL;
    }
    SpawnFromSettings(count, &settings, systems);
    // The sound plays at the shape's point, the middle of its box, the start of its curve or the center of its
    // mesh, and for segments at the origin of the frame they are placed in.
    if (self->soundParams) {
        switch (settings.shape.kind) {
        case SPAWN_SHAPE_POINT:
            soundPos = settings.shape.point;
            break;
        case SPAWN_SHAPE_BOX:
            Vec4 half;
            Vu0::Q(half) = Vu0::FromFloat(0.5f);
            Vu0::Q(soundPos) = Vu0::MulXSum(Vu0::Q(settings.shape.box[0]), Vu0::Q(half), Vu0::Q(settings.shape.box[1]),
                                            Vu0::Q(half));
            break;
        case SPAWN_SHAPE_CURVE:
            soundPos = settings.shape.curve->points[0];
            break;
        case SPAWN_SHAPE_SEGMENTS:
            soundPos = g_zeroVector;
            break;
        case SPAWN_SHAPE_MESH:
            soundPos = settings.shape.mesh.center;
            break;
        }
        if (settings.shape.frame) {
            SpawnFrame* placed = settings.shape.frame;
            Vu0::Q(soundPos) = Vu0::Add(Vu0::Rotate(placed->rot, Vu0::Q(soundPos)), Vu0::Q(placed->pos));
        }
        TransformPointBetweenFrames(settings.shape.target, NULL, &soundPos, &soundPos);
        SoundParams* sound = self->soundParams;
        StartSoundEffect(sound->soundId, NULL, NULL, &soundPos, sound->farRange, sound->nearRange, sound->baseVolume,
                         sound->pitch, 0.0f, NULL, NULL);
    }
}

// No common ancestor met yet in a nearest search (OBJECT_SEARCH_NEAREST).
#define SEARCH_NO_LEVEL 0x7FFFFFFF
// PlacedObject::mark in PlacedObject::flags.
#define SEARCH_MARK_SHIFT 42
#define SEARCH_MARK_MASK 0xF
#define SEARCH_MARK_BITS ((u64)SEARCH_MARK_MASK << SEARCH_MARK_SHIFT)

// Finds the triggered effects among an object's children. Stores the effect itself when there is one, a new group
// of them when there are several, and null when there is none.
void FindOrGroupTriggeredEffects(TriggeredEffect** out, PlacedObject* owner)
{
    void* found[32];
    s32 foundCount = GatherObjectsOfClass(owner->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_CHILDREN,
                                          CLASS_TRIGGERED_EFFECT, owner, ARRAY_COUNT(found), found);
    switch (foundCount) {
    case 0:
        *out = NULL;
        return;
    case 1:
        *out = (TriggeredEffect*)found[0];
        return;
    }
    TriggeredEffectGroup* group =
        (TriggeredEffectGroup*)CreateObject(CLASS_TRIGGERED_EFFECT_GROUP, owner->world, owner, TRIGGERED_EFFECT_GROUP_ID, -1);
    s32 kept = TRIGGERED_EFFECT_GROUP_CAPACITY;
    if (foundCount < TRIGGERED_EFFECT_GROUP_CAPACITY) {
        kept = foundCount;
    }
    group->count = kept;
    CopyMemory(group->members, found, kept * sizeof(found[0]));
    // Bug: foundCount is not capped, so with more effects than found holds this reads past it.
    for (s32 i = 0; i < foundCount; i++) {
        TriggeredEffect* member = (TriggeredEffect*)found[i];
        if (i < group->count) {
            member->group = group;
        }
        member->desc->removeFromParent(member);
    }
    *out = group;
}

// Spawns the delayed bursts that are due.
void DispatchDelayedEffectBursts(World* self)
{
    ListFrame it;
    BeginListWalk(&it, &self->delayedEffectBursts);
    DelayedEffectBurst* node;
    while ((node = NextInList<DelayedEffectBurst>(&it))) {
        if (!(g_gameClock.time < node->due)) {
            SpawnEffectBurst(node->receiver, &node->body);
            RemoveFromList(&self->delayedEffectBursts, node);
            PushFreeSlot(&self->delayedEffectBurstPool, node);
        }
    }
    EndListWalk(&it);
}

// The crossfade animator's load method.
void LoadCrossfadeAnimator(CrossfadeAnimator* self, const AnimatorParams* src)
{
    LoadMaterialAnimator(self, src);
    self->secondCursor.flags = self->cursor.flags;
    self->secondMaterialKey = src->secondMaterialKey;
    self->passTime = src->crossfadeTime;
    self->waitMin = src->crossfadeWaitMin;
    self->waitMax = src->crossfadeWaitMax;
    self->noWaitChance = src->noWaitChance;
}

// Finds the animator's two materials and starts waiting. When the animator drives the first material and nothing
// drives the second, it drives that one too. It runs over the frames of the longer one.
void BindCrossfadeAnimator(CrossfadeAnimator* self)
{
    BindAnimatorMaterial(self);
    Material* second = FindMaterial(self->secondMaterialKey);
    self->secondCursor.material = second;
    // Bug: the first material may be missing too, and is not tested here.
    if (second && !second->animator && self->cursor.material->animator == self) {
        second->animator = self;
    }
    s32 firstFrames = 0;
    if (self->cursor.material) {
        firstFrames = self->cursor.material->frameCount;
    }
    s32 secondFrames = 0;
    if (self->secondCursor.material) {
        secondFrames = self->secondCursor.material->frameCount;
    }
    self->mode = -1;
    self->frameCount = (secondFrames < firstFrames) ? firstFrames : secondFrames;
    SetCrossfadeMode(self, CROSSFADE_WAITING);
}

// Changes the mode of the crossfade. Waiting puts it at the ratio's share of the frames, for a random time
// or, by chance, none; held puts it at the last frame.
void SetCrossfadeMode(CrossfadeAnimator* self, s32 mode)
{
    if (self->mode == mode) {
        return;
    }
    switch (mode) {
    case CROSSFADE_WAITING: {
        s32 frames = self->frameCount;
        f32 rate = (f32)(frames << 1) * (1.0f - self->ratio) / self->passTime;
        self->framePosition = (f32)(frames - 1) * self->ratio;
        self->rate = rate;
        f32 roll = RandomFloatInRange(0.0f, 1.0f);
        if (roll < self->noWaitChance) {
            self->wait = 0.0f;
        } else {
            self->wait = RandomFloatInRange(self->waitMin, self->waitMax);
        }
        self->mode = mode;
        break;
    }
    case CROSSFADE_HELD: {
        s32 last = self->frameCount - 1;
        if ((s32)self->framePosition != last) {
            self->framePosition = (f32)last;
        }
    }
    // fall through
    case CROSSFADE_FORWARD:
    default:
        self->mode = mode;
        break;
    }
    self->modeChangeTime = g_gameClock.time;
}

// The crossfade animator's step method: waits, runs forward to the last frame and back to the ratio's
// share of the frames, and waits again; at a ratio of 1 or more it is held at the last frame.
void StepCrossfadeAnimator(CrossfadeAnimator* self, f32 dt)
{
    s32 count = self->frameCount;
    if (count < 2) {
        return;
    }
    s32 mode = self->mode;
    switch (mode) {
    case CROSSFADE_WAITING:
        if (self->wait <= g_gameClock.time - self->modeChangeTime) {
            mode = CROSSFADE_FORWARD;
        }
        break;
    case CROSSFADE_FORWARD: {
        f32 step = self->rate * dt;
        f32 ahead = self->framePosition + step;
        self->framePosition = ahead;
        if ((f32)count <= ahead) {
            f32 back = ahead - step;
            self->framePosition = back;
            mode = ((s32)back == count - 1) ? CROSSFADE_HELD : CROSSFADE_BACK;
        }
        break;
    }
    case CROSSFADE_HELD:
        if (self->ratio < 1.0f) {
            mode = CROSSFADE_BACK;
        }
        break;
    case CROSSFADE_BACK: {
        f32 position = self->framePosition - self->rate * dt;
        self->framePosition = position;
        if (position <= (f32)count * self->ratio) {
            mode = CROSSFADE_WAITING;
        }
        break;
    }
    }
    SetCrossfadeMode(self, mode);
    SetCursorFrame(&self->cursor, (s32)self->framePosition);
    SetCursorFrame(&self->secondCursor, (s32)self->framePosition);
}

// Sets the ratio, the share of the frames the crossfade runs back to, and starts again from there.
void SetCrossfadeRatio(CrossfadeAnimator* self, f32 ratio)
{
    self->ratio = ratio;
    if (ratio >= 1.0f) {
        SetCrossfadeMode(self, CROSSFADE_HELD);
    } else {
        self->mode = -1;
        SetCrossfadeMode(self, CROSSFADE_WAITING);
    }
    SetCursorFrame(&self->cursor, (s32)self->framePosition);
    SetCursorFrame(&self->secondCursor, (s32)self->framePosition);
}

// Returns the animator's cursor that shows a material, or null.
MaterialCursor* FindCrossfadeCursor(CrossfadeAnimator* self, const Material* material)
{
    MaterialCursor* cursor = FindAnimatorCursor(self, material);
    if (!cursor) {
        cursor = &self->secondCursor;
        if (material->key != self->secondMaterialKey) {
            cursor = NULL;
        }
    }
    return cursor;
}

// Steps an object's fade. An object that has faded out is taken out of its parent; the fade ends then,
// once the object is fully shown, or when it is no longer in the world.
void StepObjectFade(ObjectFade* self, f32 dt)
{
    if (self->rate != 0.0f && !IsObjectAttached(self->owner)) {
        RemoveObjectFade(self);
        return;
    }
    f32 old = self->level;
    self->level = old + self->rate * dt;
    if (self->level <= 0.0f && old > 0.0f) {
        PlacedObject* owner = self->owner;
        owner->desc->removeFromParent(owner);
        RemoveObjectFade(self);
        return;
    }
    if (self->level >= 1.0f && old < 1.0f) {
        RemoveObjectFade(self);
    }
}

// Starts a fade of an object, which runs on the same clock as the object.
ObjectFade* AddObjectFade(PlacedObject* object)
{
    ObjectFade* fade = (ObjectFade*)PopZeroedFreeSlot(&g_currentWorld->objectFadePool);
    fade->owner = object;
    if (object->frameStepClock != 0) {
        AppendToList(&g_currentWorld->stepClockFades, fade);
    } else {
        AppendToList(&g_currentWorld->gameClockFades, fade);
    }
    return fade;
}

// Ends a fade.
void RemoveObjectFade(ObjectFade* self)
{
    if (self->owner->frameStepClock != 0) {
        RemoveFromList(&g_currentWorld->stepClockFades, self);
    } else {
        RemoveFromList(&g_currentWorld->gameClockFades, self);
    }
    self->owner->objectFade = NULL;
    PushFreeSlot(&g_currentWorld->objectFadePool, self);
}

// The deferred draw of a screen flash: fills the screen with the request's color.
void DrawScreenFill(DeferredRequest* request)
{
    ScreenFillPacket packet;
    packet.color = request->color;
    BuildScreenClearPacket(packet.buf, &packet.color, 0);
    VifWriter* writer = &g_vifPacketWriter;
    BeginDmaTag(writer);
    WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, &packet, 0);
    CloseDmaTag(writer);
}

// Steps a screen flash: from its start color to its hold color, held, then on to its end color, where it
// ends. It stands still outside play and while the Binocucom is up.
void UpdateScreenFlash(ScreenFlash* self)
{
    if (g_elementStack.state != ELEMENT_STACK_PLAY) {
        return;
    }
    s32 binocucomState = g_binocucomScreen.state;
    if (binocucomState == BINOCUCOM_STATE_LOOK) {
        return;
    }
    if (binocucomState == BINOCUCOM_STATE_CONVERSATION) {
        return;
    }
    AlignedRgba blended;
    Rgba from;
    Rgba to;
    f32 elapsed = g_gameClock.time - self->startTime;
    f32 span;
    if (elapsed < self->fadeInTime) {
        from = self->startColor;
        to = self->holdColor;
        span = self->fadeInTime;
    } else {
        elapsed -= self->fadeInTime;
        if (elapsed < self->holdTime) {
            from = self->holdColor;
            to = self->holdColor;
            span = self->holdTime;
        } else {
            elapsed -= self->holdTime;
            if (!(elapsed < self->fadeOutTime)) {
                self->running = 0;
                RemoveFromList(&g_currentWorld->runningScreenFlashes, self);
                return;
            }
            from = self->holdColor;
            to = self->endColor;
            span = self->fadeOutTime;
        }
    }
    f32 blend = elapsed / span;
    for (s32 i = 0; i < 4; i++) {
        blended.channel[i] = (s32)((1.0f - blend) * from.channel[i] + blend * to.channel[i]);
    }
    DeferredRequest request;
    request.depth = -1.0f;
    request.callback = DrawScreenFill;
    request.color = blended;
    switch (self->mode) {
    case SCREEN_FLASH_BACKGROUND:
        request.group = DRAW_GROUP_BACKGROUND;
        break;
    case SCREEN_FLASH_OVERLAY:
        request.group = DRAW_GROUP_OVERLAY;
        break;
    }
    QueueDeferredRequest(&request);
}

// Starts a screen flash that is not running.
void StartScreenFlash(ScreenFlash* self)
{
    if (self->running == 0) {
        self->startTime = g_gameClock.time;
        self->running = 1;
        AppendToList(&g_currentWorld->runningScreenFlashes, self);
    }
}

// Returns the list of the world's hash table that holds the objects of an id, among others.
ObjectList* GetObjectHashList(World* world, s32 id)
{
    return &world->hashLists[(id * 611957) & (ARRAY_COUNT(world->hashLists) - 1)];
}

// Adds an object to those found, except an unattached one when takeUnattached is 0. count goes on past max, but only max
// objects are stored.
static inline void AddFoundObject(PlacedObject* object, s32 takeUnattached, s32 max, s32* count, PlacedObject** found)
{
    if (takeUnattached == 0 && !IsObjectAttached(object)) {
        return;
    }
    if (*count < max) {
        found[*count] = object;
    }
    (*count)++;
}

// Adds an object to those found if it is in the scope a search asks for. While a search runs, root's
// ancestors are numbered in PlacedObject::mark (1 for root itself), so the first mark met going up from
// the object is that of their nearest common ancestor. fromGroup is set for an object found through its
// group's id, which may then pass its own group record.
void CollectObjectInSearchScope(PlacedObject* self, s32 scope, s32 takeUnattached, s32 fromGroup, PlacedObject* root, s32 max,
                                s32* count, PlacedObject** found, s32* nearestLevel)
{
    PlacedObject* up;
    switch (scope) {
    case OBJECT_SEARCH_CHILDREN:
        if (self->groupRecord && fromGroup == 0) {
            return;
        }
        if (self->parent == root) {
            break;
        }
        return;
    case OBJECT_SEARCH_DESCENDANTS:
        if (self->groupRecord && fromGroup == 0) {
            return;
        }
        for (up = self->parent; up; up = up->parent) {
            switch (up->mark) {
            case 0:
                if (up->groupRecord) {
                    return;
                }
                break;
            case 1:
                AddFoundObject(self, takeUnattached, max, count, found);
                return;
            default:
                return;
            }
        }
        return;
    case OBJECT_SEARCH_ANCESTORS:
        if (self->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            if (self->flags & SEARCH_MARK_BITS) {
                break;
            }
        }
        return;
    // Those whose common ancestor with root is nearest to root; an object without one counts only while no other
    // has been found. The only group record passed on the way is that of root's own group.
    case OBJECT_SEARCH_NEAREST: {
        PlacedObject* stop = NULL;
        up = self;
        if ((self->desc->flags & CLASS_FLAG_PLACED_OBJECT) == 0) {
            up = self->parent;
        }
        while (up) {
            u64 upFlags = up->flags;
            if (upFlags & SEARCH_MARK_BITS) {
                s32 level = (s32)(up->flags >> SEARCH_MARK_SHIFT) & SEARCH_MARK_MASK;
                u32 best = *nearestLevel;
                if (best >= level) {
                    if (level < best) {
                        *nearestLevel = level;
                        *count = 0;
                        *found = NULL;
                    }
                    AddFoundObject(self, takeUnattached, max, count, found);
                    return;
                }
            }
            if (up == stop) {
                return;
            }
            if (up->groupRecord && (up != self || fromGroup == 0)) {
                // The group must be the one nearest root; the walk then stops at its parent.
                s32 rootGroupId = -1;
                if (root) {
                    for (PlacedObject* chain = root; chain; chain = chain->parent) {
                        if (chain->groupRecord) {
                            rootGroupId = chain->groupRecord->groupId;
                            break;
                        }
                    }
                }
                if (up->groupRecord->groupId != rootGroupId) {
                    return;
                }
                stop = up->parent;
            }
            up = up->parent;
        }
        if (*nearestLevel != SEARCH_NO_LEVEL) {
            return;
        }
        break;
    }
    case OBJECT_SEARCH_WORLD:
        break;
    default:
        return;
    }
    AddFoundObject(self, takeUnattached, max, count, found);
}

// Collects the objects of an id, or the members of a group of that id, that are in a scope around root
// (ObjectSearchFlags). Returns how many there are, at most max unless the true count is asked for.
// Without a root the whole world is searched.
s32 GatherObjectsWithId(World* host, s32 flags, s32 id, BaseObject* root, s32 max, void* found)
{
    ScopeMarker marker;
    GetObjectHashList(host, id);
    if (id == OBJECT_ID_NONE) {
        return 0;
    }
    s32 scope = flags & OBJECT_SEARCH_SCOPE_MASK;
    s32 nearestLevel;
    PlacedObject* chainStart;
    PlacedObject* chain;
    switch (scope) {
    case OBJECT_SEARCH_DESCENDANTS:
    case OBJECT_SEARCH_ANCESTORS:
    case OBJECT_SEARCH_NEAREST: {
        chainStart = (PlacedObject*)root;
        if (chainStart && !(chainStart->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            chainStart = chainStart->parent;
        }
        chain = chainStart;
        s32 depth = 0;
        while (chain) {
            depth++;
            chain->mark = depth;
            chain = chain->parent;
        }
        nearestLevel = SEARCH_NO_LEVEL;
        if (!root) {
            if (scope == OBJECT_SEARCH_ANCESTORS) {
                return 0;
            }
            scope = OBJECT_SEARCH_WORLD;
        }
        break;
    }
    default:
        chainStart = NULL;
        break;
    }
    s32 count = 0;
    for (BaseObject* obj = (BaseObject*)GetObjectHashList(host, id)->head; obj; obj = obj->nextHashed) {
        if (obj->id != id) {
            continue;
        }
        if (obj->desc->flags & CLASS_FLAG_OBJECT_GROUP) {
            for (ObjectGroupMember* link = (ObjectGroupMember*)((ObjectGroup*)obj)->members.head; link; link = link->next) {
                CollectObjectInSearchScope(link->object, scope, flags & OBJECT_SEARCH_UNATTACHED, 1, (PlacedObject*)root,
                                           max, &count, (PlacedObject**)found, &nearestLevel);
            }
        } else if (!obj->groupRecord || obj->groupRecord->groupId != obj->id) {
            CollectObjectInSearchScope((PlacedObject*)obj, scope, flags & OBJECT_SEARCH_UNATTACHED, 0, (PlacedObject*)root,
                                       max, &count, (PlacedObject**)found, &nearestLevel);
        }
    }
    for (chain = chainStart; chain; chain = chain->parent) {
        chain->mark = 0;
    }
    if (!(flags & OBJECT_SEARCH_TRUE_COUNT) && max < count) {
        count = max;
    }
    return count;
}

// Returns the first object of an id in a scope around root, or null.
BaseObject* FindFirstObjectById(World* self, s32 flags, s32 id, BaseObject* root)
{
    BaseObject* out = NULL;
    GatherObjectsWithId(self, flags | OBJECT_SEARCH_TRUE_COUNT, id, root, 1, &out);
    return out;
}

// Returns the object of an id nearest to root in the tree, or null.
BaseObject* FindNearestObjectById(World* self, s32 id, BaseObject* root)
{
    BaseObject* out = NULL;
    GatherObjectsWithId(self, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_NEAREST, id, root, 1, &out);
    return out;
}

// Returns the first object of an id among root's descendants, or null.
BaseObject* FindDescendantById(World* self, s32 id, BaseObject* root)
{
    BaseObject* out = NULL;
    GatherObjectsWithId(self, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS, id, root, 1, &out);
    return out;
}

// Whether the class at an index of the class table is the class of an id or one derived from it.
s32 IsClassOfKind(s32 index, s32 classId)
{
    const ClassHead* node = g_classDescriptorTable[index];
    while (node) {
        if (node->id != classId) {
            node = node->parent;
        } else {
            return 1;
        }
    }
    return 0;
}

// Collects the objects of a class and those derived from it that are in a scope around root
// (ObjectSearchFlags). Returns how many there are, at most max unless the true count is asked for.
s32 GatherObjectsOfClass(World* world, u32 flags, s32 classId, BaseObject* rootObject, s32 max, void* foundObjects)
{
    PlacedObject* root = (PlacedObject*)rootObject;
    PlacedObject** found = (PlacedObject**)foundObjects;

    if (classId == -1) {
        return 0;
    }
    if (!root && (flags & (OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_NEAREST)) == 0) {
        return 0;
    }
    s32 scope = flags & OBJECT_SEARCH_SCOPE_MASK;
    s32 count = 0;
    PlacedObject* obj;
    if (scope == OBJECT_SEARCH_ANCESTORS) {
        // Bug: obj, which should start at root, is not set.
        if (!(obj->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            obj = obj->parent;
        }
        for (; obj; obj = obj->parent) {
            if (IsObjectOfKind(obj, classId) && ((flags & OBJECT_SEARCH_UNATTACHED) || IsObjectAttached(obj))) {
                if (count < max) {
                    found[count] = obj;
                }
                count++;
            }
        }
    } else if (scope == OBJECT_SEARCH_CHILDREN && !(flags & OBJECT_SEARCH_UNATTACHED)) {
        if (!(root->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
            return 0;
        }
        for (obj = (PlacedObject*)root->children.head; obj; obj = (PlacedObject*)obj->next) {
            if (!IsObjectOfKind(obj, classId)) {
                continue;
            }
            if (count < max) {
                found[count] = obj;
            }
            count++;
        }
    } else {
        s32 nearestLevel;
        PlacedObject* chainStart;
        PlacedObject* chain;
        switch (scope) {
        case OBJECT_SEARCH_DESCENDANTS:
        case OBJECT_SEARCH_ANCESTORS:
        case OBJECT_SEARCH_NEAREST:
            chainStart = root;
            if (chainStart && !(chainStart->desc->flags & CLASS_FLAG_PLACED_OBJECT)) {
                chainStart = chainStart->parent;
            }
            chain = chainStart;
            s32 depth;
            depth = 0;
            while (chain) {
                depth++;
                chain->mark = depth;
                chain = chain->parent;
            }
            nearestLevel = SEARCH_NO_LEVEL;
            break;
        default:
            chainStart = NULL;
            break;
        }
        // Bug: this takes the derived classes to follow the class in the table, but LevelExit, a PlacedObject, comes
        // after classes that are none, so a search for PlacedObject misses it.
        for (u32 classIndex = classId; classIndex < ARRAY_COUNT(world->objectsByClass)
            && IsClassOfKind(classIndex, classId); classIndex++) {
            for (obj = (PlacedObject*)world->objectsByClass[classIndex]; obj; obj = (PlacedObject*)obj->nextOfClass) {
                CollectObjectInSearchScope(obj, scope, flags & OBJECT_SEARCH_UNATTACHED, 0, root, max, &count, found,
                                           &nearestLevel);
            }
        }
        for (chain = chainStart; chain; chain = chain->parent) {
            chain->mark = 0;
        }
    }
    if (!(flags & OBJECT_SEARCH_TRUE_COUNT) && max < count) {
        count = max;
    }
    return count;
}

// Returns the first object of a class in a scope around root, or null.
PlacedObject* FindFirstObjectOfClass(World* self, s32 flags, s32 classId, BaseObject* root)
{
    PlacedObject* out = NULL;
    GatherObjectsOfClass(self, flags | OBJECT_SEARCH_TRUE_COUNT, classId, root, 1, &out);
    return out;
}

// Returns the lowest object in the tree that both are, or are under, or null.
PlacedObject* FindCommonAncestor(PlacedObject* object, PlacedObject* other)
{
    for (PlacedObject* mine = object; mine; mine = mine->parent) {
        for (PlacedObject* theirs = other; theirs; theirs = theirs->parent) {
            if (mine == theirs) {
                return mine;
            }
        }
    }
    return NULL;
}

// Initializer of the flashlight beam: full size, growing or shrinking by 1 a second.
void InitFlashlightBeam(FlashlightBeam* self)
{
    InitPlacedObject(self);
    RampProfileHead* ramp = &self->scaleRamp;
    self->targetScale = 1.0f;
    self->currentScale = 1.0f;
    ramp->maxSpeed = 1.0f;
    ramp->endSpeed = 0.2f;
    ramp->rampTime = 0.1f;
}

// The flashlight beam's load method, which reads the volume the beam lights.
void LoadFlashlightBeam(FlashlightBeam* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadVolumeTree(stream, &self->planeCount, &self->planes, &self->nodeCount, &self->nodes);
}

// The flashlight beam's update method: eases its scale toward the target.
void UpdateFlashlightBeam(FlashlightBeam* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    self->currentScale = ApproachValueWithRamp(self->currentScale, self->targetScale, g_gameClock.dt, &self->scaleRamp, NULL);
}

// The flashlight beam's draw method: draws it at its scale.
void DrawFlashlightBeam(FlashlightBeam* self, Camera* camera, FadedTransform* transform)
{
    Mat4A scale;
    BuildUniformScaleAboutPoint(NULL, &scale, self->currentScale);
    FadedTransform scaled;
    BuildPlacedObjectTransform(self, transform, &scaled);
    Mat4A product = MultiplyMatrices(scaled.matrix, scale);
    scaled.matrix = product;
    DrawPlacedObject(self, camera, &scaled);
}

// Whether a point of the world is in the beam.
s32 IsPointInFlashlightBeam(FlashlightBeam* self, const Vec4* point)
{
    Vec4 localPoint;
    if (self->currentScale < 0.0001f) {
        return 0;
    }
    TransformPointBetweenFrames(NULL, self, point, &localPoint);
    Vec4 inverseScale;
    Vu0::Q(inverseScale) = Vu0::FromFloat(1.0f / self->currentScale);
    Vu0::Q(localPoint) = Vu0::MulX(Vu0::Q(localPoint), Vu0::Q(inverseScale));
    return IsPointInsideFaceTree(self->nodes, &localPoint);
}

SpawnOutput g_defaultSpawnOutput = {
    SPAWN_EFFECT_MODE_PARTICLES, { 0 },
    {
        0, 45, { 0 },
        { 25.0f, 0.0f, 0.0f }, { 0 }, { { 0.0f, 0.0f, 0.0f } }, { 0.0f, 1.0f, 0.0f }, { 0 },
        1, 0.0f, 0, 0,
        NULL, 0, -1, NULL,
        0, 1.0f, 0, { 0.0f, 0.0f }, 0, { 0 },
    },
    {
        -1, -1, { 0 },
        { 1.0f, 0.0f, 0.0f }, { 1.0f, 1.0f }, NULL, NULL, NULL, 0, 0.0f, { 0 },
    },
};
LiquidSplashSounds g_liquidSplashSounds = {
    { SOUND_EFFECT_SPLASH_1, SOUND_EFFECT_SPLASH_2, SOUND_EFFECT_SPLASH_3, SOUND_EFFECT_SPLASH_4 },
    { 0, 46, { 0 }, { 30.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f },
      1, 0.0f, 0, 0, NULL, 0, -1, NULL, 0, 1.0f, 0, { 0.0f, 0.0f }, 0, { 0 } },
    { 0 },
    { 0, 50, { 0 }, { 20.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f },
      1, 0.0f, 0, 0, NULL, 0, -1, NULL, 0, 1.0f, 0, { 0.0f, 0.0f }, 0, { 0 } },
};
ValueRange g_burstSpeedScaleRange = { 0.5f, 2.0f };
