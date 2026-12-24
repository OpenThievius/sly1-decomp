// SPDX-License-Identifier: CC0-1.0
// The object pool: the objects it holds, the one it chooses, and how it launches it.
#include "common.h"
#include "agent_state.h"
#include "aim_spot.h"
#include "breakable.h"
#include "class_id.h"
#include "collider.h"
#include "cone_guard.h"
#include "explosive.h"
#include "game_clock.h"
#include "heading_direction.h"
#include "list_walk.h"
#include "math_constants.h"
#include "normalize.h"
#include "object_finder.h"
#include "object_pool.h"
#include "point_object.h"
#include "pose_source.h"
#include "quadratic_curve.h"
#include "scalar_math.h"
#include "functions/agent.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/object_class.h"
#include "functions/object_finder.h"
#include "functions/object_list.h"
#include "functions/object_pool.h"
#include "functions/placed_object.h"
#include "functions/point_object.h"
#include "functions/transform_object.h"
#include "functions/vector_math.h"
#include "functions/world.h"

#define OBJECT_POOL_ENTRY_CAPACITY 4
#define OBJECT_POOL_MAX_REACH 20000.0f
#define OBJECT_POOL_DEFAULT_LIFETIME 5.0f
#define OBJECT_POOL_NO_LEAD_LIMIT F32_MAX
// The pitch of a throw for which the heading record gives neither a pitch nor a speed.
#define OBJECT_POOL_DEFAULT_PITCH 0.5f

// Whether a pool shares its objects with its copies. A macro: pool is evaluated twice.
#define IS_OBJECT_POOL_SHARED(pool) ((pool)->share && (pool)->share->shared != 0)

// Makes a launch record an empty one.
static inline void ClearLaunchRecord(ObjectPoolLaunch* launch)
{
    FillMemory(launch, 0, sizeof(ObjectPoolLaunch));
    launch->rot = g_identityMatrix;
}

// Makes a target record an empty one: throws reach as far as the target is.
static inline void ClearTargetRecord(ObjectPoolTarget* target)
{
    FillMemory(target, 0, sizeof(ObjectPoolTarget));
    target->reachCurve.Set(0.0f, 1.0f, 0.0f);
    target->reachRange.Set(0.0f, OBJECT_POOL_MAX_REACH);
}

// Sets up a pool that throws as far as the target is. Its objects are found and copied once the level is
// loaded.
void InitObjectPool(ObjectPool* self)
{
    InitObject(self);
    self->launchSourceId = OBJECT_ID_NONE;
    self->targetId = OBJECT_ID_NONE;
    self->headingSourceId = OBJECT_ID_NONE;
    self->frameId = OBJECT_ID_NONE;
    ClearLaunchRecord(&self->launch);
    ClearTargetRecord(&self->target);
    FillMemory(&self->heading, 0, sizeof(ObjectPoolHeading));
    self->launch.lifetime = OBJECT_POOL_DEFAULT_LIFETIME;
    self->idsResolved = 0;
    self->target.leadTime.hi = OBJECT_POOL_NO_LEAD_LIMIT;
    AppendQueuedCall(self->world, (QueuedCallFn)SpawnObjectPoolCopies, self, 0, 0);
}

// The pool's unregister method, run as it leaves the world: drops its choice.
void UnregisterObjectPool(ObjectPool* self)
{
    UnregisterObject(self);
    ClearObjectPoolChoice(self);
}

// Returns the pool's share record, made when first asked for.
ObjectPoolShare* GetObjectPoolShare(ObjectPool* self)
{
    if (!self->share) {
        self->share = (ObjectPoolShare*)AllocateZeroedFrontMemory(sizeof(ObjectPoolShare));
        self->share->owner = self;
    }
    return self->share;
}

