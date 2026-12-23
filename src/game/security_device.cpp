// SPDX-License-Identifier: CC0-1.0
// The security devices that alarms are made of (SecurityDevice): the lasers (Laser), the searchlights
// (Searchlight) and the electronic floor sensors (FloorSensor).
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "object_event.h"
#include "player_state.h"
#include "game_progress.h"
#include "list_walk.h"
#include "faded_transform.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/explosive_hat.h"
#include "functions/player.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/security_device.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/visibility_area_tree.h"
#include "functions/effect_spawner.h"
#include "functions/placed_object.h"
#include "functions/camera.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "list_iter.h"
#include "security_device.h"
#include "controllable.h"
#include "world.h"
#include "camera.h"
#include "object_link.h"
#include "alarm.h"
#include "hit_request.h"
#include "vu0.h"
#include "path_curve.h"
#include "path_curve_object.h"
#include "pose_source.h"
#include "material.h"
#include "scalar_math.h"
#include "libm.h"
#include "level_data_ids.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// How often a laser traces its beams, in seconds.
#define LASER_TRACE_INTERVAL (1.0f / 30.0f)

// A shutdown within this time of the alarm being disabled keeps the device off.
#define ALARM_DISABLED_JUST_NOW 0.2f

// A searchlight's scale across at its thinnest, and the width of its beam.
#define SEARCHLIGHT_THINNEST 0.1f
#define SEARCHLIGHT_ZAP_WIDTH 10.0f
// The key of the searchlight's aim during the zap, above that of what else moves it.
#define SEARCHLIGHT_ZAP_AIM_KEY 4

ObjectLink g_laserLinks[] = {
    { OBJECT_LINK_OPTIONAL, LASER_IDLE_BEAM_ID, offsetof(Laser, idleBeamObject) },
    { OBJECT_LINK_OPTIONAL, LASER_ALARM_BEAM_ID, offsetof(Laser, alarmBeamObject) },
};

// Set when a laser has come or gone, so that the traces of the others are spread again (StaggerLaserTraces).
s32 g_laserStaggerDirty = 0;

ObjectLink g_searchlightLinks[] = {
    { OBJECT_LINK_OPTIONAL, SEARCHLIGHT_ALARM_MODEL_ID, offsetof(Searchlight, alarmModel) },
    { OBJECT_LINK_OPTIONAL, SEARCHLIGHT_ZAP_BEAM_ID, offsetof(Searchlight, zapBeamObject) },
};

void InitSecurityDevice(SecurityDevice* self)
{
    InitCollider(self);
    self->alarmMode = SECURITY_ALARM_MODE_IDLE;
    self->state = SECURITY_DEVICE_STATE_NONE;
}

void SetSecurityDeviceAlarm(SecurityDevice* self, Alarm* alarm)
{
    self->alarm = alarm;
}

// Changes the device's state. Tripping sets the alarm sounding, which at once switches every one of its devices, this
// one too, to alarm mode; when that changes this device's state, the new state is kept.
void EnterSecurityDeviceState(SecurityDevice* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    if (self->state == SECURITY_DEVICE_STATE_ARMED && state == SECURITY_DEVICE_STATE_TRIPPED) {
        if (self->alarm) {
            SetAlarmStateFromMessage(self->alarm, ALARM_MESSAGE_SOUND);
            if (self->state != SECURITY_DEVICE_STATE_ARMED) {
                state = self->state;
            }
        }
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

s32 DoesSecurityDeviceAcceptObject(SecurityDevice* self, BaseObject* object)
{
    if (self->acceptsAll != 0) {
        return 1;
    }
    if (DoesSecurityDeviceIgnoreObject(self, object)) {
        return 0;
    }
    for (s32 i = 0; i < self->acceptedObjectIds.count; i++) {
        if (MatchesObjectId(object, self->acceptedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->acceptedClassIds.count; i++) {
        if (IsObjectOfKind(object, self->acceptedClassIds.items[i])) {
            return 1;
        }
    }
    return 0;
}

s32 DoesSecurityDeviceIgnoreObject(SecurityDevice* self, BaseObject* object)
{
    for (s32 i = 0; i < self->excludedObjectIds.count; i++) {
        if (MatchesObjectId(object, self->excludedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->excludedClassIds.count; i++) {
        if (IsObjectOfKind(object, self->excludedClassIds.items[i])) {
            return 1;
        }
    }
    return 0;
}

// Whether an object is the only thing the device accepts.
s32 IsSoleAcceptedObject(SecurityDevice* self, BaseObject* object)
{
    if (!object) {
        return 0;
    }
    if (self->acceptsAll == 0 && self->acceptedObjectIds.count == 1 && self->acceptedClassIds.count == 0
        && MatchesObjectId(object, self->acceptedObjectIds.items[0]) != 0) {
        return 1;
    }
    return 0;
}

// Stops the track the device rides once it has hurt Sly, until he has recovered (UpdateSecurityDevice).
void HoldSecurityDeviceTrack(SecurityDevice* self)
{
    AnimationPlayer* track = FindDrivingAnimationPlayer(self);

    if (track) {
        self->heldTrackSpeed = track->speed;
        track->speed = 0.0f;
        self->heldTrack = track;
    }
}

void UpdateSecurityDevice(SecurityDevice* self, f32 dt)
{
    UpdateCollider(self, dt);
    AnimationPlayer* track = self->heldTrack;
    if (track) {
        Player* player = g_player;
        if (player && player->state != PLAYER_STATE_HURT) {
            track->speed = self->heldTrackSpeed;
            self->heldTrack = NULL;
            self->heldTrackSpeed = 0.0f;
        }
    }
}

static inline void AddToIdList(ObjectIdList* list, s32 id)
{
    u32 count = list->count;
    if (count < ARRAY_COUNT(list->items)) {
        list->items[count] = id;
        list->count = count + 1;
    }
}

void AddSecurityDeviceAcceptedObjectId(SecurityDevice* self, s32 id)
{
    AddToIdList(&self->acceptedObjectIds, id);
}

void AddSecurityDeviceExcludedObjectId(SecurityDevice* self, s32 id)
{
    AddToIdList(&self->excludedObjectIds, id);
}

void AddSecurityDeviceAcceptedClassId(SecurityDevice* self, s32 classId)
{
    AddToIdList(&self->acceptedClassIds, classId);
}

void AddSecurityDeviceExcludedClassId(SecurityDevice* self, u32 classId)
{
    AddToIdList(&self->excludedClassIds, classId);
}

void InitLaser(Laser* self)
{
    InitSecurityDevice(self);
    self->fade = 1.0f;
}

void LoadLaser(Laser* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_laserLinks), g_laserLinks);
}

// Makes each straight path curve under the laser a beam and each effect spawner a cut effect of the first
// beam. The beams reach further than the laser's own model, so its bounds and its parents' grow with them.
void PostLoadLaser(Laser* self)
{
    ListFrame frame;
    Vec4 point;
    PostLoadPlacedObject(self);
    BeginListWalk(&frame, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&frame))) {
        if (IsObjectOfKind(child, CLASS_PATH_CURVE_OBJECT)) {
            if ((u32)self->beamCount < ARRAY_COUNT(self->beams)) {
                PathCurve* curve = ((PathCurveObject*)child)->curve;
                if (curve->kind == 0) {
                    s32 index = self->beamCount++;
                    self->beams[index].curveObject = (PathCurveObject*)child;
                    self->beams[index].fullLength = curve->lengths[curve->count - 1];
                    s32 widest = self->maxBeamPoints;
                    if (curve->count >= widest) {
                        widest = curve->count;
                    }
                    self->maxBeamPoints = widest;
                    for (s32 i = 0; i < curve->count; i++) {
                        TransformPointBetweenFrames(self, NULL, &curve->points[i], &point);
                        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(point))));
                        if (self->boundRadius < distance) {
                            self->boundRadius = distance;
                        }
                    }
                }
            }
        } else if (IsObjectOfKind(child, CLASS_EFFECT_SPAWNER)) {
            if ((u32)self->beams[0].cutEffectCount < LASER_CUT_EFFECT_CAPACITY) {
                LaserCutEffect* entry = &self->beams[0].cutEffects[self->beams[0].cutEffectCount++];
                entry->spawner = (EffectSpawner*)child;
                entry->needsLockedBody = child->id == LASER_LOCKED_BODY_SPAWNER_ID;
                StopEffectSpawner((EffectSpawner*)child);
            }
        }
    }
    if (self->visibilityMaskMode != PLACED_VISIBILITY_MASK_QUERIED) {
        FindVisibilityAreasOfSphere(self->world->visibilityAreaTree, self->boundRadius, &self->worldPos, &self->visibilityMask);
    }
    PlacedObject* object = self;
    if (object->parent) {
        do {
            f32 reach = Vu0::ToFloat(Vu0::Length(Vu0::Q(object->pos))) + object->boundRadius;
            PlacedObject* parent = object->parent;
            if (reach <= parent->boundRadius) {
                break;
            }
            parent->boundRadius = reach;
            if (parent->visibilityMaskMode != PLACED_VISIBILITY_MASK_QUERIED) {
                FindVisibilityAreasOfSphere(parent->world->visibilityAreaTree, reach, &parent->worldPos, &parent->visibilityMask);
            }
            object = object->parent;
        } while (object->parent);
    }
    EndListWalk(&frame);
}

