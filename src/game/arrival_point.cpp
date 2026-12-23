// SPDX-License-Identifier: CC0-1.0
// The arrival points (transform_object.h): where the player comes into a level, and what happens then.
#include "common.h"
#include "animation.h"
#include "class_id.h"
#include "level_exit.h"
#include "object_finder.h"
#include "scalar_math.h"
#include "screen_fade.h"
#include "player.h"
#include "transform_object.h"
#include "vu0.h"
#include "world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/object_finder.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/transform_object.h"
#include "functions/arrival_point.h"
#include "functions/level_exit.h"
#include "functions/animation.h"
#include "functions/object_loading.h"
#include "functions/screen_fade.h"
#include "functions/switch.h"
#include "functions/controllable.h"
#include "functions/world.h"

// The most objects of a class looked at in a level (GatherObjectsOfClass).
#define GATHER_CAPACITY 64

// Finds the arrival point the player comes to: the object with the id under the one with the scope id, or an
// arrival point that has it as its arrivalId. Without either it is the level's map arrival when he comes by the
// map, or its fallback one.
ArrivalPoint* FindArrivalPoint(s32 id, s32 scopeId)
{
    ArrivalPoint* found = NULL;
    if (id != OBJECT_ID_NONE) {
        BaseObject* scope = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED,
                                                scopeId, NULL);
        found = (ArrivalPoint*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, id,
                                                   scope);
    }
    if (!found) {
        ArrivalPoint* points[GATHER_CAPACITY];
        ArrivalPoint* fallback = NULL;
        ArrivalPoint* mapArrival = NULL;
        // Bug: the capacity passed is the array's size in bytes, so more than GATHER_CAPACITY arrival points
        // in a level are written past its end.
        s32 count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_ARRIVAL_POINT,
                                         NULL, sizeof(points), points);
        count = MinInt(count, GATHER_CAPACITY);
        for (s32 i = 0; i < count; i++) {
            ArrivalPoint* point = points[i];
            if (id != OBJECT_ID_NONE && id == point->arrivalId) {
                found = point;
                break;
            }
            if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE && g_screenFade.style == SCREEN_FADE_STYLE_MAP
                && point->isMapArrival != 0) {
                mapArrival = point;
            }
            if (point->isFallback != 0) {
                fallback = point;
            }
        }
        if (!found) {
            found = mapArrival;
        }
        if (!found) {
            found = fallback;
        }
    }
    return found;
}

void LoadArrivalPoint(ArrivalPoint* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
    self->animationCount = ReadStreamS16(stream);
    self->animations = (Animation**)AllocateFrontMemory(self->animationCount * sizeof(Animation*));
    for (s32 i = 0; i < self->animationCount; i++) {
        s32 classId = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptId = ReadStreamS16(stream);
        BaseObject* animation = CreateObject(classId, self->world, NULL, id, scriptId);
        self->animations[i] = (Animation*)animation;
        animation->desc->load(animation, stream);
    }
    SkipStreamString(stream);
    self->removedObjectCount = ReadStreamS16(stream);
    self->removedObjectIds = (s32*)AllocateFrontMemory(self->removedObjectCount * sizeof(s32));
    for (s32 i = 0; i < self->removedObjectCount; i++) {
        self->removedObjectIds[i] = ReadStreamS16(stream);
    }
}

void CopyArrivalPoint(ArrivalPoint* self, ArrivalPoint* source)
{
    CopyObjectData(self, source);
    self->animations = (Animation**)AllocateFrontMemory(self->animationCount * sizeof(Animation*));
    for (s32 i = 0; i < self->animationCount; i++) {
        self->animations[i] = (Animation*)CreateObjectCopy(source->animations[i], self->world, NULL);
    }
}

void StartArrivalPoint(ArrivalPoint* self)
{
    StartObject(self);
    for (s32 i = 0; i < self->animationCount; i++) {
        Animation* animation = self->animations[i];
        animation->desc->reparent(animation, self->parent);
        StartAndDetachObject(animation);
    }
}