// Adds an entry: count objects like the one with the id.
// Bug: a pool's fifth entry is written past the end of the array.
void AddObjectPoolEntry(ObjectPool* self, s32 id, s32 count, s32 keepsObjects, s32 enabled)
{
    if (!self->entries) {
        self->entries = (ObjectPoolEntry*)AllocateZeroedFrontMemory(OBJECT_POOL_ENTRY_CAPACITY * sizeof(ObjectPoolEntry));
    }
    ObjectPoolEntry* entry = &self->entries[self->entryCount++];
    entry->id = id;
    entry->count = count;
    entry->keepsObjects = keepsObjects;
    entry->enabled = enabled;
}

// Makes the pool the owner of the set it shares with its copies.
static inline void BecomeObjectPoolShareOwner(ObjectPool* pool)
{
    pool->share->role = OBJECT_POOL_SHARE_ROLE_OWNER;
    SetListLinkOffset(&pool->share->sharers, offsetof(ObjectPoolShare, link));
}

// Starts an object and takes it out of the level until the pool launches it.
static inline void ParkPoolObject(Collider* object)
{
    if (object->desc->postLoad) {
        object->desc->postLoad(object);
    }
    object->desc->start(object);
    object->desc->reparent(object, NULL);
    object->desc->removeFromParent(object);
}

// Finds the object of each entry and copies it up to the entry's count. In a shared pool the object of each
// sharer counts too: the owner makes that many copies fewer, and the sharers none.
void SpawnObjectPoolCopies(ObjectPool* self)
{
    if (IS_OBJECT_POOL_SHARED(self)) {
        self->share->savedPoses = (ObjectPoolPose*)AllocateFrontMemory(self->entryCount * sizeof(ObjectPoolPose));
    }
    for (s32 i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        Collider* prototype = (Collider*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, entry->id, self);
        if (!prototype) {
            entry->count = 0;
            continue;
        }
        s32 slots;
        s32 copies;
        if (IS_OBJECT_POOL_SHARED(self)) {
            switch (self->share->role) {
            case OBJECT_POOL_SHARE_ROLE_SHARER:
                slots = 0;
                copies = 0;
                break;
            case OBJECT_POOL_SHARE_ROLE_NONE:
                BecomeObjectPoolShareOwner(self);
                // fall through
            case OBJECT_POOL_SHARE_ROLE_OWNER: {
                s32 sharerCount = CountListItems(&self->share->sharers);
                slots = MaxInt(sharerCount + 1, entry->count);
                copies = slots - sharerCount - 1;
                break;
            }
            }
        } else {
            slots = entry->count;
            copies = slots - 1;
        }
        if (slots != 0) {
            entry->objects = (Collider**)AllocateFrontMemory(slots * sizeof(Collider*));
        }
        entry->objects[entry->total++] = prototype;
        for (s32 j = 0; j < copies; j++) {
            Collider* copy = (Collider*)CreateObjectCopy(prototype, prototype->world, prototype->parent);
            entry->objects[entry->total++] = copy;
            ParkPoolObject(copy);
        }
        ParkPoolObject(prototype);
        if (IS_OBJECT_POOL_SHARED(self)) {
            ObjectPoolPose* saved = &self->share->savedPoses[i];
            saved->pos = prototype->initialPos;
            saved->angles = prototype->initialAngles;
        }
    }
}

// Makes the pool a copy of another, sharing the other's objects when it shares them, or else with entries of
// its own.
// Bug: the entries of a pool that has spawned its objects are copied with their totals, and SpawnObjectPoolCopies
// goes on from there: it stores the new pool's objects past the ends of its arrays.
void CopyObjectPool(ObjectPool* self, ObjectPool* other)
{
    CopyObjectData(self, other);
    if (IS_OBJECT_POOL_SHARED(self)) {
        if (other->share->role == OBJECT_POOL_SHARE_ROLE_NONE) {
            BecomeObjectPoolShareOwner(other);
        }
        self->share = NULL;
        GetObjectPoolShare(self);
        self->share->shared = 1;
        self->share->role = OBJECT_POOL_SHARE_ROLE_SHARER;
        self->share->prototype = other;
        AppendToList(&other->share->sharers, self->share);
    } else {
        self->entries = (ObjectPoolEntry*)CopyToFrontMemory(other->entryCount * sizeof(ObjectPoolEntry), other->entries);
    }
}