// Starts the laser: every beam after the first gets its own copies of the first beam's cut effects.
void StartLaser(Laser* self)
{
    LaserBeam* first = &self->beams[0];
    StartPlacedObject(self);
    for (s32 i = 0; i < self->beamCount; i++) {
        LaserBeam* beam = &self->beams[i];
        BaseObject* curveObject = beam->curveObject;
        curveObject->desc->removeFromParent(curveObject);
        if (i != 0) {
            for (s32 j = 0; j < first->cutEffectCount; j++) {
                LaserCutEffect* source = &first->cutEffects[j];
                LaserCutEffect* copy = &beam->cutEffects[j];
                BaseObject* spawner = CreateObjectCopy(source->spawner, self->world, self);
                copy->spawner = (EffectSpawner*)spawner;
                if (spawner->desc->postLoad) {
                    spawner->desc->postLoad(spawner);
                }
                spawner = copy->spawner;
                spawner->desc->start(spawner);
                copy->needsLockedBody = source->needsLockedBody;
            }
            beam->cutEffectCount = first->cutEffectCount;
        }
    }
    self->watchesPlayerOnly = IsSoleAcceptedObject(self, g_player);
    self->descriptor()->enterState(self, self->initialState);
}

// Spreads the traces of the lasers in use evenly over one interval, so that they do not all fall in one
// frame.
void StaggerLaserTraces()
{
    ListFrame frame;
    s32 count = 0;
    Laser* laser = (Laser*)g_currentWorld->lasers.head;
    while (laser) {
        if (laser->state != SECURITY_DEVICE_STATE_OFF) {
            count++;
        }
        laser = (Laser*)laser->laserLink.next;
    }
    if (count != 0) {
        s32 index = 0;
        laser = (Laser*)g_currentWorld->lasers.head;
        while (laser) {
            if (laser->state != SECURITY_DEVICE_STATE_OFF) {
                laser->nextTraceTime = g_gameClock.time + (LASER_TRACE_INTERVAL / (f32)count) * (f32)index;
                index++;
            }
            laser = (Laser*)laser->laserLink.next;
        }
    }
    g_laserStaggerDirty = 0;
}

// Lets the device's class look for what trips it.
static inline void ChooseNextDeviceState(SecurityDevice* self, s32* state)
{
    if (self->descriptor()->chooseNextState) {
        self->descriptor()->chooseNextState(self, state);
    }
}

