// SPDX-License-Identifier: CC0-1.0
// The effect spawner, and the spawning of effects and particles from settings (effect_spawner.h), which the triggered
// effects share (triggered_effect.cpp): where spawns start, how they move, and what goes in which system. Also the
// splashes, ripples and smoke puffs other objects ask for.
#include "common.h"
#include "class_id.h"
#include "constant_vectors.h"
#include "oscillator.h"
#include "effect_spawner.h"
#include "liquid_volume.h"
#include "controllable.h"
#include "vu0.h"
#include "effect_system.h"
#include "effect.h"
#include "shapes.h"
#include "list_iter.h"
#include "particle_chunk.h"
#include "particle_system.h"
#include "triggered_effect.h"
#include "world.h"
#include "camera.h"
#include "base_object.h"
#include "object_finder.h"
#include "playing_sound.h"
#include "functions/effect.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "path_curve_object.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/object_loading.h"
#include "functions/sound_system.h"
#include "functions/particle_system.h"
#include "functions/world.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/object_list.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/camera.h"
#include "functions/effect_spawner.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "object_message.h"
#include "math_constants.h"
#include "velocity_step.h"
#include "libm.h"
#include "scalar_math.h"
#include "sound_effect_id.h"

// The points of one spawn (GenerateSpawnPoints), one entry a spawn in each array.
struct SpawnPoints {
    Vec4* positions;
    Vec4* velocities;
    f32* starts;            // the game time each appears
    f32* ends;              // and ends
    s32 inWorld;            // set, the points are brought from the target's frame to the world
};

// The rings around their direction the velocities of a spawn are spread over (InitSpawnRing).
struct SpawnRing {
    s32 count;              // the slots of one ring
    f32 ringStep;           // the angle from one ring to the next, across the span
    f32 slotAngle;          // the angle from one slot to the next, round the ring
    f32 firstRing;          // the first ring's angle, half a step into the span
    f32 startAngle;         // the random angle of each ring's first slot
};

// The splashes of a body moving through a liquid (SpawnLiquidSplashes). largeDrops and smallDrops are not used: the drops
// it makes are effects, with settings of their own.
struct LiquidSplashes {
    s32 soundIds[4];        // the splash sounds, of which one is picked at random
    SpawnParticleParams largeDrops __attribute__((packed));
    u8 reserved1[16];
    SpawnParticleParams smallDrops __attribute__((packed));
    u8 reserved2[8];
};
typedef char check_LiquidSplashes[sizeof(LiquidSplashes) == 0x128 ? 1 : -1];

extern SpawnOutput g_defaultSpawnOutput;
extern LiquidSplashes g_liquidSplashes;

// The systems of a spawn that keeps none.
struct ClearedSpawnSystems : SpawnSystems {
    ClearedSpawnSystems() { FillMemory(this, 0, sizeof(*this)); }
};

// A random value in a range.
static inline f32 RandomInRange(const ParticleRange& r)
{
    return RandomFloatInRange(r.lo, r.hi);
}