// Starts the pool and finds the objects its ids name.
void StartObjectPool(ObjectPool* self)
{
    StartObject(self);
    if (self->idsResolved) {
        return;
    }
    self->idsResolved = 1;
    if (self->launchSourceId != OBJECT_ID_NONE) {
        BaseObject* found = FindNearestObjectById(self->world, self->launchSourceId, self);
        if (found) {
            if (IsObjectOfKind(found, CLASS_POINT_OBJECT)) {
                self->launch.pointObject = (PointObject*)found;
            } else if (IsObjectOfKind(found, CLASS_TRANSFORM_OBJECT)) {
                self->launch.frameObject = (TransformObject*)found;
            } else if (IsObjectOfKind(found, CLASS_PLACED_OBJECT)) {
                self->launch.placedObject = (PlacedObject*)found;
            }
        }
    }

    if (self->targetId != OBJECT_ID_NONE) {
        BaseObject* found = FindNearestObjectById(self->world, self->targetId, self);
        if (found) {
            if (IsObjectOfKind(found, CLASS_PLACED_OBJECT)) {
                self->target.frameObject = (PlacedObject*)found;
            } else if (IsObjectOfKind(found, CLASS_AIM_SPOT)) {
                self->target.aimSpot = (AimSpot*)found;
            }
        }
    }

    if (self->headingSourceId != OBJECT_ID_NONE) {
        BaseObject* found = FindNearestObjectById(self->world, self->headingSourceId, self);
        if (found) {
            if (IsObjectOfKind(found, CLASS_TRANSFORM_OBJECT)) {
                self->heading.frameObject = (TransformObject*)found;
            } else if (IsObjectOfKind(found, CLASS_PLACED_OBJECT)) {
                self->heading.placedObject = (PlacedObject*)found;
            }
        }
    }

    if (self->frameId != OBJECT_ID_NONE) {
        self->launchFrame = (PlacedObject*)FindNearestObjectById(self->world, self->frameId, self);
    }
}

// Freezing the pool drops its choice.
void SetObjectPoolFrozen(ObjectPool* self, s32 frozen)
{
    if (frozen) {
        ClearObjectPoolChoice(self);
    }
}

// Returns the entry of the object with an id, or null.
ObjectPoolEntry* FindObjectPoolEntry(ObjectPool* self, s32 id)
{
    s32 i = 0;
    while (i < self->entryCount && self->entries[i].id != id) {
        i++;
    }
    if (i < self->entryCount) {
        return &self->entries[i];
    }
    return NULL;
}

// Lets objects be chosen from an entry.
void EnableObjectPoolEntry(ObjectPool* self, s32 id)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry) {
        entry->enabled = 1;
    }
}

// Keeps objects from being chosen from an entry.
void DisableObjectPoolEntry(ObjectPool* self, s32 id)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry) {
        entry->enabled = 0;
    }
}

// Sets how many of an entry's objects can be chosen, at most its total.
void SetObjectPoolEntryCount(ObjectPool* self, s32 id, s32 count)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry) {
        entry->count = MinInt(count, entry->total);
    }
}

// Whether an object is among those that can be chosen from the pool's entries now. One that left its entry when it was
// chosen is not.
s32 IsObjectInPool(ObjectPool* self, BaseObject* object)
{
    for (s32 i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        if (entry->count <= 0 || entry->objects[0]->id != object->id) {
            continue;
        }
        for (s32 j = 0; j < entry->count; j++) {
            if (object == entry->objects[j]) {
                return 1;
            }
        }
    }
    return 0;
}