void UpdateLaser(Laser* self, f32 dt)
{
    UpdateSecurityDevice(self, dt);
    self->fade = ClampBetween(self->fade + dt * self->fadeRate, 0.0f, 1.0f);
    if (g_laserStaggerDirty) {
        StaggerLaserTraces();
    }
    s32 state = self->state;
    switch (state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_TRIPPED:
        state = SECURITY_DEVICE_STATE_ENDING;
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            if (self->alarmMode == SECURITY_ALARM_MODE_IDLE) {
                state = SECURITY_DEVICE_STATE_OFF;
                break;
            }
            if (self->alarmMode != SECURITY_ALARM_MODE_SOUNDING) {
                break;
            }
            state = SECURITY_DEVICE_STATE_ALARM_BEGIN;
            ChooseNextDeviceState(self, &state);
            break;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ALARM_ARMED;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->alarmEndDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_OFF;
        } else {
            ChooseNextDeviceState(self, &state);
        }
        break;
    case SECURITY_DEVICE_STATE_OFF:
        break;
    }
    self->descriptor()->enterState(self, state);
}

// Freezes or unfreezes the laser. A frozen one does not count when the traces are spread.
void SetLaserFrozen(Laser* self, s32 frozen)
{
    SetColliderFrozen(self, frozen);
    if (frozen != 0) {
        if (self->inList != 0) {
            RemoveFromList(&self->world->lasers, self);
            self->inList = 0;
        }
    } else {
        AppendToList(&self->world->lasers, self);
        self->inList = 1;
    }
    g_laserStaggerDirty = 1;
}

void DrawLaser(Laser* self, Camera* camera, FadedTransform* transform)
{
    DrawCollider(self, camera, transform);
    s32 state = self->state;
    if (state == SECURITY_DEVICE_STATE_OFF || state < 0) {
        return;
    }
    PlacedObject* beamObject;
    if (state < SECURITY_DEVICE_STATE_ALARM_BEGIN) {
        beamObject = self->idleBeamObject;
    } else if (state < SECURITY_DEVICE_STATE_OFF) {
        beamObject = self->alarmBeamObject;
    } else {
        return;
    }
    if (!beamObject) {
        beamObject = (PlacedObject*)self->world->keyedObjects[WORLD_KEYED_DEFAULT_BEAM];
        if (!beamObject) {
            return;
        }
    }
    PushBackMemoryMark();
    Vec4* points = (Vec4*)AllocateBackMemory(self->maxBeamPoints * sizeof(Vec4));
    for (s32 i = 0; i < self->beamCount; i++) {
        LaserBeam* beam = &self->beams[i];
        f32 drawnLength = 0.0f;
        PathCurve* curve = beam->curveObject->curve;
        s32 pointCount = curve->count;
        f32 reach = ComputeLaserBeamReach(self, beam);
        if (beam->cutBy) {
            s32 cutCount = beam->cutSegment + 2;
            if (cutCount < pointCount) {
                pointCount = cutCount;
            }
        }
        s32 k;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, NULL, &curve->points[k], &points[k]);
        }
        if (beam->cutBy) {
            points[beam->cutSegment + 1] = beam->cutPoint;
        }
        for (k = 0; k < pointCount - 1; k++) {
            u128 step = Vu0::Sub(Vu0::Q(points[k]), Vu0::Q(points[k + 1]));
            f32 segmentLength = Vu0::ToFloat(Vu0::Sqrt(Vu0::Dot(step, step)));
            f32 remaining = reach - drawnLength;
            if (remaining < segmentLength) {
                f32 t = remaining / segmentLength;
                u128 startWeight = Vu0::Scalar(1.0f - t);
                u128 start = Vu0::Q(points[k]);
                u128 endWeight = Vu0::Scalar(t);
                u128 end = Vu0::Q(points[k + 1]);
                Vu0::Q(points[k + 1]) = Vu0::MulXSum(start, startWeight, end, endWeight);
            }
            DrawBeamBetweenPoints(beamObject, camera, &points[k], &points[k + 1], 1.0f, transform ? transform->outerFade : 1.0f);
            drawnLength += segmentLength;
            if (reach < drawnLength) {
                break;
            }
        }
        switch (self->state) {
        case SECURITY_DEVICE_STATE_BEGIN:
        case SECURITY_DEVICE_STATE_ARMED:
        case SECURITY_DEVICE_STATE_TRIPPED:
        case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        case SECURITY_DEVICE_STATE_ALARM_ARMED:
        case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
            beam->drawnLength = drawnLength;
            break;
        }
    }
    PopBackMemoryMark();
}

// Whether Sly can turn invisible in this world.
static inline s32 IsInvisibilityUsable()
{
    return (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) != 0;
}

s32 CanColliderCutLaser(SecurityDevice* self, Collider* collider)
{
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0 || collider->root == self->root
        || DoesSecurityDeviceIgnoreObject(self, collider)) {
        return 0;
    }
    if (collider == g_player && ((Player*)collider)->state == PLAYER_STATE_CONTEXT
        && ((Player*)collider)->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
        if (IsInvisibilityUsable()) {
            return 0;
        }
    }
    return (collider->flags & PLACED_FLAG_HIDDEN) == 0;
}

