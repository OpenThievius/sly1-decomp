// SPDX-License-Identifier: CC0-1.0
// The object pool: the objects it holds, the one it chooses, and how it launches it.
#include "common.h"
#include "class_id.h"
#include "agent_state.h"
#include "pose_source.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "object_pool.h"
#include "explosive.h"
#include "breakable.h"
#include "point_object.h"
#include "game_clock.h"
#include "controllable.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/collider.h"
#include "functions/game_clock.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/climbable.h"
#include "functions/object_list.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/object_pool.h"
#include "collider.h"
#include "quadratic_curve.h"
#include "math_constants.h"
#include "normalize.h"
#include "scalar_math.h"

#define OBJECT_POOL_ENTRY_CAPACITY 4
#define OBJECT_POOL_MAX_REACH 20000.0f
#define OBJECT_POOL_DEFAULT_LIFETIME 5.0f
#define OBJECT_POOL_NO_LEAD_LIMIT F32_MAX

// Sets up a pool that throws as far as the target is. Its objects are found and copied once the level is
// loaded.
void InitObjectPool(ObjectPool* self)
{
    InitObject(self);
    ObjectPoolLaunch* launch = &self->launch;
    self->launchSourceId = OBJECT_ID_NONE;
    self->targetId = OBJECT_ID_NONE;
    self->headingSourceId = OBJECT_ID_NONE;
    self->frameId = OBJECT_ID_NONE;
    FillMemory(launch, 0, sizeof(ObjectPoolLaunch));
    launch->rot = g_identityMatrix;
    FillMemory(&self->target, 0, sizeof(ObjectPoolTarget));
    self->target.reachCurve.Set(0.0f, 1.0f, 0.0f);
    self->target.reachRange.lo = 0.0f;
    self->target.reachRange.hi = OBJECT_POOL_MAX_REACH;
    FillMemory(&self->heading, 0, sizeof(ObjectPoolHeading));
    self->launch.lifetime = OBJECT_POOL_DEFAULT_LIFETIME;
    self->idsResolved = 0;
    self->target.leadTime.hi = OBJECT_POOL_NO_LEAD_LIMIT;
    AppendQueuedCall(self->world, (QueuedCallFn)SpawnObjectPoolCopies, self, 0, 0);
}

// Takes the pool out of the world and drops its choice.
void UnregisterObjectPool(ObjectPool* self)
{
    UnregisterObject(self);
    ClearObjectPoolChoice(self);
}

// Returns the pool's share record, made when first asked for.
ObjectPoolShare* GetObjectPoolShare(ObjectPool* self)
{
    if (!self->share) {
        ObjectPoolShare* share = (ObjectPoolShare*)AllocateZeroedFrontMemory(sizeof(ObjectPoolShare));
        self->share = share;
        share->owner = self;
    }
    return self->share;
}

// Adds an entry: count objects like the one with the id.
void AddObjectPoolEntry(ObjectPool* self, s32 id, s32 count, s32 keepsObjects, s32 enabled)
{
    if (!self->entries) {
        self->entries = (ObjectPoolEntry*)AllocateZeroedFrontMemory(OBJECT_POOL_ENTRY_CAPACITY * sizeof(ObjectPoolEntry));
    }
    ObjectPoolEntry* entry = &self->entries[self->entryCount++];
    entry->id = id;
    entry->count = count;
    entry->flags = (entry->flags & ~OBJECT_POOL_ENTRY_FLAG_KEEP) | (keepsObjects & 1);
    entry->flags = (entry->flags & ~OBJECT_POOL_ENTRY_FLAG_ENABLED) | ((enabled & 1) << 1);
}

// Makes the pool the owner of the set it shares with its copies.
static inline void BecomeObjectPoolShareOwner(ObjectPool* pool)
{
    pool->share->role = OBJECT_POOL_SHARE_ROLE_OWNER;
    SetListLinkOffset(&pool->share->sharers, offsetof(ObjectPoolShare, link));
}