// Whether an object can be launched: it is not in the level already, it is neither an explosive that cannot be
// chosen nor a broken object, and no other pool that shares it has chosen it.
s32 IsPoolObjectFree(ObjectPool* self, Collider* object)
{
    ObjectPoolShare* share = self->share;
    if (share && share->shared != 0) {
        ObjectList* sharers;
        ObjectPool* skip;
        switch (share->role) {
        case OBJECT_POOL_SHARE_ROLE_OWNER:
            sharers = &share->sharers;
            skip = NULL;
            break;
        case OBJECT_POOL_SHARE_ROLE_SHARER: {
            ObjectPool* owner = share->prototype;
            skip = self;
            if (owner->chosenObject == object) {
                return 0;
            }
            sharers = &owner->share->sharers;
            break;
        }
        }
        ListWalk walk(sharers);
        while (ObjectPoolShare* sharerShare = NextInList<ObjectPoolShare>(&walk)) {
            ObjectPool* sharer = sharerShare->owner;
            if (sharer != skip && sharer->chosenObject == object) {
                return 0;
            }
        }
    }
    if (IsObjectAttached(object)) {
        return 0;
    }
    if (IsObjectOfKind(object, CLASS_EXPLOSIVE) && ((Explosive*)object)->selectable == 0) {
        return 0;
    }
    if (IsObjectOfKind(object, CLASS_BREAKABLE) && ((Breakable*)object)->broken != 0) {
        return 0;
    }
    return 1;
}

// Goes on to the next entry that is enabled and has a free object, or stays when there is none.
void AdvanceObjectPoolEntry(ObjectPool* self)
{
    if (self->entryCount == 0) {
        return;
    }
    s32 tried;
    s32 entryIndex = (self->entryIndex + 1) % self->entryCount;
    for (tried = 1; tried < self->entryCount; tried++) {
        ObjectPoolEntry* entry = &self->entries[entryIndex];
        if (entry->enabled) {
            for (s32 i = 0; i < entry->count; i++) {
                if (IsPoolObjectFree(self, entry->objects[i])) {
                    goto done;
                }
            }
        }
        entryIndex = (entryIndex + 1) % self->entryCount;
    }
done:
    if (tried < self->entryCount) {
        self->entryIndex = entryIndex;
    }
}

static inline void MovePoolObjects(Collider** dst, Collider** src, s32 count)
{
    MoveMemory(dst, src, count * sizeof(Collider*));
}

// Chooses the object to launch next, if any is free: from the next entry, or the same one when the pool holds
// it. The object leaves its entry unless the entry keeps its objects.
void ChoosePoolObject(ObjectPool* self)
{
    ObjectPoolPose* chosenPose = NULL;
    Collider* chosen = NULL;
    if (self->entryCount != 0) {
        if (self->holdsEntry == 0) {
            AdvanceObjectPoolEntry(self);
        }
        ObjectPoolEntry* entry = &self->entries[self->entryIndex];
        if (entry->enabled) {
            for (s32 i = 0; i < entry->count; i++) {
                if (IsPoolObjectFree(self, entry->objects[i])) {
                    chosen = entry->objects[i];
                    if (IS_OBJECT_POOL_SHARED(self)) {
                        chosenPose = &self->share->savedPoses[self->entryIndex];
                    }
                    if (!entry->keepsObjects) {
                        entry->count--;
                        MovePoolObjects(&entry->objects[i], &entry->objects[i + 1], entry->count - i);
                    }
                    break;
                }
            }
        }
    }
    self->chosenObject = chosen;
    if (IS_OBJECT_POOL_SHARED(self)) {
        self->share->chosenPose = chosenPose;
    }
}

// Whether the pool has an object to launch, choosing one if need be.
s32 EnsureObjectPoolChoice(ObjectPool* self)
{
    if (self->chosenObject) {
        return 1;
    }
    ChoosePoolObject(self);
    return self->chosenObject != NULL;
}