// Looks for the nearest object that cuts each beam, every LASER_TRACE_INTERVAL. A laser that only Sly trips looks
// at him alone, and not at all at a beam the camera does not see. A cut beam ends at the object; one Sly
// cuts in alarm mode burns him.
void TraceLaserBeams(Laser* self, s32* state)
{
    ColliderSpan span;
    Vec4 start;
    Vec4 end;
    Vec4 middle;
    if (g_gameClock.time < self->nextTraceTime) {
        return;
    }
    self->nextTraceTime = g_gameClock.time + LASER_TRACE_INTERVAL;
    PushBackMemoryMark();
    Vec4* points = (Vec4*)AllocateBackMemory(self->maxBeamPoints * sizeof(Vec4));
    for (s32 i = 0; i < self->beamCount; i++) {
        LaserBeam* beam = &self->beams[i];
        f32 walkedLength = 0.0f;
        s32 k;
        s32 cutInAlarm = 0;
        f32 reach = ComputeLaserBeamReach(self, beam);
        PathCurve* curve = beam->curveObject->curve;
        s32 pointCount = curve->count;
        beam->cutBy = NULL;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, NULL, &curve->points[k], &points[k]);
        }
        for (k = 0; k < pointCount - 1; k++) {
            s32 searchAround = 1;
            Collider* hit = NULL;
            start = points[k];
            end = points[k + 1];
            Vu0::Q(middle) = Vu0::MulXSum(Vu0::Q(start), Vu0::Scalar(0.5f), Vu0::Q(end), Vu0::Scalar(0.5f));
            f32 segmentLength = Vu0::Distance(start, end);
            f32 radius = segmentLength * 0.5f;
            if (self->watchesPlayerOnly != 0) {
                Camera* camera = g_camera;
                u128 ones = Vu0::Ones();
                u128 fromCamera = Vu0::Sub(Vu0::Q(middle), Vu0::Q(camera->position));
                u32 outside = Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]),
                                              Vu0::Q(camera->planes[2]), fromCamera, ones, Vu0::Scalar(radius))
                    ^ CAMERA_ALL_PLANES_INSIDE;
                searchAround = outside == 0;
                if (searchAround && g_player && self->testsPlayerAlone == 1) {
                    if (g_player->state != PLAYER_STATE_CONTEXT
                        || g_player->contextMode != PLAYER_CONTEXT_MODE_INVISIBLE || !IsInvisibilityUsable()) {
                        hit = FindFirstColliderOnSegment(0, &start, &end, 1, (Collider**)&g_player, &span);
                        searchAround = 0;
                    }
                }
            }
            if (searchAround) {
                s32 count;
                Collider** list;
                PushBackMemoryMark();
                GatherCollidersInSphere(self->world, NULL, radius, &middle, (ColliderFilterFn)CanColliderCutLaser,
                                        self, &count, &list);
                hit = FindFirstColliderOnSegment(0, &start, &end, count, list, &span);
                PopBackMemoryMark();
            }
            if (hit) {
                if (walkedLength + Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(start),
                                                                     Vu0::Vec::Of(span.point[0])))) < reach) {
                    beam->cutPoint = span.point[0];
                    beam->cutSegment = k;
                    beam->cutBy = hit;
                    if (*state < SECURITY_DEVICE_STATE_OFF) {
                        cutInAlarm = *state >= SECURITY_DEVICE_STATE_ALARM_BEGIN;
                    }
                    if (DoesSecurityDeviceAcceptObject(self, hit)) {
                        switch (*state) {
                        case SECURITY_DEVICE_STATE_ARMED:
                            *state = SECURITY_DEVICE_STATE_TRIPPED;
                            break;
                        case SECURITY_DEVICE_STATE_ALARM_ARMED:
                            *state = SECURITY_DEVICE_STATE_ALARM_TRIPPED;
                            // fall through
                        case SECURITY_DEVICE_STATE_ALARM_BEGIN:
                        case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
                        case SECURITY_DEVICE_STATE_ALARM_ENDING:
                            if (*state == SECURITY_DEVICE_STATE_ALARM_TRIPPED && hit == g_player) {
                                HitRequest burn;
                                InitHitRequest(&burn, HIT_KIND_BURN, self);
                                if (g_player->descriptor()->applyHit(g_player, &burn) != 0) {
                                    HoldSecurityDeviceTrack(self);
                                }
                            }
                            break;
                        }
                        self->descriptor()->enterState(self, *state);
                    }
                    break;
                }
            }
            walkedLength += segmentLength;
            if (reach < walkedLength) {
                break;
            }
        }
        for (s32 j = 0; j < beam->cutEffectCount; j++) {
            LaserCutEffect* entry = &beam->cutEffects[j];
            Collider* hit;
            if (cutInAlarm && (hit = beam->cutBy)
                && ((hit->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) != 0 || entry->needsLockedBody == 0)) {
                SpawnSettings* settings = GetEffectSpawnerSettings(entry->spawner, 1);
                settings->shape.direction = span.normal[0];
                TransformPointBetweenFrames(NULL, self, &span.point[0], &start);
                PlacedObject* spawner = entry->spawner;
                spawner->descriptor()->setPosition(spawner, &start);
                ResumeEffectSpawner(entry->spawner);
            } else {
                StopEffectSpawner(entry->spawner);
            }
        }
    }
    PopBackMemoryMark();
}

void SetLaserAlarmMode(Laser* self, s32 alarmMode)
{
    s32 state = SECURITY_DEVICE_STATE_ALARM_ARMED;
    self->alarmMode = alarmMode;
    if (alarmMode == SECURITY_ALARM_MODE_IDLE) {
        state = SECURITY_DEVICE_STATE_ARMED;
    }
    self->descriptor()->enterState(self, state);
}

void ShutDownLaser(Laser* self)
{
    if (self->state == SECURITY_DEVICE_STATE_OFF) {
        return;
    }
    s32 state = SECURITY_DEVICE_STATE_ALARM_ENDING;
    if (self->alarmMode == SECURITY_ALARM_MODE_IDLE) {
        state = SECURITY_DEVICE_STATE_ENDING;
    }
    self->descriptor()->enterState(self, state);
}

// A laser that is on goes out first, and comes on again in alarm mode.
void SwitchLaserToAlarm(Laser* self)
{
    if (self->state < SECURITY_DEVICE_STATE_ENDING) {
        if (self->state >= SECURITY_DEVICE_STATE_BEGIN) {
            self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ENDING);
        }
    }
    self->alarmMode = SECURITY_ALARM_MODE_SOUNDING;
}

void EnterLaserState(Laser* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) {
        return;
    }
    if (oldState == SECURITY_DEVICE_STATE_NONE || oldState == SECURITY_DEVICE_STATE_OFF) {
        StartSoundEffect(SOUND_EFFECT_LASER_HUM, &self->sound, self, NULL, 1000.0f, 100.0f, 0.4f, 0.0f, 0.0f, NULL, NULL);
    }
    switch (state) {
    case SECURITY_DEVICE_STATE_ENDING:
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        for (s32 i = 0; i < self->beamCount; i++) {
            LaserBeam* beam = &self->beams[i];
            for (s32 j = 0; j < beam->cutEffectCount; j++) {
                StopEffectSpawner(beam->cutEffects[j].spawner);
            }
        }
        break;
    case SECURITY_DEVICE_STATE_OFF: {
        f32 endDuration;
        if (self->alarmMode == SECURITY_ALARM_MODE_IDLE) {
            endDuration = self->endDuration;
        } else {
            endDuration = self->alarmEndDuration;
        }
        // Bug: the fraction of a second is dropped.
        EndPlayingSound(self->sound, (s32)endDuration * 1000);
        self->desc->removeFromParent(self);
        g_laserStaggerDirty = 1;
        break;
    }
    }
    EnterSecurityDeviceState(self, state);
}