// Starts an object and takes it out of the level until the pool launches it.
static inline void ParkPoolObject(PlacedObject* object)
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
    if (self->share && self->share->shared != 0) {
        self->share->savedPoses = (ObjectPoolPose*)AllocateFrontMemory(self->entryCount * sizeof(ObjectPoolPose));
    }
    for (s32 i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        PlacedObject* prototype = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, entry->id, self);
        s32 slots;
        s32 copies;
        if (!prototype) {
            entry->count = 0;
            continue;
        }
        if (self->share && self->share->shared != 0) {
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
            entry->objects = (PlacedObject**)AllocateFrontMemory(slots * sizeof(PlacedObject*));
        }
        entry->objects[entry->total++] = prototype;
        for (s32 j = 0; j < copies; j++) {
            PlacedObject* copy = (PlacedObject*)CreateObjectCopy(prototype, prototype->world, prototype->parent);
            entry->objects[entry->total++] = copy;
            ParkPoolObject(copy);
        }
        ParkPoolObject(prototype);
        if (self->share && self->share->shared != 0) {
            ObjectPoolPose* saved = &self->share->savedPoses[i];
            saved->pos = prototype->initialPos;
            saved->angles = prototype->initialAngles;
        }
    }
}

// Makes the pool a copy of another, sharing the other's objects when it shares them, or else with entries of
// its own.
void CopyObjectPool(ObjectPool* self, ObjectPool* other)
{
    CopyObjectData(self, other);
    if (self->share && self->share->shared != 0) {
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
    if (self->idsResolved != 0) {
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
    s32 i;
    for (i = 0; i < self->entryCount; i++) {
        if (self->entries[i].id == id) {
            break;
        }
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
        entry->flags |= OBJECT_POOL_ENTRY_FLAG_ENABLED;
    }
}

// Keeps objects from being chosen from an entry.
void DisableObjectPoolEntry(ObjectPool* self, s32 id)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry) {
        entry->flags &= ~OBJECT_POOL_ENTRY_FLAG_ENABLED;
    }
}

// Sets how many of an entry's objects are in use.
void SetObjectPoolEntryCount(ObjectPool* self, s32 id, s32 count)
{
    ObjectPoolEntry* entry = FindObjectPoolEntry(self, id);
    if (entry) {
        if (count >= entry->total) {
            count = entry->total;
        }
        entry->count = count;
    }
}

// Whether an object is one of the pool's in use.
s32 IsObjectInPool(ObjectPool* self, BaseObject* object)
{
    for (s32 i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* entry = &self->entries[i];
        if (entry->count <= 0) {
            continue;
        }
        PlacedObject** objects = entry->objects;
        if (objects[0]->id != object->id) {
            continue;
        }
        for (s32 j = 0; j < entry->count; j++) {
            if (object == objects[j]) {
                return 1;
            }
        }
    }
    return 0;
}