// Sets the launch velocity of an object thrown in an arc that comes down on the point it is aimed at.
// Bug: the heading's yaw has no effect; it is only compared with the target's.
// Bug: when a throw at the heading's pitch or speed cannot reach the point, the velocity stays as it was.
static inline void ComputeArcLaunchVelocity(ObjectPool* self, Collider* obj, Vec4* launchPos, Vec4* aimPoint)
{
    ObjectPoolHeading* heading = &self->heading;
    Vec4 delta;
    Vu0::Q(delta) = Vu0::Sub(Vu0::Q(*aimPoint), Vu0::Q(*launchPos));
    if (heading->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
        f32 yaw;
        f32 directYaw = ArctangentOfRatio(delta.y, delta.x);
        GetObjectPoolHeadingYaw(heading, &yaw, self->launchFrame);
        AreFloatsNearlyEqual(WrapAngle(directYaw), WrapAngle(yaw), 0.0001f);
    }
    if (heading->flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
        f32 launchPitch;
        GetObjectPoolHeadingPitch(heading, &launchPitch, self->launchFrame);
        ComputePoolLaunchVelocity(launchPitch, launchPos, aimPoint, &self->launch.velocity, obj);
    } else if (heading->flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
        ComputeLaunchVelocityForSpeed(heading->speed, launchPos, aimPoint, &self->launch.velocity, obj);
    } else {
        ComputeLaunchVelocityForPitch(OBJECT_POOL_DEFAULT_PITCH, launchPos, aimPoint, &self->launch.velocity, obj);
    }
}

