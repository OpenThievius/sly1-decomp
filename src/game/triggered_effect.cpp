// SPDX-License-Identifier: CC0-1.0
// The triggered effects (triggered_effect.h): the plain one, the groups that pass a message on to their members, the
// effect sources, and the bursts, which spawn effects or particles and play a sound, at once or after a delay.
#include "common.h"
#include "class_id.h"
#include "effect_spawner.h"
#include "level_data_ids.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "effect_system.h"
#include "particle_system.h"
#include "triggered_effect.h"
#include "object_group.h"
#include "world.h"
#include "base_object.h"
#include "sound_params.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/heap.h"
#include "functions/path_curve.h"
#include "path_curve_object.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/object_loading.h"
#include "functions/sound_system.h"
#include "functions/slot_pool.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/object_list.h"
#include "functions/math_helpers.h"
#include "functions/effect_spawner.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/transform_object.h"
#include "delayed_effect_burst.h"
#include "object_message.h"
#include "scalar_math.h"
#include "scaled_quadword.h"

ValueRange g_burstSpeedScaleRange = { 0.5f, 2.0f };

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
    message.direction = *direction;
    message.point = *point;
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
    BaseObject* created[TRIGGERED_EFFECT_GROUP_CAPACITY];
    ReadTransformObject(self, stream);
    s32 total = ReadStreamS16(stream);
    for (s32 i = 0; i < total; i++) {
        s32 kind = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptEntry = ReadStreamS16(stream);
        BaseObject* obj = CreateObject(kind, self->world, self->parent, id, scriptEntry);
        obj->desc->load(obj, stream);
        s32 createdCount;
        if (obj->desc->flags & CLASS_FLAG_OBJECT_GROUP) {
            createdCount = 0;
            for (ObjectGroupMember* link = (ObjectGroupMember*)((ObjectGroup*)obj)->members.head; link; link = link->next) {
                if ((u32)createdCount < TRIGGERED_EFFECT_GROUP_CAPACITY) {
                    created[createdCount++] = link->object;
                }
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
        if (member->desc->postLoad) {
            member->desc->postLoad(member);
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
            queued->due = g_gameClock.time + self->delay;
            ClearListLinks(&queued->link);
            AppendToList(&self->world->delayedEffectBursts, queued);
            isQueued = 1;
        }
    }
    if (!isQueued) {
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
        f32 scale = given == 0.0f ? message->percent * 0.01f : given;
        if (scale < 1.0f) {
            count = (s32)((f32)count * scale);
        } else {
            count = (s32)((f32)count / scale);
        }
        count = MaxInt((s32)self->countMax / 2, count);
        f32 ratio = ClampToRange(&g_burstSpeedScaleRange, scale);
        settings.motion.speed.lo *= ratio;
        settings.motion.speed.hi *= ratio;
        scale = MaxF(0.5f, scale);
        QuadraticCurve* size = &settings.output.particles.sizeCurve;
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
            Vu0::Q(soundPos) = Vu0::MulXSum(Vu0::Q(settings.shape.box[0]), Vu0::Scalar(0.5f), Vu0::Q(settings.shape.box[1]),
                                            Vu0::Scalar(0.5f));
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
            Vu0::Q(soundPos) = Vu0::Add(Vu0::Rotate(settings.shape.frame->rot, Vu0::Q(soundPos)),
                                        Vu0::Q(settings.shape.frame->pos));
        }
        TransformPointBetweenFrames(settings.shape.target, NULL, &soundPos, &soundPos);
        SoundParams* sound = self->soundParams;
        StartSoundEffect(sound->soundId, NULL, NULL, &soundPos, sound->farRange, sound->nearRange, sound->baseVolume,
                         sound->pitch, 0.0f, NULL, NULL);
    }
}

// Finds the triggered effects among an object's children. Stores the effect itself when there is one, a new group
// of them when there are several, and null when there is none.
void FindOrGroupTriggeredEffects(TriggeredEffect** out, PlacedObject* owner)
{
    TriggeredEffect* found[32];
    s32 foundCount = GatherObjectsOfClass(owner->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_CHILDREN,
                                          CLASS_TRIGGERED_EFFECT, owner, ARRAY_COUNT(found), found);
    switch (foundCount) {
    case 0:
        *out = NULL;
        return;
    case 1:
        *out = found[0];
        return;
    }
    TriggeredEffectGroup* group =
        (TriggeredEffectGroup*)CreateObject(CLASS_TRIGGERED_EFFECT_GROUP, owner->world, owner, TRIGGERED_EFFECT_GROUP_ID, -1);
    group->count = MinInt(foundCount, TRIGGERED_EFFECT_GROUP_CAPACITY);
    CopyMemory(group->members, found, group->count * sizeof(found[0]));
    // Bug: foundCount is not capped, so with more effects than found holds this reads past it.
    for (s32 i = 0; i < foundCount; i++) {
        TriggeredEffect* member = found[i];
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
    ListWalk walk(&self->delayedEffectBursts);
    while (DelayedEffectBurst* node = NextInList<DelayedEffectBurst>(&walk)) {
        if (!(g_gameClock.time < node->due)) {
            SpawnEffectBurst(node->receiver, &node->body);
            RemoveFromList(&self->delayedEffectBursts, node);
            PushFreeSlot(&self->delayedEffectBurstPool, node);
        }
    }
}