// Returns how far a beam reaches: it grows as the laser comes on and shrinks, from where it was last drawn to, as
// it goes out.
f32 ComputeLaserBeamReach(Laser* self, LaserBeam* beam)
{
    f32 length = beam->fullLength;
    f32 fraction;
    f32 endDuration;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_BEGIN: {
        f32 beginDuration = self->beginDuration;
        if (beginDuration == 0.0f) {
            fraction = self->fade;
        } else {
            fraction = ClampBetween((g_gameClock.time - self->stateStartTime) / beginDuration, 0.0f, self->fade);
        }
        break;
    }
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_TRIPPED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
        fraction = self->fade;
        break;
    case SECURITY_DEVICE_STATE_ENDING:
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        endDuration = self->alarmMode == SECURITY_ALARM_MODE_IDLE ? self->endDuration : self->alarmEndDuration;
        if (endDuration == 0.0f) {
            fraction = 0.0f;
        } else {
            fraction = ClampBetween(1.0f - (g_gameClock.time - self->stateStartTime) / endDuration, 0.0f, self->fade);
        }
        length = beam->drawnLength;
        break;
    case SECURITY_DEVICE_STATE_OFF:
        fraction = 0.0f;
        break;
    }
    return length * fraction;
}

void SetLaserFadeOutTime(Laser* self, f32 seconds)
{
    self->fadeRate = -1.0f / seconds;
}

void SetLaserFadeInTime(Laser* self, f32 seconds)
{
    self->fadeRate = 1.0f / seconds;
}

void InitSearchlight(Searchlight* self)
{
    InitSecurityDevice(self);
    self->zapStep = SEARCHLIGHT_ZAP_STEP_NONE;
}

void StartSearchlight(Searchlight* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_searchlightLinks), g_searchlightLinks);
    if (!self->alarmModel) {
        self->alarmModel = self;
    }
    if (!self->zapBeamObject) {
        self->zapBeamObject = (PlacedObject*)self->world->keyedObjects[WORLD_KEYED_DEFAULT_BEAM];
    }
    if (self->targetAimSource) {
        self->targetAimSource->nearKey = 0;
    }
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    self->descriptor()->enterState(self, self->initialState);
}

// Updates the searchlight. Tripped in alarm mode, the light shrinks, burns Sly while its beam reaches out to him,
// and grows back.
void UpdateSearchlight(Searchlight* self, f32 dt)
{
    s32 step;
    UpdateSecurityDevice(self, dt);
    s32 state = self->state;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_TRIPPED:
        state = SECURITY_DEVICE_STATE_ENDING;
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ALARM_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        if (self->descriptor()->chooseNextState) {
            self->descriptor()->chooseNextState(self, &state);
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
        step = self->zapStep;
        switch (step) {
        case SEARCHLIGHT_ZAP_STEP_SHRINK:
            if (g_player && g_player->descriptor()->isImmuneToHit(g_player, HIT_KIND_BURN)) {
                step = SEARCHLIGHT_ZAP_STEP_GROW;
            } else if (self->shrinkDuration < g_gameClock.time - self->zapStepStartTime) {
                if (g_player) {
                    HitRequest burn;
                    InitHitRequest(&burn, HIT_KIND_BURN, self);
                    if (g_player->descriptor()->applyHit(g_player, &burn)) {
                        step = SEARCHLIGHT_ZAP_STEP_BEAM;
                        HoldSecurityDeviceTrack(self);
                    }
                } else {
                    step = SEARCHLIGHT_ZAP_STEP_BEAM;
                }
            }
            break;
        case SEARCHLIGHT_ZAP_STEP_BEAM:
            if (self->beamDuration < g_gameClock.time - self->zapStepStartTime) {
                step = SEARCHLIGHT_ZAP_STEP_GROW;
            }
            break;
        case SEARCHLIGHT_ZAP_STEP_GROW:
            if (self->growDuration < g_gameClock.time - self->zapStepStartTime) {
                step = SEARCHLIGHT_ZAP_STEP_NONE;
                state = SECURITY_DEVICE_STATE_ALARM_ARMED;
            }
            break;
        }
        EnterSearchlightZapStep(self, step);
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_OFF:
        if (self->keptOff == 0) {
            switch (self->alarmMode) {
            case SECURITY_ALARM_MODE_IDLE:
                state = SECURITY_DEVICE_STATE_BEGIN;
                break;
            case SECURITY_ALARM_MODE_SOUNDING:
                state = SECURITY_DEVICE_STATE_ALARM_BEGIN;
                break;
            }
        }
        break;
    }
    self->descriptor()->enterState(self, state);
}