// How far behind the arrival point the camera stands when there is no player.
#define ARRIVAL_CAMERA_DISTANCE 300.0f

// Puts the player at an arrival point, facing as it does, plays its animations and has the level as it should be
// when he comes: its walkers' states, the objects it removes, and the exits, which must not take him until he has
// left them. The camera is put behind him. Without a player only the camera goes there.
void PlacePlayerAtArrivalPoint(ArrivalPoint* self)
{
    Vec4 pos;
    Mat3 rot;
    Controllable* player = GetCurrentControllable();
    GetObjectWorldPosition(self, &pos);
    GetObjectWorldRotation(self, &rot);
    if (!player) {
        Vec4 cameraPos;
        Vu0::Q(cameraPos) = Vu0::MulAddX(Vu0::Q(pos), Vu0::Q(rot.r[0]), Vu0::Scalar(-ARRIVAL_CAMERA_DISTANCE));
        PlaceCameraLookingAt(g_camera, &cameraPos, &pos);
        SnapCamera(g_camera, NULL);
        return;
    }
    player->descriptor()->setRotation(player, &rot);
    PlaceColliderClearOfContacts(player, &pos, &g_unitZVector);
    player->descriptor()->setVelocity(player, &self->arrivalVelocity);
    player->descriptor()->setSpin(player, &g_zeroVector);
    ActivateControllable(player);
    for (s32 i = 0; i < self->animationCount; i++) {
        CreateAnimationPlayerForObject(self->animations[i], NULL, 0.0f, 1.0f, 0, NULL);
    }
    SendWalkersToTargets(self->world, self->walkerTargetCount, self->walkerTargets, self, 1);
    for (s32 i = 0; i < self->removedObjectCount; i++) {
        BaseObject* removed = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                  self->removedObjectIds[i], self);
        if (removed) {
            removed->desc->removeFromParent(removed);
        }
    }
    LevelExit* exits[GATHER_CAPACITY];
    s32 exitCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_LEVEL_EXIT,
                                         NULL, GATHER_CAPACITY, exits);
    exitCount = MinInt(exitCount, GATHER_CAPACITY);
    while (--exitCount >= 0) {
        if (exits[exitCount]->state != LEVEL_EXIT_STATE_FINISHED) {
            SetLevelExitState(exits[exitCount], LEVEL_EXIT_STATE_STARTED_INSIDE);
        }
    }
    if (player->colliderFlags & COLLIDER_FLAG_ACTIVE_CONTROLLABLE) {
        if (self->hasHeading != 0) {
            f32 heading = WrapAngle(ArctangentOfRatio(rot.r[0].y, rot.r[0].x) + self->headingOffset);
            SnapCamera(g_camera, &heading);
        } else {
            SnapCamera(g_camera, NULL);
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// Adds or changes a state the arrival sends a state walker to (SetWalkerTarget).
s32 SetArrivalPointWalkerTarget(ArrivalPoint* self, s32 isOn, s32 id, s32 key, s32 state)
{
    return SetWalkerTarget(self->walkerTargets, ARRIVAL_POINT_WALKER_TARGET_CAPACITY, &self->walkerTargetCount, isOn, id,
                           key, state);
}

void SetArrivalPointHeadingOffset(ArrivalPoint* self, f32 offset)
{
    self->headingOffset = offset;
    self->hasHeading = 1;
}

// Puts the player at the arrival point with these ids (FindArrivalPoint). In a level that has none he starts
// where the level data put him.
void PlacePlayerAtArrivalId(World* world, s32 id, s32 scopeId)
{
    ArrivalPoint* arrivalPoint = FindArrivalPoint(id, scopeId);
    if (arrivalPoint) {
        PlacePlayerAtArrivalPoint(arrivalPoint);
    } else if (!GetActiveControllable()) {
        Controllable* current = GetCurrentControllable();
        if (current) {
            ActivateControllable(current);
        }
    }
}