// Default settings: a point shape at the origin with the x direction, particles that fly off at 750
// units a second in rings of 200, fall and slow down, and fade out over 1 s.
void InitSpawnSettings(SpawnSettings* self)
{
    static SpawnShape shape = {
        SPAWN_SHAPE_POINT, { g_zeroVector }, SPAWN_DIRECTION_FIXED, UnitXVector(), { 0.0f, 0.0f }, NULL, NULL,
        ANCHOR_MOTION_AT_ANCHOR, g_zeroVector
    };
    static SpawnMotion motion = {
        { 750.0f, 750.0f }, 1.0f, { 0.0f, 0.0f, -1500.0f }, -1.0f, 0.0f, UnitZVector(), 0,
        { 0.0f, 0.0f }, 200, 1.0f, 1.0f, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 1.0f, 0.0f, -1.0f }
    };
    FillMemory(self, 0, sizeof(*self));
    self->uses = 1;
    self->shape = shape;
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
    s32 cap = MinInt(count, PARTICLE_COLOR_CAPACITY);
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
        if (curve->vt->read) {
            curve->vt->read(curve, stream);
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

// Returns the object nearest to the spawner in the tree that has an id.
static inline BaseObject* FindEffectSpawnerLink(EffectSpawner* self, s32 id)
{
    return FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, id, self);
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
            BaseObject* target = FindEffectSpawnerLink(self, self->targetId);
            own->shape.target = (PlacedObject*)target;
            if (target) {
                AppendQueuedCall(self->world, (QueuedCallFn)ReparentEffectSpawnerToTarget, self, 0, 0);
            }
        }
        if (self->shownObjectId != OBJECT_ID_NONE) {
            own->output.effects.shownObject = FindEffectSpawnerLink(self, self->shownObjectId);
        }
        if (self->hitMarkId != OBJECT_ID_NONE) {
            own->output.effects.hitMarkObject = FindEffectSpawnerLink(self, self->hitMarkId);
        }
        if (self->colliderId != OBJECT_ID_NONE) {
            BaseObject* collider = FindEffectSpawnerLink(self, self->colliderId);
            if (IsObjectOfKind(collider, CLASS_COLLIDER)) {
                own->output.effects.collider = (Collider*)collider;
            }
        }
        if (self->pathCurveId != OBJECT_ID_NONE) {
            PathCurveObject* object = (PathCurveObject*)FindEffectSpawnerLink(self, self->pathCurveId);
            own->shape.curve = object->curve;
            own->shape.target = object->parent;
        }
    }
    ResolveSpawnSettingsLinks(self->settings, self);
}

// Picks a mode for a spawner that was not given one: bursts if something is to end them, else a count to keep up or a steady
// rate.
static inline void ChooseEffectSpawnerMode(EffectSpawner* self)
{
    if (self->mode == SPAWNER_UNSET) {
        if (self->chance != 0.0f || self->triggered != 0) {
            self->mode = SPAWNER_BURST_RATE;
        } else if (self->targetCount != 0.0f) {
            self->mode = SPAWNER_KEEP_COUNT;
        } else {
            self->mode = SPAWNER_STEADY;
        }
    }
}

// A random rate for a spawner whose rateRange is in spawns a frame, at 60 a second.
static inline f32 PickBurstRate(EffectSpawner* self)
{
    return RandomInRange(self->rateRange) * 60.0f;
}

// Stops a triggered spawner until it is resumed. Any other is held for a while, by chance. Done at the start and after each
// burst.
static inline void PauseEffectSpawner(EffectSpawner* self)
{
    if (self->triggered != 0) {
        StopEffectSpawner(self);
    } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
        HoldEffectSpawnerFor(self, RandomInRange(self->holdTime));
    }
}

// Works out what a box spawner takes from its box. With a target: the margin its particles are wrapped into, half the box's
// longest side. With scaleByVolume: the scale of its count by the volume in cubic meters, or of its rate by the area of the
// yz side in square meters.
static inline void MeasureEffectSpawnerBox(EffectSpawner* self)
{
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
}