// Whether an object can be launched: it is not in the level already, it is neither an explosive that cannot be
// chosen nor a broken object, and no other pool that shares it has chosen it.
s32 IsPoolObjectFree(ObjectPool* self, PlacedObject* object)
{
    ObjectPoolShare* share = self->share;
    if (share && share->shared != 0) {
        ObjectList* sharers;
        ObjectPool* skip;
        ListFrame walk;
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
        BeginListWalk(&walk, sharers);
        while (ObjectPoolShare* sharerShare = NextInList<ObjectPoolShare>(&walk)) {
            ObjectPool* sharer = sharerShare->owner;
            if (sharer != skip && sharer->chosenObject == object) {
                EndListWalk(&walk);
                return 0;
            }
        }
        EndListWalk(&walk);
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
    s32 tried;
    if (self->entryCount == 0) {
        return;
    }
    s32 entryIndex = (self->entryIndex + 1) % self->entryCount;
    for (tried = 1; tried < self->entryCount; tried++) {
        ObjectPoolEntry* entry = &self->entries[entryIndex];
        if ((entry->flags & OBJECT_POOL_ENTRY_FLAG_ENABLED) != 0) {
            s32 i = 0;
            if (i < entry->count) {
                s32 isFree;
                do {
                    isFree = IsPoolObjectFree(self, entry->objects[i]);
                } while (!isFree && ++i < entry->count);
                if (isFree) {
                    break;
                }
            }
        }
        entryIndex = (entryIndex + 1) % self->entryCount;
    }
    if (tried < self->entryCount) {
        self->entryIndex = entryIndex;
    }
}

static inline void MovePoolObjects(PlacedObject** dst, PlacedObject** src, s32 size)
{
    MoveMemory(dst, src, size);
}

// Chooses the object to launch next, if any is free: from the next entry, or the same one when the pool holds
// it. The object leaves its entry unless the entry keeps its objects.
void ChoosePoolObject(ObjectPool* self)
{
    ObjectPoolPose* chosenPose = NULL;
    PlacedObject* chosen = NULL;
    if (self->entryCount != 0) {
        if (self->holdsEntry == 0) {
            AdvanceObjectPoolEntry(self);
        }
        ObjectPoolEntry* entry = &self->entries[self->entryIndex];
        if (entry->flags & OBJECT_POOL_ENTRY_FLAG_ENABLED) {
            for (s32 i = 0; i < entry->count; i++) {
                if (IsPoolObjectFree(self, entry->objects[i])) {
                    chosen = entry->objects[i];
                    if (self->share && self->share->shared != 0) {
                        chosenPose = &self->share->savedPoses[self->entryIndex];
                    }
                    if ((entry->flags & OBJECT_POOL_ENTRY_FLAG_KEEP) == 0) {
                        entry->count--;
                        MovePoolObjects(&entry->objects[i], &entry->objects[i + 1], (entry->count - i) * sizeof(PlacedObject*));
                    }
                    break;
                }
            }
        }
    }
    self->chosenObject = chosen;
    if (self->share && self->share->shared != 0) {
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

// Launches the pool's object, choosing one first if need be. It takes the motion of the placed object it starts
// from; with none, it goes at the target when aimAtTarget is set, or else with the velocity the level sets.
// Returns 0 when there is no object.
s32 LaunchChosenPoolObject(ObjectPool* self, s32 aimAtTarget)
{
    Vec4 launchPos;
    Vec4 aimPoint;
    Vec4 dir;
    Mat3 launchRot;
    PlacedObject* obj = self->chosenObject;
    if (!obj) {
        ChoosePoolObject(self);
        if (!self->chosenObject) {
            return 0;
        }
        obj = self->chosenObject;
    }

    // Where it starts, and the point it aims at: toward the target, as far as the reach.
    GetObjectPoolLaunchTransform(&self->launch, &launchPos, &launchRot, self->launchFrame);
    ComputeObjectPoolTargetPoint(&self->target, &launchPos, &aimPoint, self->launchFrame);
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
    u128 distance = NormalizeVectorOr(dir, g_unitXVector);
    f32 reach = self->target.reachRange.Clamp(self->target.reachCurve.Eval(Vu0::ToFpuFloat(distance)));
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

    // Put it into the level, in its initial pose when others share it.
    obj->desc->addToParent(obj);
    SetColliderAnchors((Collider*)obj, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
    obj->descriptor()->setPosition(obj, &launchPos);
    obj->descriptor()->setRotation(obj, &launchRot);
    if (self->share && self->share->shared != 0) {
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
        if (aimAtTarget != 0) {
            ObjectPoolHeading* heading = &self->heading;
            if (IsObjectOfKind(obj, CLASS_HOMING_SHOT) || IsObjectOfKind(obj, CLASS_STRAIGHT_SHOT)) {
                // These shots fly straight: along the heading, or toward the target.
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
                    pitch = ArctangentOfRatio(delta.z, Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(delta), Vu0::Q(delta)))));
                }
                f32 speed;
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    speed = heading->speed;
                } else {
                    speed = ((ExplosiveShot*)obj)->initialSpeed;
                }
                BuildYawPitchMatrix(yaw, pitch, &headingRot);
                Vu0::Q(self->launch.velocity) = Vu0::MulX(Vu0::Q(headingRot.r[0]), Vu0::Scalar(speed));
            } else {
                // Everything else is thrown in an arc that comes down on the target.
                // Bug: the heading's yaw has no effect; it is only compared with the target's.
                Vec4 delta;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
                    f32 yaw;
                    f32 directYaw = ArctangentOfRatio(delta.y, delta.x);
                    GetObjectPoolHeadingYaw(heading, &yaw, self->launchFrame);
                    directYaw = WrapAngle(directYaw);
                    AreFloatsNearlyEqual(directYaw, WrapAngle(yaw), 0.0001f);
                }
                if (heading->flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
                    f32 launchPitch;
                    GetObjectPoolHeadingPitch(heading, &launchPitch, self->launchFrame);
                    ComputePoolLaunchVelocity(launchPitch, &launchPos, &aimPoint, &self->launch.velocity,
                                                   (Collider*)obj);
                } else if (heading->flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    ComputeLaunchVelocityForSpeed(heading->speed, &launchPos, &aimPoint, &self->launch.velocity,
                                                 (Collider*)obj);
                } else {
                    ComputeLaunchVelocityForPitch(0.5f, &launchPos, &aimPoint, &self->launch.velocity, (Collider*)obj);
                }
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
            PlacedObject* frame = self->target.frameObject;
            Vec4* point;
            if (frame || !self->target.aimSpot) {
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

    // A guard thrown into the level tumbles in as if it had been hit.
    if (IsObjectOfKind(obj, CLASS_AGENT)) {
        ChangeAgentState((Agent*)obj, AGENT_STATE_HURT, NULL);
        if (IsObjectOfKind(obj, CLASS_CONE_GUARD)) {
            ((ConeGuard*)obj)->launched = 1;
        }
    }

    PlacedObject** launched = &obj;
    TriggerScriptEvent(self, SCRIPT_EVENT_LAUNCHED, 1, &launched);
    ClearObjectPoolChoice(self);
    return 1;
}

// Drops the pool's choice.
void ClearObjectPoolChoice(ObjectPool* self)
{
    self->chosenObject = NULL;
    if (self->share && self->share->shared != 0) {
        self->share->chosenPose = NULL;
    }
}

// Sets the launch record back to an empty one.
void ResetObjectPoolLaunch(ObjectPool* self)
{
    ObjectPoolLaunch* launch = &self->launch;
    FillMemory(launch, 0, sizeof(ObjectPoolLaunch));
    launch->rot = g_identityMatrix;
}

// Sets the target record back to an empty one.
// Bug: unlike InitObjectPool it leaves the lead time limited to 0.
void ResetObjectPoolTarget(ObjectPool* self)
{
    FillMemory(&self->target, 0, sizeof(ObjectPoolTarget));
    self->target.reachCurve.Set(0.0f, 1.0f, 0.0f);
    self->target.reachRange.hi = OBJECT_POOL_MAX_REACH;
    self->target.reachRange.lo = 0.0f;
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

// Finds the point a target record aims at from the launch point, in a frame (the world's when null).
void ComputeObjectPoolTargetPoint(ObjectPoolTarget* self, Vec4* launchPoint, Vec4* out, PlacedObject* frame)
{
    Vec4 targetPos;
    Mat3 targetRot;
    Vec4 framePos;
    Mat3 frameRot;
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
        return;
    case OBJECT_POOL_AIM_MODE_LEAD:
    case OBJECT_POOL_AIM_MODE_HOMING: {
        TransformPointBetweenFrames(targetFrame, NULL, localPoint, &targetPos);
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(*launchPoint))));
        f32 lead = self->leadTime.Limit(self->leadCurve.Eval(distance));
        ComputeObjectFrameAhead(targetFrame, NULL, lead, &targetPos, &targetRot, NULL, NULL);
        Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(targetRot, Vu0::Q(*localPoint)), Vu0::Q(targetPos));
        if (frame) {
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
        *out = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
    } else if (self->placedObject) {
        TransformRotationBetweenFrames(NULL, frame, &self->placedObject->worldRot, &rot);
        *out = ArctangentOfRatio(rot.r[0].y, rot.r[0].x);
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
        u128 forward = Vu0::Q(rot.r[0]);
        *out = ArctangentOfRatio(rot.r[0].z, Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(forward, forward))));
    } else {
        *out = self->pitch;
    }
}