void DrawSearchlight(Searchlight* self, Camera* camera, FadedTransform* transform)
{
    Vec4 scale;
    FadedTransform drawTransform;
    Collider* drawn;
    if (self->state != SECURITY_DEVICE_STATE_OFF) {
        BuildPlacedObjectTransform(self, transform, &drawTransform);
        switch (self->state) {
        case SECURITY_DEVICE_STATE_BEGIN:
        case SECURITY_DEVICE_STATE_ALARM_BEGIN: {
            f32 grown;
            if (self->beginDuration == 0.0f) {
                grown = 1.0f;
            } else {
                grown = ClampBetween((g_gameClock.time - self->stateStartTime) / self->beginDuration, 0.0f, 1.0f);
            }
            Vu0::Q(scale) = Vu0::Splat(grown);
            scale.x = 1.0f;
            break;
        }
        case SECURITY_DEVICE_STATE_ENDING:
        case SECURITY_DEVICE_STATE_ALARM_ENDING: {
            f32 left;
            if (self->endDuration == 0.0f) {
                left = 0.0f;
            } else {
                left = ClampBetween(1.0f - (g_gameClock.time - self->stateStartTime) / self->endDuration, 0.0f, 1.0f);
            }
            Vu0::Q(scale) = Vu0::Splat(left);
            scale.x = 1.0f;
            break;
        }
        case SECURITY_DEVICE_STATE_ARMED:
        case SECURITY_DEVICE_STATE_TRIPPED:
        case SECURITY_DEVICE_STATE_ALARM_ARMED:
            Vu0::Q(scale) = Vu0::Splat(1.0f);
            break;
        case SECURITY_DEVICE_STATE_ALARM_TRIPPED: {
            f32 width;
            scale.x = 1.0f;
            switch (self->zapStep) {
            case SEARCHLIGHT_ZAP_STEP_SHRINK:
                if (self->shrinkDuration == 0.0f) {
                    width = SEARCHLIGHT_THINNEST;
                } else {
                    width = 1.0f - (g_gameClock.time - self->zapStepStartTime) / self->shrinkDuration;
                    if (width < SEARCHLIGHT_THINNEST) {
                        width = SEARCHLIGHT_THINNEST;
                        scale.z = scale.y = width;
                        break;
                    }
                    width = ClampBetween(width, SEARCHLIGHT_THINNEST, 1.0f);
                }
                scale.z = scale.y = width;
                break;
            case SEARCHLIGHT_ZAP_STEP_BEAM:
                if (g_player && self->zapBeamObject) {
                    f32 reached;
                    if (self->beamDuration == 0.0f) {
                        reached = 1.0f;
                    } else {
                        reached = ClampBetween((g_gameClock.time - self->zapStepStartTime) / self->beamDuration, 0.0f, 1.0f);
                    }
                    Vec4 tail;
                    Vu0::Q(tail) = Vu0::MulXSum(Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - reached),
                                                Vu0::Q(g_player->worldPos), Vu0::Scalar(reached));
                    DrawBeamBetweenPoints(self->zapBeamObject, camera, &tail, &g_player->worldPos,
                                          SEARCHLIGHT_ZAP_WIDTH, drawTransform.outerFade);
                }
                width = SEARCHLIGHT_THINNEST;
                scale.z = scale.y = width;
                break;
            case SEARCHLIGHT_ZAP_STEP_GROW:
                if (self->growDuration == 0.0f) {
                    width = 1.0f;
                } else {
                    width = (g_gameClock.time - self->zapStepStartTime) / self->growDuration;
                    width = ClampBetween(width, SEARCHLIGHT_THINNEST, 1.0f);
                }
                scale.z = scale.y = width;
                break;
            }
            break;
        }
        }
        if (self->state >= 0) {
            if (self->state < SECURITY_DEVICE_STATE_ALARM_BEGIN) {
                drawn = self;
            } else if (self->state < SECURITY_DEVICE_STATE_OFF) {
                drawn = self->alarmModel;
            }
        }
        BuildScaledTransformMatrix(&self->worldPos, &self->worldRot, &scale, &drawTransform.matrix);
        drawn->descriptor()->queueModelParts(drawn, camera, &drawTransform);
    }
}

// The contact filter of a searchlight: its light touches nothing.
s32 TestSearchlightIgnoresContact()
{
    return 1;
}

s32 CanColliderBlockSearchlight(SecurityDevice* self, Collider* collider)
{
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0 || collider->root == GetActiveControllable()
        || collider->root == self->root || DoesSecurityDeviceIgnoreObject(self, collider)) {
        return 0;
    }
    return (collider->flags & PLACED_FLAG_HIDDEN) == 0;
}

// Trips the searchlight when Sly stands in its light with nothing in between. It does not see him
// invisible, nor in a barrel that stands still, nor along a wall unless he faces the light.
void SpotPlayerInSearchlight(SecurityDevice* self, s32* state)
{
    Vec4 toPlayer;
    Collider** list;
    s32 count;
    if (!g_player) {
        return;
    }
    if (g_player->descriptor()->isImmuneToHit(g_player, HIT_KIND_BURN) != 0) {
        return;
    }
    Player* player = g_player;
    if (!IsPointInsideCollider(self, &player->worldPos)) {
        return;
    }
    if (player == g_player && player->state == PLAYER_STATE_CONTEXT) {
        Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
        toPlayer.z = 0.0f;
        Vu0::Q(toPlayer) = Vu0::NormalizeOr(Vu0::Q(toPlayer), Vu0::Q(g_unitXVector));
        switch (g_player->contextMode) {
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            return;
        case PLAYER_CONTEXT_MODE_SNEAK:
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(toPlayer), Vu0::Q(g_player->worldRot.r[0]))) > 0.0f) {
                return;
            }
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(toPlayer), Vu0::Q(g_player->worldRot.r[0]))) < 0.0f) {
                return;
            }
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
            if (g_player->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
                return;
            }
            break;
        }
    }
    PushBackMemoryMark();
    // Bug: the box reaches from Sly to the root of the light's tree and not to the light, so it can miss what blocks it.
    GatherCollidersInBox(self->world, NULL, &player->worldPos, &self->root->worldPos,
                         (ColliderFilterFn)CanColliderBlockSearchlight, self, &count, &list);
    if (!FindFirstColliderOnSegment(NEAREST_SPAN_LEAVING, &self->worldPos, &player->worldPos, count, list, NULL)) {
        *state = self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_TRIPPED
                                                             : SECURITY_DEVICE_STATE_ALARM_TRIPPED;
    }
    PopBackMemoryMark();
}

void SetSearchlightAlarmMode(Searchlight* self, s32 alarmMode)
{
    s32 state = SECURITY_DEVICE_STATE_ALARM_ARMED;
    self->alarmMode = alarmMode;
    if (alarmMode == SECURITY_ALARM_MODE_IDLE) {
        state = SECURITY_DEVICE_STATE_ARMED;
    }
    self->descriptor()->enterState(self, state);
}

// Has the searchlight go out, for good when that is because the alarm was just disabled.
void ShutDownSearchlight(Searchlight* self)
{
    if (self->state != SECURITY_DEVICE_STATE_OFF) {
        self->descriptor()->enterState(self, self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ENDING
                                                                                         : SECURITY_DEVICE_STATE_ALARM_ENDING);
    }
    Alarm* alarm = self->alarm;
    if (alarm && alarm->state == ALARM_STATE_DISABLED) {
        if (fabsf(g_gameClock.time - alarm->stateTime) < ALARM_DISABLED_JUST_NOW) {
            self->keptOff = alarm->state;
        }
    }
}