// Launches the pool's object, choosing one first if need be. It takes the motion of the placed object it starts
// from; with none, it goes at the target when aimAtTarget is set, or else with the velocity the level sets.
// Returns 0 when there is no object.
s32 LaunchChosenPoolObject(ObjectPool* self, s32 aimAtTarget)
{
    Collider* obj = self->chosenObject;
    if (!obj) {
        ChoosePoolObject(self);
        if (!self->chosenObject) {
            return 0;
        }
        obj = self->chosenObject;
    }

    // Where it starts, and the point it aims at: toward the target, as far as the reach.
    Vec4 launchPos;
    Vec4 aimPoint;
    Vec4 dir;
    Mat3 launchRot;
    GetObjectPoolLaunchTransform(&self->launch, &launchPos, &launchRot, self->launchFrame);
    ComputeObjectPoolTargetPoint(&self->target, &launchPos, &aimPoint, self->launchFrame);
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
    f32 distance = NormalizeVector(dir, g_unitXVector);
    f32 reach = self->target.reachRange.Limit(self->target.reachCurve.Eval(distance));
    Vu0::Q(aimPoint) = Vu0::Add(Vu0::Q(launchPos), Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(reach)));

    // A shot does not hit whoever launched it.
    if (self->parent && self->parent->root && (self->parent->root->desc->flags & CLASS_FLAG_COLLIDER)
        && IsObjectOfKind(obj, CLASS_EXPLOSIVE_SHOT)) {
        ((ExplosiveShot*)obj)->launcher = self->parent->root;
    }

    // It stays in the moving frame it is launched in.
    if (self->launchFrame) {
        if (!obj->linkRecord) {
            obj->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        obj->linkRecord->flags |= LINK_FOLLOWS_FRAME;
        obj->linkRecord->followed = self->launchFrame;
    }

    // Put it into the level. One from a shared pool takes its entry's initial pose as its own again.
    obj->desc->addToParent(obj);
    SetColliderAnchors(obj, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
    obj->descriptor()->setPosition(obj, &launchPos);
    obj->descriptor()->setRotation(obj, &launchRot);
    if (IS_OBJECT_POOL_SHARED(self)) {
        ObjectPoolPose* pose = self->share->chosenPose;
        obj->initialPos = pose->pos;
        obj->initialAngles = pose->angles;
    }

    if (self->launch.placedObject) {
        Vec4 vel;
        Vec4 spin;
        ComputeObjectMotionInFrame(self->launch.placedObject, NULL, &self->launch.placedObject->worldPos, &vel,
                                   &spin, NULL, NULL);
        obj->descriptor()->setVelocity(obj, &vel);
        obj->descriptor()->setSpin(obj, &spin);
    } else {
        if (aimAtTarget) {
            ObjectPoolHeading* heading = &self->heading;
            if (IsObjectOfKind(obj, CLASS_HOMING_SHOT) || IsObjectOfKind(obj, CLASS_STRAIGHT_SHOT)) {
                // These shots leave in a straight line: along the heading, or toward the target.
                Vec4 delta;
                Mat3 headingRot;
                f32 yaw;
                f32 pitch;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
                    GetObjectPoolHeadingYaw(heading, &yaw, self->launchFrame);
                } else {
                    yaw = ArctangentOfRatio(delta.y, delta.x);
                }
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
                    GetObjectPoolHeadingPitch(heading, &pitch, self->launchFrame);
                } else {
                    pitch = ArctangentOfRatio(delta.z, Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(delta))));
                }
                f32 speed = (heading->flags & OBJECT_POOL_HEADING_FLAG_SPEED) ? heading->speed
                                                                              : ((ExplosiveShot*)obj)->initialSpeed;
                BuildYawPitchMatrix(yaw, pitch, &headingRot);
                Vu0::Q(self->launch.velocity) = Vu0::MulX(Vu0::Q(headingRot.r[0]), Vu0::Scalar(speed));
            } else {
                // Everything else is thrown in an arc.
                ComputeArcLaunchVelocity(self, obj, &launchPos, &aimPoint);
            }
        }
        obj->descriptor()->setVelocity(obj, &self->launch.velocity);
        if (self->launch.spinRange.hi > 0.0f) {
            Vec4 spin;
            f32 spinSize = self->launch.spinRange.Random();
            spin.x = RandomFloatInRange(-1.0f, 1.0f);
            spin.y = RandomFloatInRange(-1.0f, 1.0f);
            spin.z = RandomFloatInRange(-1.0f, 1.0f);
            Vu0::Set(spin, Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(spin), Vu0::Q(g_unitXVector)), Vu0::Scalar(spinSize)));
            obj->descriptor()->setSpin(obj, &spin);
        } else {
            obj->descriptor()->setSpin(obj, &self->launch.spin);
        }
    }

    if (self->launch.lifetime > 0.0f && IsObjectOfKind(obj, CLASS_EXPLOSIVE)) {
        ((Explosive*)obj)->blastTime = g_gameClock.time + self->launch.lifetime;
    }

    // Tell a shot where it is going.
    if (IsObjectOfKind(obj, CLASS_EXPLOSIVE_SHOT)) {
        switch (self->target.aimMode) {
        case OBJECT_POOL_AIM_MODE_CURRENT:
        case OBJECT_POOL_AIM_MODE_LEAD:
        default:
            ((ExplosiveShot*)obj)->descriptor()->launch((ExplosiveShot*)obj, NULL, &aimPoint);
            break;
        case OBJECT_POOL_AIM_MODE_HOMING: {
            PlacedObject* frame;
            Vec4* point;
            if (self->target.frameObject || !self->target.aimSpot) {
                frame = self->target.frameObject;
                point = &self->target.point;
            } else {
                frame = self->target.aimSpot->parent;
                point = &self->target.aimSpot->pos;
            }
            ((ExplosiveShot*)obj)->descriptor()->launch((ExplosiveShot*)obj, frame, point);
            break;
        }
        }
    }

    // An agent launched into the level starts out as if it had been hit.
    if (IsObjectOfKind(obj, CLASS_AGENT)) {
        ChangeAgentState((Agent*)obj, AGENT_STATE_HURT, NULL);
        if (IsObjectOfKind(obj, CLASS_CONE_GUARD)) {
            ((ConeGuard*)obj)->launched = 1;
        }
    }

    void* args[] = { &obj };
    TriggerScriptEvent(self, SCRIPT_EVENT_LAUNCHED, 1, args);
    ClearObjectPoolChoice(self);
    return 1;
}

// Drops the pool's choice.
void ClearObjectPoolChoice(ObjectPool* self)
{
    self->chosenObject = NULL;
    if (IS_OBJECT_POOL_SHARED(self)) {
        self->share->chosenPose = NULL;
    }
}

// Sets the launch record back to an empty one.
void ResetObjectPoolLaunch(ObjectPool* self)
{
    ClearLaunchRecord(&self->launch);
}

// Sets the target record back to an empty one.
// Bug: unlike InitObjectPool it leaves the lead time limited to 0.
void ResetObjectPoolTarget(ObjectPool* self)
{
    ClearTargetRecord(&self->target);
}