// Adds the spawner to the instances of the shared spawner of its shared id. The first to start makes that one, as a copy of
// itself.
static inline void JoinSharedEffectSpawner(EffectSpawner* self)
{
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

// The effect spawner's start method.
void StartEffectSpawner(EffectSpawner* self)
{
    StartPlacedObject(self);
    if (self->settings->output.effects.kind != -1) {
        self->settings->output.effectMode = SPAWN_EFFECT_MODE_EFFECTS;
    }
    ChooseEffectSpawnerMode(self);
    switch (self->mode) {
    case SPAWNER_BURST:
        self->nextRateTime = TIME_NEVER;
        self->rate = RandomInRange(self->rateRange);
        PauseEffectSpawner(self);
        break;
    case SPAWNER_BURST_RATE:
        self->nextRateTime = TIME_NEVER;
        self->rate = PickBurstRate(self);
        PauseEffectSpawner(self);
        break;
    case SPAWNER_STEADY:
    case SPAWNER_KEEP_COUNT:
        self->nextRateTime = 1.0f;
        self->rateInterval = 1.0f;
        self->rate = RandomInRange(self->rateRange);
        break;
    }
    self->rateScale = 1.0f;
    MeasureEffectSpawnerBox(self);
    if (self->sharedId != OBJECT_ID_NONE) {
        JoinSharedEffectSpawner(self);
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
        self->changed = 1;
        self->settings = UnshareSpawnSettings(self->settings);
    }
    return self->settings;
}

// Returns the spawner itself as a property's target, marked as changed if it is about to be.
EffectSpawner* MarkEffectSpawnerChanged(EffectSpawner* self, s32 forWrite)
{
    if (forWrite == 1) {
        self->changed = 1;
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

// Keeps a spawner's particles in the box around its target, or without one around the world's origin: one that
// leaves on one side comes back in on the other.
void WrapSpawnerParticlesIntoBox(EffectSpawner* self)
{
    if (!(self->wrapMargin > 1e-4f)) {
        return;
    }
    Vec4 size;
    Vec4 lo;
    Vec4 hi;
    u128 margin = Vu0::Splat(self->wrapMargin);
    SpawnSettings* settings = self->settings;
    u128 corner = margin;
    Vu0::Q(size) = margin; // written again below
    if (settings->shape.target) {
        Vu0::Q(lo) = Vu0::Sub(Vu0::Q(settings->shape.target->worldPos), margin);
        Vu0::Q(hi) = Vu0::Add(Vu0::Q(settings->shape.target->worldPos), margin);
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
    Vec4 shift;
    ListFrame frame;
    for (ParticleChunk* chunk = (ParticleChunk*)particles->chunks.head; chunk; chunk = chunk->next) {
        ParticleBank* bank = &chunk->banks[chunk->bank];
        for (s32 i = 0; i < chunk->count; i++) {
            Vec4* point = &bank->pos[i];
            if (point->x < lo.x || hi.x < point->x) {
                shift.x = lo.x + WrapModulo(point->x - lo.x, size.x) - point->x;
                point->x += shift.x;
            }
            if (point->y < lo.y || hi.y < point->y) {
                shift.y = lo.y + WrapModulo(point->y - lo.y, size.y) - point->y;
                point->y += shift.y;
            }
            if (point->z < lo.z || hi.z < point->z) {
                shift.z = lo.z + WrapModulo(point->z - lo.z, size.z) - point->z;
                point->z += shift.z;
            }
        }
    }
}

// Whether an object is farther from the camera than its fade distance.
static inline bool IsBeyondCameraRange(PlacedObject* obj)
{
    Camera* cam = g_camera;
    f32 range = obj->outerFadeDistance * cam->zoomedDistanceScale;
    return range * range < Vu0::DistanceSquared(obj->worldPos, cam->position);
}

// Whether an object is within its fade distance of the camera.
static inline bool IsInCameraRange(PlacedObject* obj)
{
    Camera* cam = g_camera;
    f32 range = obj->outerFadeDistance * cam->zoomedDistanceScale;
    return range * range > Vu0::DistanceSquared(obj->worldPos, cam->position);
}

// Limits n spawns to the ones the spawner has left and takes them off.
static inline void TakeFromRemaining(EffectSpawner* self, s32& n)
{
    if (self->remaining >= 0) {
        n = MinInt(n, self->remaining);
        self->remaining -= n;
    }
}

// Counts the live particles of the spawner, or the effects in its effect system: all there are when that is the
// world's shared one.
static inline s32 CountLiveSpawns(EffectSpawner* self)
{
    s32 count;
    if (self->settings->output.effectMode == SPAWN_EFFECT_MODE_PARTICLES) {
        count = self->particleSystem ? self->particleSystem->particleCount : 0;
    } else {
        count = self->effectSystem ? CountListItems(&self->effectSystem->effects) : 0;
    }
    return count;
}

// Spawns count things in the systems the spawner keeps, at the spawner itself if no target is named.
// Bug: the curve of a path curve object is then placed at the spawner too, though its points are in the frame of the
// object's parent.
static inline void SpawnFromEffectSpawner(EffectSpawner* self, s32 count)
{
    ClearedSpawnSystems systems;
    systems.particleSystem = &self->particleSystem;
    systems.effectSystem = &self->effectSystem;
    systems.listener = self;
    PlacedObject* prev = self->settings->shape.target;
    if (self->targetId == OBJECT_ID_NONE) {
        self->settings->shape.target = self;
    }
    SpawnFromSettings(count, self->settings, &systems);
    self->settings->shape.target = prev;
}

// The effect spawner's update method: spawns by its mode what is due this frame. A spawner with a parent
// spawns only while it is within range of the camera, and a shared one while an instance is; one with a
// shared id leaves it to the shared spawner.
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
    case SPAWNER_BURST_RATE:
        self->spawnRemainder += self->rate * self->rateScale * dt;
        n = (s32)self->spawnRemainder;
        self->spawnRemainder -= (f32)n;
        // Bug: a burst of a single spawn does not count, so the spawner goes on without a hold or a stop.
        if ((f32)n > 1.0f) {
            TakeFromRemaining(self, n);
            if (self->triggered != 0) {
                StopEffectSpawner(self);
                self->rate = PickBurstRate(self);
            } else if (RandomFloatInRange(0.0f, 1.0f) <= self->chance) {
                HoldEffectSpawnerFor(self, RandomInRange(self->holdTime));
                self->rate = PickBurstRate(self);
            }
        }
        break;
    case SPAWNER_BURST:
        n = (s32)self->rate;
        TakeFromRemaining(self, n);
        PauseEffectSpawner(self);
        self->rate = RandomInRange(self->rateRange);
        break;
    case SPAWNER_STEADY:
        self->spawnRemainder += self->rate * self->rateScale * dt;
        n = (s32)self->spawnRemainder;
        self->spawnRemainder -= (f32)n;
        if (n != 0) {
            TakeFromRemaining(self, n);
        }
        break;
    case SPAWNER_KEEP_COUNT: {
        s32 wanted = (s32)(self->targetCount * self->rateScale);
        n = MaxInt(0, wanted - CountLiveSpawns(self));
        break;
    }
    }
    if (n != 0) {
        SpawnFromEffectSpawner(self, n);
    }
    if (self->nextRateTime <= g_gameClock.time) {
        self->rate = RandomInRange(self->rateRange);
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
    while (ancestor && ancestor->areaCullMode != PLACED_AREA_CULL_WHOLE) {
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
        rate = PickBurstRate(self);
    } else {
        rate = RandomInRange(self->rateRange);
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
            // Bug: the spawner is not passed. The call stops it all the same.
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

// Plays a splash sound, from a tenth of full volume to full by the strength, or turns the one that plays to that volume.
static inline void PlaySplashSound(Controllable* controllable, f32 strength)
{
    f32 volume = strength * 0.9f + 0.1f;
    PlayingSound* sound = controllable->splashSound;
    if (sound) {
        sound->baseVolume = volume;
    } else {
        StartSoundEffect(g_liquidSplashes.soundIds[RandomIntInRange(0, ARRAY_COUNT(g_liquidSplashes.soundIds) - 1)],
                         &controllable->splashSound, controllable, NULL, 10.0f, 1.0f, volume,
                         0.0f, 0.0f, NULL, NULL);
    }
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
    f32 speed = Vu0::Distance(*flowVelocity, ((PlacedObject*)self)->velocity);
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
        if (controllable && liquid->splashSoundEnabled != 0) {
            PlaySplashSound(controllable, strength);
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
            SpawnEffectParams effects = { EFFECT_KIND_DROPLET, -1, { 1.0f, 0.0f, 0.0f }, { 8.0f, 12.0f }, NULL, NULL,
                                          liquid };
            SpawnMotion motion = {
                { speed * 0.5f, speed * 0.75f }, 1.0f, self->world->gravity, 0.0f, 0.0f,
                UnitZVector(), 0, { DEGREES_TO_RADIANS(22.5f), DEGREES_TO_RADIANS(60.0f) }, 0, 1.0f, 5.0f,
                { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 1.0f, 0.0f, -1.0f }
            };
            Vec4 pos = *contactPoint;
            pos.z += 30.0f;
            SpawnEffectsAt(&pos, &UnitZVector(), RandomIntInRange(4, 6), &effects, &motion, NULL, NULL);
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
        message.point = *point;
        message.percent = percent;
        message.scale = 0.0f;
        obj->desc->receiveMessage(obj, &message);
    }
}

// A random value from lo to hi.
static inline f32 RandomInRange(const f32& lo, const f32& hi)
{
    return RandomFloatInRange(lo, hi);
}

// Points a frame's third row along a segment, from its first object to its second, and returns the frame.
static inline Mat3* AimFrameAlongSegment(SpawnSegment* seg, Mat3* frame)
{
    Vu0::Set(frame->r[2], Vu0::NormalizeOr(Vu0::Sub(Vu0::Vec::Of(seg->objects[1]->worldPos),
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

// Picks a triangle of a mesh by area, areaLeft being a random share of the whole.
static inline SpawnTriangle* PickSpawnTriangle(SpawnMesh* mesh, f32 areaLeft)
{
    SpawnTriangle* tri;
    for (s32 i = 0; i < mesh->triangleCount; i++) {
        tri = &mesh->triangles[i];
        areaLeft -= tri->area;
        if (areaLeft <= 0.0f) {
            break;
        }
    }
    return tri;
}

// Gets the vertices or the normals at a triangle's corners.
static inline void GetTriangleCorners(const Vec4* vectors, SpawnTriangle* tri, Vec4* out)
{
    out[0] = vectors[tri->corner[0]];
    out[1] = vectors[tri->corner[1]];
    out[2] = vectors[tri->corner[2]];
}

// The weighted sum of the vectors at a triangle's corners.
static inline Vu0::Vec BlendCorners(const Vec4* corner, f32 w0, f32 w1, f32 w2)
{
    return Vu0::MulXSum3(Vu0::Vec::Of(corner[0]), Vu0::Vec::Scalar(w0), Vu0::Vec::Of(corner[1]), Vu0::Vec::Scalar(w1),
                         Vu0::Vec::Of(corner[2]), Vu0::Vec::Scalar(w2));
}

// Chooses the direction (axis) of a spawn that starts at pos, where it does not depend on the shape.
static inline void ChooseDirection(SpawnShape* shape, Vec4* pos, Vec4* axis)
{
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
        ComputePolarOffset(&offset, RandomInRange(-PI, PI), Lerp(fraction, seg->radiusStart, seg->radiusEnd),
                           roots[0]);
        TransformPointBetweenFrames(NULL, shape->target, OffsetFromSegment(seg, frame, offset, &at), pos);
        switch (shape->directionMode) {
        case SPAWN_DIRECTION_ALONG_SHAPE:
            TransformDirectionBetweenFrames(NULL, shape->target, direction, axis);
            return;
        case SPAWN_DIRECTION_ACROSS_SHAPE: {
            Vu0::Set(side, Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(frame.r[2]), Vu0::Vec::Of(shape->direction)),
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
        SpawnTriangle* tri = PickSpawnTriangle(mesh, areaLeft);
        Vec4 corner[3];
        GetTriangleCorners(mesh->vertices, tri, corner);
        f32 w0 = RandomInRange(0.0f, 1.0f);
        f32 w1 = RandomInRange(0.0f, 1.0f - w0);
        f32 w2 = 1.0f - w0 - w1;
        Vu0::Set(*pos, BlendCorners(corner, w0, w1, w2).q);
        if (shape->directionMode == SPAWN_DIRECTION_MESH_NORMAL) {
            Vec4 normal[3];
            GetTriangleCorners(mesh->normals, tri, normal);
            Vu0::Set(*axis, BlendCorners(normal, w0, w1, w2).q);
            return;
        }
        break;
    }
    }
    ChooseDirection(shape, pos, axis);
}

// Chooses where spawn number index of count starts and its unit direction (axis), in the target's frame. The spawns
// are spread evenly along a curve or along segments, and are at random places of a box or a mesh.
void ChooseSpawnPosition(SpawnShape* shape, s32 index, s32 count, Vec4* pos, Vec4* axis)
{
    ChoosePointAndDirection(shape, index, count, pos, axis);
    Vu0::Vec unit = Vu0::NormalizeOr(Vu0::Vec::Of(*axis), Vu0::Vec::Of(g_unitXVector));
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
        out->count = MinInt(ringSize, spawnCount);
    } else {
        out->count = spawnCount;
    }
    s32 last = spawnCount - 1;
    s32 rings = (last + out->count) / out->count;
    f32 spanAngle = WrapAngle(span->hi - span->lo);
    out->slotAngle = TWO_PI / (f32)out->count;
    out->ringStep = spanAngle / (f32)rings;
    out->firstRing = span->lo + out->ringStep * 0.5f;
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
    ComputeDirectionFromAngles(&localVelocity, around, across, RandomInRange(*speed));
    localVelocity.z *= flatten;
    Mat3 basis;
    basis.r[2] = *axis;
    BuildPerpendicularPair(&basis.r[2], &basis.r[0], &g_unitXVector, &g_unitZVector);
    Vu0::Q(*velocity) = Vu0::Rotate(basis, Vu0::Q(localVelocity));
}

// Chooses the velocity of spawn number index, the time it appears (in the past, by its starting age) and the
// time it ends, and moves it by the time it has already traveled.
void ChooseSpawnVelocityAndLifetime(SpawnMotion* self, SpawnRing* ring, SpawnShape* shape, s32 index, Vec4* pos, Vec4* axis,
                                    Vec4* velocity, f32* start, f32* end)
{
    ComputeSpawnRingVelocity(ring, &self->speed, axis, index, velocity, self->ringJitter, self->flatten);
    *start = g_gameClock.time - RandomInRange(self->age);
    *end = *start + self->life;
    f32 travelTime = RandomInRange(self->travelTime);
    if (travelTime != 0.0f) {
        Vu0::Q(*pos) = Vu0::MulAddX(Vu0::Q(*pos), Vu0::Q(*velocity), Vu0::Scalar(travelTime));
    }
}

// Sets up the effect system a spawn acquired, and keeps it for the next one.
static inline void AdoptEffectSystem(EffectSystem* system, SpawnSettings* settings, SpawnSystems* systems)
{
    if (systems && systems->effectSystem) {
        *systems->effectSystem = system;
    }
    SetEffectSystemBoundsMargin(system, settings);
    if (systems && systems->listener) {
        system->desc->addListener(system, systems->listener);
    }
}

// Gives a new effect the opacity and the motion of its settings.
static inline void ApplySettingsToEffect(Effect* effect, SpawnSettings* settings)
{
    Vu0::Q(effect->alphaCurve) = Vu0::Q(settings->motion.opacityCurve);
    FillVelocityStep(&effect->velocityStep, settings);
}

// Makes count effects at the points given, each with its trail, in the effect system kept in systems, or else in
// the world's shared one, or one of their own if the settings ask for it (exclusiveSystem).
void SpawnEffects(SpawnSettings* settings, SpawnSystems* systems, s32 count, Vec4* positions, Vec4* velocities, f32* starts,
                  f32* ends)
{
    PlacedObject* target = settings->shape.target;
    EffectSystem* system = NULL;
    SpawnOutput* output = &settings->output;
    if (systems && systems->effectSystem) {
        system = *systems->effectSystem;
    }
    if (!system) {
        system = AcquireEffectSystem(g_currentWorld, output->effects.exclusiveSystem);
        if (system) {
            AdoptEffectSystem(system, settings, systems);
        }
    }
    if (!system) {
        return;
    }
    for (s32 i = 0; i < count; i++) {
        Effect* effect = CreateEffect(output->effects.kind, system);
        if (!effect) {
            break;
        }
        effect->vt->init(effect, &positions[i], RandomInRange(output->effects.scaleRange), output->effects.collider);
        if (output->effects.sizeCurve.y != 0.0f || output->effects.sizeCurve.z != 0.0f) {
            effect->sizeCurve.c[1] = output->effects.sizeCurve.y;
            effect->sizeCurve.c[2] = output->effects.sizeCurve.z;
        }
        effect->velocity = velocities[i];
        effect->start = starts[i];
        effect->life = ends[i] - starts[i];
        ApplySettingsToEffect(effect, settings);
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
            trail->vt->init(trail, &effect->pos, effect->sizeCurve.c[0] * 0.5f, NULL);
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

// Sets up a particle system made for a spawn, and keeps it for the next one.
static inline void AdoptParticleSystem(ParticleSystem* system, SpawnSettings* settings, SpawnSystems* systems)
{
    if (systems && systems->particleSystem) {
        *systems->particleSystem = system;
    }
    SetParticleSystemLook(system, settings);
    if (systems && systems->listener) {
        system->desc->addListener(system, systems->listener);
    }
}

// Picks the color, the first texture frame and the spin of a new particle.
static inline void InitParticleLook(ParticleLook* look, ParticleSystem* system, SpawnSettings* settings, const Vec4& velocity)
{
    FillMemory(look, 0, sizeof(*look));
    look->color = RandomIntInRange(0, system->colorCount - 1);
    if (system->pairedColors != 0) {
        look->color &= ~1u;
    }
    if (settings->output.particles.randomFirstFrame != 0) {
        look->firstFrame = RandomIntInRange(0, system->frameCount - 1);
    }
    if (system->spriteKind == PARTICLE_SPRITE_SPINNING) {
        f32 turnRate = RandomInRange(settings->output.particles.turnRateRange);
        look->turnRate = turnRate;
        if (settings->output.particles.fixedTurnDirection == 0
            && Vu0::ToFloat(Vu0::Dot(Vu0::Q(g_camera->rotationMatrix.r[1]), Vu0::Q(velocity))) > 0.0f) {
            look->turnRate = -turnRate;
        }
        if (settings->output.particles.randomAngle != 0) {
            look->angle = RandomFloatInRange(-PI, PI);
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
    if (systems && systems->particleSystem) {
        system = *systems->particleSystem;
    }
    if (!system) {
        World* world = g_currentWorld;
        if (!world->particleChunkPool.head) {
            return;
        }
        if (settings->output.particles.motionMode == PARTICLE_MOTION_CURVED && !world->particleSecondEndPool.head) {
            return;
        }
        system = AcquireParticleSystem(world);
        if (system) {
            AdoptParticleSystem(system, settings, systems);
        }
    }
    if (!system) {
        return;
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
            InitParticleLook(look, system, settings, *particleVel);
            if (system->motionMode == PARTICLE_MOTION_CURVED) {
                ParticleSecondEnd* end = &chunk->secondEnds[index];
                end->pos = secondPositions[i];
                end->vel = secondVelocities[i];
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
            Vu0::Q(out->positions[i]) = Vu0::Add(Vu0::Rotate(frame->rot, Vu0::Q(out->positions[i])), Vu0::Q(frame->pos));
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
    Vec4 position;
    Vec4 velocity;
    Vec4 spinRate;
    Mat3 rotation;
    f32 lastTimeLeft = TIME_NEVER;
    for (s32 i = 0; i < count; i++) {
        if (source->settings->shape.target) {
            // The target's frame is worked out once for each run of equal end times.
            f32 timeLeft = first->ends[i] - g_gameClock.time;
            if (!AreFloatsNearlyEqual(timeLeft, lastTimeLeft, 0.0001f)) {
                lastTimeLeft = timeLeft;
                ComputeObjectFrameAhead(source->settings->shape.target, NULL, lastTimeLeft, &position, &rotation, &velocity,
                                         &spinRate);
            }
            Vec4 rotated;
            Vu0::Set(rotated, Vu0::Rotate(rotation, Vu0::Q(second->positions[i])));
            Vu0::Q(second->positions[i]) = Vu0::Add(Vu0::Vec::Of(position), Vu0::Vec::Of(rotated)).q;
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
        Vu0::Q(second->velocities[i]) = Vu0::MulX(Vu0::Vec::Of(second->velocities[i]), Vu0::Vec::Scalar(-1.0f)).q;
    }
    source->settings->shape.target = savedTarget;
}

// Spawns count effects or particles from the settings, in the systems given (when null, in a new particle system or
// the effect system AcquireEffectSystem gives).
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
        SpawnSegment* segment = &self->segments[self->segmentCount++];
        segment->ids[0] = fromId;
        segment->ids[1] = toId;
        segment->densityStart = densityStart;
        segment->densityEnd = densityEnd >= 0.0f ? densityEnd : densityStart;
        segment->radiusStart = radiusStart;
        segment->radiusEnd = radiusEnd >= 0.0f ? radiusEnd : radiusStart;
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
            f32 distance = Vu0::Distance(segment->objects[0]->worldPos, segment->objects[1]->worldPos);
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
    Mat4A scaledChange;
    scaledChange = ScaleMatrix(MultiplyMatrices(turn, change), Vu0::ScalarInGpr(dt));
    AddMatrices(&turn, &scaledChange, out);
}

SpawnOutput g_defaultSpawnOutput = {
    SPAWN_EFFECT_MODE_PARTICLES,
    {
        PARTICLE_MOTION_MOVING, 45, { 0 },
        { 25.0f, 0.0f, 0.0f }, { 0 }, { { 0.0f, 0.0f, 0.0f } }, { 0.0f, 1.0f, 0.0f }, { 0 },
        1, 0.0f, 0, 0,
        NULL, 0, OBJECT_ID_NONE, NULL,
        PARTICLE_SPRITE_PLAIN, 1.0f, 0, { 0.0f, 0.0f }, 0,
    },
    {
        -1, -1, { 1.0f, 0.0f, 0.0f }, { 1.0f, 1.0f }, NULL, NULL, NULL, 0, 0.0f,
    },
};
LiquidSplashes g_liquidSplashes = {
    { SOUND_EFFECT_SPLASH_1, SOUND_EFFECT_SPLASH_2, SOUND_EFFECT_SPLASH_3, SOUND_EFFECT_SPLASH_4 },
    {
        PARTICLE_MOTION_MOVING, 46, { 0 },
        { 30.0f, 0.0f, 0.0f }, { 0 }, { { 0.0f, 0.0f, 0.0f } }, { 0.0f, 1.0f, 0.0f }, { 0 },
        1, 0.0f, 0, 0,
        NULL, 0, OBJECT_ID_NONE, NULL,
        PARTICLE_SPRITE_PLAIN, 1.0f, 0, { 0.0f, 0.0f }, 0,
    },
    { 0 },
    {
        PARTICLE_MOTION_MOVING, 50, { 0 },
        { 20.0f, 0.0f, 0.0f }, { 0 }, { { 0.0f, 0.0f, 0.0f } }, { 0.0f, 1.0f, 0.0f }, { 0 },
        1, 0.0f, 0, 0,
        NULL, 0, OBJECT_ID_NONE, NULL,
        PARTICLE_SPRITE_PLAIN, 1.0f, 0, { 0.0f, 0.0f }, 0,
    },
};