// Switches the searchlight to alarm mode: it goes out first, and comes on again as an alarmed one.
void SwitchSearchlightToAlarm(Searchlight* self)
{
    if (self->alarmMode == SECURITY_ALARM_MODE_IDLE) {
        self->alarmMode = SECURITY_ALARM_MODE_SOUNDING;
        if (self->state != SECURITY_DEVICE_STATE_OFF) {
            self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ENDING);
        }
    }
}

void EnterSearchlightState(Searchlight* self, s32 state)
{
    if (self->state != state) {
        switch (self->state) {
        case SECURITY_DEVICE_STATE_NONE:
        case SECURITY_DEVICE_STATE_BEGIN:
        case SECURITY_DEVICE_STATE_ARMED:
        case SECURITY_DEVICE_STATE_TRIPPED:
        case SECURITY_DEVICE_STATE_ENDING:
        case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        case SECURITY_DEVICE_STATE_ALARM_ARMED:
        case SECURITY_DEVICE_STATE_ALARM_ENDING:
            break;
        case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
            EnterSearchlightZapStep(self, SEARCHLIGHT_ZAP_STEP_NONE);
            break;
        case SECURITY_DEVICE_STATE_OFF:
            self->keptOff = 0;
            break;
        }
        switch (state) {
        case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
            EnterSearchlightZapStep(self, SEARCHLIGHT_ZAP_STEP_SHRINK);
            break;
        case SECURITY_DEVICE_STATE_BEGIN:
        case SECURITY_DEVICE_STATE_ARMED:
        case SECURITY_DEVICE_STATE_TRIPPED:
        case SECURITY_DEVICE_STATE_ENDING:
        case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        case SECURITY_DEVICE_STATE_ALARM_ARMED:
        case SECURITY_DEVICE_STATE_ALARM_ENDING:
        case SECURITY_DEVICE_STATE_OFF:
            break;
        }
        EnterSecurityDeviceState(self, state);
    }
}

// Starts a step of the zap. The light is aimed at Sly from the start of the zap until it grows back.
void EnterSearchlightZapStep(Searchlight* self, s32 step)
{
    if (self->zapStep == step) {
        return;
    }
    switch (self->zapStep) {
    case SEARCHLIGHT_ZAP_STEP_NONE:
        break;
    case SEARCHLIGHT_ZAP_STEP_SHRINK:
        break;
    case SEARCHLIGHT_ZAP_STEP_BEAM:
        EndPlayingSound(self->sound, 0);
        break;
    case SEARCHLIGHT_ZAP_STEP_GROW:
        break;
    }
    switch (step) {
    case SEARCHLIGHT_ZAP_STEP_NONE:
        break;
    case SEARCHLIGHT_ZAP_STEP_SHRINK:
        if (self->targetAimSource) {
            self->targetAimSource->nearKey = SEARCHLIGHT_ZAP_AIM_KEY;
        }
        break;
    case SEARCHLIGHT_ZAP_STEP_BEAM:
        StartSoundEffect(SOUND_EFFECT_SECURITY_SHOCK, &self->sound, NULL, NULL, SOUND_DEFAULT_FAR_RANGE,
                         SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
        break;
    case SEARCHLIGHT_ZAP_STEP_GROW:
        if (self->targetAimSource) {
            self->targetAimSource->nearKey = 0;
        }
        break;
    }
    self->zapStep = step;
    self->zapStepStartTime = g_gameClock.time;
}

void InitFloorSensor(FloorSensor* self)
{
    InitSecurityDevice(self);
    self->armedFrames.first = -1;
    self->armedFrames.last = -1;
    self->alarmFrames.first = -1;
    self->alarmFrames.last = -1;
    self->offFrames.first = -1;
    self->offFrames.last = -1;
    self->blinkFrame = -1;
}

void StartFloorSensor(FloorSensor* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        MaterialAnimator* animator = self->model.animators[i];
        if (animator->type == ANIMATOR_FRAME_RUN && animator->cursor.material) {
            self->frameAnimator = animator;
            break;
        }
    }
    self->descriptor()->enterState(self, self->initialState);
}