// Sets the heading record back to an empty one.
void ClearObjectPoolHeading(ObjectPool* self)
{
    FillMemory(&self->heading, 0, sizeof(ObjectPoolHeading));
}

// Finds where a launch record's shots start and which way they face, in a frame (the world's when null).
void GetObjectPoolLaunchTransform(ObjectPoolLaunch* self, Vec4* pos, Mat3* rotation, PlacedObject* frame)
{
    if (self->pointObject) {
        ConvertPositionToWorld(self->pointObject, pos);
        *rotation = self->rot;
    } else if (self->frameObject) {
        GetObjectWorldPosition(self->frameObject, pos);
        GetObjectWorldRotation(self->frameObject, rotation);
    } else if (self->placedObject) {
        *pos = self->placedObject->worldPos;
        *rotation = self->placedObject->worldRot;
    } else {
        *pos = self->pos;
        *rotation = self->rot;
    }
    if (frame) {
        TransformPointBetweenFrames(NULL, frame, pos, pos);
        TransformRotationBetweenFrames(NULL, frame, rotation, rotation);
    }
}

// Finds the point a target record aims at from the launch point, both in a frame (the world's when null).
// Bug: the lead goes by the distance from the target in the world to the launch point in the frame, so with a
// frame it is wrong.
void ComputeObjectPoolTargetPoint(ObjectPoolTarget* self, Vec4* launchPoint, Vec4* out, PlacedObject* frame)
{
    PlacedObject* targetFrame;
    Vec4* localPoint;
    if (self->frameObject || !self->aimSpot) {
        targetFrame = self->frameObject;
        localPoint = &self->point;
    } else {
        targetFrame = self->aimSpot->parent;
        localPoint = &self->aimSpot->pos;
    }
    switch (self->aimMode) {
    case OBJECT_POOL_AIM_MODE_CURRENT:
        TransformPointBetweenFrames(targetFrame, frame, localPoint, out);
        break;
    case OBJECT_POOL_AIM_MODE_LEAD:
    case OBJECT_POOL_AIM_MODE_HOMING: {
        Vec4 targetPos;
        Mat3 targetRot;
        TransformPointBetweenFrames(targetFrame, NULL, localPoint, &targetPos);
        f32 distance = Vu0::Distance(targetPos, *launchPoint);
        f32 lead = self->leadTime.Limit(self->leadCurve.Eval(distance));
        ComputeObjectFrameAhead(targetFrame, NULL, lead, &targetPos, &targetRot, NULL, NULL);
        Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(targetRot, Vu0::Q(*localPoint)), Vu0::Q(targetPos));
        if (frame) {
            Vec4 framePos;
            Mat3 frameRot;
            ComputeObjectFrameAhead(frame, NULL, lead, &framePos, &frameRot, NULL, NULL);
            Vu0::Q(*out) = Vu0::RotateTransposed(frameRot, Vu0::Sub(Vu0::Q(*out), Vu0::Q(framePos)));
        }
        break;
    }
    }
}

// Finds the yaw a heading record sets, in a frame.
void GetObjectPoolHeadingYaw(ObjectPoolHeading* self, f32* out, PlacedObject* frame)
{
    Mat3 rot;
    if (self->frameObject) {
        GetObjectWorldRotation(self->frameObject, &rot);
        TransformRotationBetweenFrames(NULL, frame, &rot, &rot);
        *out = GetRotationHeading(rot);
    } else if (self->placedObject) {
        TransformRotationBetweenFrames(NULL, frame, &self->placedObject->worldRot, &rot);
        *out = GetRotationHeading(rot);
    } else {
        *out = self->yaw;
    }
}

// Finds the pitch a heading record sets, in a frame.
void GetObjectPoolHeadingPitch(ObjectPoolHeading* self, f32* out, PlacedObject* frame)
{
    Mat3 rot;
    if (self->frameObject) {
        GetObjectWorldRotation(self->frameObject, &rot);
        TransformRotationBetweenFrames(NULL, frame, &rot, &rot);
        *out = ArctangentOfRatio(rot.r[0].z, Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(rot.r[0]))));
    } else {
        *out = self->pitch;
    }
}