// Updates the sensor. One with a cycle of its own stays armed for a while, blinks out, stays off and comes on again.
void UpdateFloorSensor(FloorSensor* self, f32 dt)
{
    UpdateSecurityDevice(self, dt);
    s32 state = self->state;
    switch (state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ARMED:
        if (self->armedDuration >= 0.0f && self->armedDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ENDING;
            break;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ALARM_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        if (self->armedDuration >= 0.0f && self->armedDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ALARM_ENDING;
            break;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_OFF:
        if (self->keptOff == 0 && self->restartDelay < g_gameClock.time - self->stateStartTime) {
            switch (self->alarmMode) {
            case SECURITY_ALARM_MODE_IDLE:
                state = SECURITY_DEVICE_STATE_BEGIN;
                break;
            case SECURITY_ALARM_MODE_SOUNDING:
                state = SECURITY_DEVICE_STATE_ALARM_BEGIN;
                break;
            }
        }
        break;
    }
    self->descriptor()->enterState(self, state);
    SetFloorSensorFrame(self);
}

inline void InitTouchEvent(ObjectEvent* const ev, FloorSensor* sensor, Collider* toucher, const Vec4* velocity)
{
    FillMemory(ev, 0, sizeof(ObjectEvent));
    ev->target = toucher;
    ev->source = sensor;
    ev->pos = toucher->worldPos;
    ev->velocity = *velocity;
}

// Trips the sensor on a touch of this part by what it accepts. In alarm mode the touch shocks Sly, and hits
// anything else.
void DetectFloorSensorTouch(FloorSensor* self, s32* state)
{
    HitRequest shock;
    ObjectEvent touch;
    Collider* body = (Collider*)self->root;
    ContactRow* row = body->contacts->head;
    while (row) {
        BodyContact* contact = row->head;
        while (contact) {
            s32 side = body != contact->end[0].body;
            ContactEnd* other = &contact->end[1 - side];
            ContactEnd* own = &contact->end[side];
            Collider* toucher = other->body;
            if (own->part == self && DoesSecurityDeviceAcceptObject(self, toucher)) {
                if (self->tripped == 0) {
                    *state = self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_TRIPPED
                                                                         : SECURITY_DEVICE_STATE_ALARM_TRIPPED;
                }
                if (*state == SECURITY_DEVICE_STATE_ALARM_ARMED || *state == SECURITY_DEVICE_STATE_ALARM_TRIPPED) {
                    if (toucher == g_player) {
                        InitHitRequest(&shock, HIT_KIND_SHOCK, self);
                        if (g_player->descriptor()->applyHit(g_player, &shock) != 0) {
                            HoldSecurityDeviceTrack(self);
                        }
                    } else {
                        InitTouchEvent(&touch, self, toucher, &g_unitZVector);
                        DeliverObjectEvent(&touch, 0, NULL);
                    }
                }
            }
            contact = contact->next;
        }
        row = row->next;
    }
}

void SetFloorSensorAlarmMode(FloorSensor* self, s32 alarmMode)
{
    self->alarmMode = alarmMode;
    self->descriptor()->enterState(self, alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ARMED
                                                                               : SECURITY_DEVICE_STATE_ALARM_ARMED);
}

void ShutDownFloorSensor(FloorSensor* self)
{
    if (self->state != SECURITY_DEVICE_STATE_OFF) {
        self->descriptor()->enterState(self, self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ENDING
                                                                                         : SECURITY_DEVICE_STATE_ALARM_ENDING);
    }
    Alarm* alarm = self->alarm;
    if (alarm && alarm->state == ALARM_STATE_DISABLED) {
        if (fabsf(g_gameClock.time - alarm->stateTime) < ALARM_DISABLED_JUST_NOW) {
            self->keptOff = alarm->state;
        }
    }
}

// Switches the sensor to alarm mode: one without a cycle goes out first, and comes on again as an alarmed one.
void SwitchFloorSensorToAlarm(FloorSensor* self)
{
    self->alarmMode = SECURITY_ALARM_MODE_SOUNDING;
    if (self->armedDuration < 0.0f) {
        self->tripped = 0;
        switch (self->state) {
        case SECURITY_DEVICE_STATE_ARMED:
            self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ENDING);
            break;
        case SECURITY_DEVICE_STATE_ALARM_ARMED:
            self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ALARM_ENDING);
            break;
        }
    }
}

// Changes the sensor's state. A trip only marks it as tripped and ends its sound: it stays armed, and its time
// goes on.
void EnterFloorSensorState(FloorSensor* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    switch (self->state) {
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        EndPlayingSound(self->sound, 0);
        self->armedStartTime = self->stateStartTime;
        break;
    case SECURITY_DEVICE_STATE_OFF:
        self->keptOff = 0;
        self->tripped = 0;
        break;
    }
    switch (state) {
    case SECURITY_DEVICE_STATE_ARMED:
        StartSoundEffect(SOUND_EFFECT_FLOOR_SENSOR_ARMED, &self->sound, self, NULL, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, NULL,
                         NULL);
        break;
    case SECURITY_DEVICE_STATE_TRIPPED:
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
        self->tripped = 1;
        break;
    case SECURITY_DEVICE_STATE_ENDING:
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        break;
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        StartSoundEffect(SOUND_EFFECT_SECURITY_SHOCK, &self->sound, self, NULL, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, NULL,
                         NULL);
        break;
    }
    EnterSecurityDeviceState(self, state);
    if (self->tripped != 0 && (state == SECURITY_DEVICE_STATE_TRIPPED || state == SECURITY_DEVICE_STATE_ALARM_TRIPPED)) {
        self->state = (state == SECURITY_DEVICE_STATE_TRIPPED) ? SECURITY_DEVICE_STATE_ARMED : SECURITY_DEVICE_STATE_ALARM_ARMED;
        self->stateStartTime = self->armedStartTime;
    }
}

// Shows the frame of the sensor's state. Going out, it blinks between the armed frames and a frame of its
// own.
void SetFloorSensorFrame(FloorSensor* self)
{
    s32 first, last, mode, frame;
    f32 duration, start;

    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
    case SECURITY_DEVICE_STATE_OFF:
        first = self->offFrames.first;
        last = self->offFrames.last;
        duration = self->offFrames.duration;
        mode = self->offFrames.mode;
        start = self->stateStartTime;
        break;
    case SECURITY_DEVICE_STATE_ARMED:
        first = self->armedFrames.first;
        last = self->armedFrames.last;
        duration = self->armedFrames.duration;
        mode = self->armedFrames.mode;
        start = self->stateStartTime;
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        frame = (s32)((g_gameClock.time - self->stateStartTime) / (1.0f / self->blinkRate)) % 2;
        if (frame != 0) {
            first = self->armedFrames.first;
            last = self->armedFrames.last;
            duration = self->armedFrames.duration;
            mode = self->armedFrames.mode;
            start = self->armedStartTime;
        } else {
            first = self->blinkFrame;
            last = first;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        frame = (s32)((g_gameClock.time - self->stateStartTime) / (1.0f / self->blinkRate)) % 2;
        if (frame != 0) {
            first = self->alarmFrames.first;
            last = self->alarmFrames.last;
            duration = self->alarmFrames.duration;
            mode = self->alarmFrames.mode;
            start = self->armedStartTime;
        } else {
            first = self->blinkFrame;
            last = first;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        first = self->alarmFrames.first;
        last = self->alarmFrames.last;
        duration = self->alarmFrames.duration;
        mode = self->alarmFrames.mode;
        start = self->stateStartTime;
        break;
    }

    s32 count = last - first + 1;
    if (count == 1 || duration <= 0.0f) {
        frame = first;
    } else {
        switch (mode) {
        case FRAME_RANGE_MODE_LOOP:
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)count)) % count;
            break;
        case FRAME_RANGE_MODE_PING_PONG: {
            s32 period = count * 2 - 2;
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)period)) % period;
            if (frame >= count) {
                frame -= (frame - count + 1) * 2; // on the way back
            }
            break;
        }
        }
        frame += first;
    }
    SetCursorFrame(&self->frameAnimator->cursor, frame);
}
