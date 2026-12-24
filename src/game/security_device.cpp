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
#include "functions/activation_group.h"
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
#include "functions/alarm.h"
#include "functions/object_class.h"
#include "functions/camera.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "list_iter.h"
#include "security_device.h"
#include "player.h"
#include "player_control.h"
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
#include "normalize.h"
#include "libm.h"
#include "level_data_ids.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// How often a laser traces its beams, in seconds.
#define LASER_TRACE_INTERVAL (1.0f / 30.0f)

// The hum of a laser and the sounds of a floor sensor, armed or shocking.
#define LASER_HUM_FAR_RANGE 1000.0f
#define LASER_HUM_NEAR_RANGE 100.0f
#define LASER_HUM_VOLUME 0.4f
#define FLOOR_SENSOR_SOUND_FAR_RANGE 2000.0f
#define FLOOR_SENSOR_SOUND_NEAR_RANGE 500.0f

// A shutdown within this time of the alarm being disabled keeps the device off.
#define ALARM_DISABLED_JUST_NOW 0.2f

// A searchlight's scale across at its thinnest, and the width of its beam.
#define SEARCHLIGHT_THINNEST 0.1f
#define SEARCHLIGHT_ZAP_WIDTH 10.0f
// The key of the searchlight's aim during the zap; it is 0 otherwise.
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

// How long the device has been in its state.
static inline f32 GetTimeInState(SecurityDevice* self)
{
    return g_gameClock.time - self->stateStartTime;
}

// Lets the device's class look for what trips it.
static inline void ChooseNextDeviceState(SecurityDevice* self, s32* state)
{
    if (self->descriptor()->chooseNextState) {
        self->descriptor()->chooseNextState(self, state);
    }
}

// Sets the alarm mode and arms the device in it.
static inline void ArmSecurityDevice(SecurityDevice* self, s32 alarmMode)
{
    self->alarmMode = alarmMode;
    self->descriptor()->enterState(self, alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ARMED
                                                                               : SECURITY_DEVICE_STATE_ALARM_ARMED);
}

// Has a device that is not off yet go out.
static inline void PutOutSecurityDevice(SecurityDevice* self)
{
    if (self->state != SECURITY_DEVICE_STATE_OFF) {
        self->descriptor()->enterState(self, self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ENDING
                                                                                         : SECURITY_DEVICE_STATE_ALARM_ENDING);
    }
}

static inline void AddToIdList(ObjectIdList* list, s32 id)
{
    if (list->count < ARRAY_COUNT(list->items)) {
        list->items[list->count++] = id;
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

// Makes a polyline path curve a beam, and grows the laser's bounds to hold it.
static inline void AddLaserBeam(Laser* self, PathCurveObject* curveObject)
{
    Vec4 point;
    PathCurve* curve = curveObject->curve;
    if (curve->kind != PATH_CURVE_KIND_POLYLINE) {
        return;
    }
    s32 index = self->beamCount++;
    self->beams[index].curveObject = curveObject;
    self->beams[index].fullLength = curve->lengths[curve->count - 1];
    s32 widest = self->maxBeamPoints;
    if (curve->count >= widest) {
        widest = curve->count;
    }
    self->maxBeamPoints = widest;
    for (s32 i = 0; i < curve->count; i++) {
        TransformPointBetweenFrames(self, NULL, &curve->points[i], &point);
        f32 distance = Vu0::Distance(self->worldPos, point);
        if (self->boundRadius < distance) {
            self->boundRadius = distance;
        }
    }
}

// Grows the bounds of each parent in turn until one holds what is below it.
static inline void GrowParentBounds(PlacedObject* object)
{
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
}

// Makes each polyline path curve under the laser a beam and each effect spawner a cut effect of the first
// beam. The beams reach further than the laser's own model, so its bounds and its parents' grow with them.
void PostLoadLaser(Laser* self)
{
    ListFrame frame;
    PostLoadPlacedObject(self);
    BeginListWalk(&frame, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&frame))) {
        if (IsObjectOfKind(child, CLASS_PATH_CURVE_OBJECT)) {
            if (self->beamCount < ARRAY_COUNT(self->beams)) {
                AddLaserBeam(self, (PathCurveObject*)child);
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
    GrowParentBounds(self);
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
                copy->spawner = (EffectSpawner*)CreateObjectCopy(source->spawner, self->world, self);
                if (copy->spawner->desc->postLoad) {
                    copy->spawner->desc->postLoad(copy->spawner);
                }
                copy->spawner->desc->start(copy->spawner);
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
    Laser* laser;
    for (laser = (Laser*)g_currentWorld->lasers.head; laser; laser = laser->laserLink.next) {
        if (laser->state != SECURITY_DEVICE_STATE_OFF) {
            count++;
        }
    }
    if (count != 0) {
        s32 index = 0;
        for (laser = (Laser*)g_currentWorld->lasers.head; laser; laser = laser->laserLink.next) {
            if (laser->state != SECURITY_DEVICE_STATE_OFF) {
                laser->nextTraceTime = g_gameClock.time + (LASER_TRACE_INTERVAL / (f32)count) * (f32)index;
                index++;
            }
        }
    }
    g_laserStaggerDirty = 0;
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
        if (self->beginDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_TRIPPED:
        state = SECURITY_DEVICE_STATE_ENDING;
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < GetTimeInState(self)) {
            switch (self->alarmMode) {
            case SECURITY_ALARM_MODE_IDLE:
                state = SECURITY_DEVICE_STATE_OFF;
                break;
            case SECURITY_ALARM_MODE_SOUNDING:
                state = SECURITY_DEVICE_STATE_ALARM_BEGIN;
                ChooseNextDeviceState(self, &state);
                break;
            }
        } else {
            ChooseNextDeviceState(self, &state);
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < GetTimeInState(self)) {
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
        if (self->alarmEndDuration < GetTimeInState(self)) {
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
    if (self->state == SECURITY_DEVICE_STATE_OFF) {
        return;
    }
    PlacedObject* beamObject;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_TRIPPED:
    case SECURITY_DEVICE_STATE_ENDING:
        beamObject = self->idleBeamObject;
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        beamObject = self->alarmBeamObject;
        break;
    default:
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
            pointCount = MinInt(beam->cutSegment + 2, pointCount);
        }
        s32 k;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, NULL, &curve->points[k], &points[k]);
        }
        if (beam->cutBy) {
            points[beam->cutSegment + 1] = beam->cutPoint;
        }
        for (k = 0; k < pointCount - 1; k++) {
            f32 segmentLength = Vu0::Distance(points[k], points[k + 1]);
            f32 remaining = reach - drawnLength;
            if (remaining < segmentLength) {
                Vu0::V(points[k + 1]) = Vu0::PointBetweenAsVec(points[k], points[k + 1], remaining / segmentLength);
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
    if (collider->partUntouchable || collider->root == self->root
        || DoesSecurityDeviceIgnoreObject(self, collider)) {
        return 0;
    }
    if (collider == g_player && ((Player*)collider)->state == PLAYER_STATE_CONTEXT
        && ((Player*)collider)->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE && IsInvisibilityUsable()) {
        return 0;
    }
    return (collider->flags & PLACED_FLAG_HIDDEN) == 0;
}

// Looks for the nearest object that cuts each beam, every LASER_TRACE_INTERVAL. A laser that only Sly trips skips
// what the camera does not see of a beam, and with testsPlayerAlone it looks at him alone unless he is invisible.
// A cut beam ends at the object; one Sly cuts in alarm mode burns him.
void TraceLaserBeams(Laser* self, s32* state)
{
    ColliderSpan span;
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
            // What cuts the segment nearest to its start: Sly alone, or anything around it.
            s32 searchAround = 1;
            Collider* hit = NULL;
            Vec4 start = points[k];
            Vec4 end = points[k + 1];
            Vec4 middle;
            Vu0::Q(middle) = Vu0::PointBetween(start, end, 0.5f);
            f32 segmentLength = Vu0::Distance(start, end);
            f32 radius = segmentLength * 0.5f;
            if (self->watchesPlayerOnly != 0) {
                Camera* camera = g_camera;
                u128 fromCamera = Vu0::Sub(Vu0::Q(middle), Vu0::Q(camera->position));
                searchAround = IsSphereInFrustum(camera, fromCamera, radius);
                if (searchAround && g_player && self->testsPlayerAlone == 1
                    && (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_INVISIBLE
                        || !IsInvisibilityUsable())) {
                    hit = FindFirstColliderOnSegment(0, &start, &end, 1, (Collider**)&g_player, &span);
                    searchAround = 0;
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
            // A cut within the reach ends the beam there and trips the laser.
            if (hit && walkedLength + Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(start),
                                                                        Vu0::Vec::Of(span.point[0])))) < reach) {
                beam->cutPoint = span.point[0];
                beam->cutSegment = k;
                beam->cutBy = hit;
                switch (*state) {
                case SECURITY_DEVICE_STATE_ALARM_BEGIN:
                case SECURITY_DEVICE_STATE_ALARM_ARMED:
                case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
                case SECURITY_DEVICE_STATE_ALARM_ENDING:
                    cutInAlarm = 1;
                    break;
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
            walkedLength += segmentLength;
            if (reach < walkedLength) {
                break;
            }
        }
        // The cut effects play where something cuts the beam in alarm mode, and are off otherwise.
        for (s32 j = 0; j < beam->cutEffectCount; j++) {
            LaserCutEffect* entry = &beam->cutEffects[j];
            if (cutInAlarm && beam->cutBy
                && (beam->cutBy->lockedToBody || entry->needsLockedBody == 0)) {
                SpawnSettings* settings = GetEffectSpawnerSettings(entry->spawner, 1);
                settings->shape.direction = span.normal[0];
                Vec4 effectPos;
                TransformPointBetweenFrames(NULL, self, &span.point[0], &effectPos);
                PlacedObject* spawner = entry->spawner;
                spawner->descriptor()->setPosition(spawner, &effectPos);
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
    ArmSecurityDevice(self, alarmMode);
}

void ShutDownLaser(Laser* self)
{
    PutOutSecurityDevice(self);
}

// A laser that is on goes out first, and comes on again in alarm mode.
void SwitchLaserToAlarm(Laser* self)
{
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_TRIPPED:
        self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ENDING);
        break;
    }
    self->alarmMode = SECURITY_ALARM_MODE_SOUNDING;
}

// How long the laser takes to go out, which depends on its alarm mode.
static inline f32 GetLaserEndDuration(Laser* self)
{
    return self->alarmMode == SECURITY_ALARM_MODE_IDLE ? self->endDuration : self->alarmEndDuration;
}

void EnterLaserState(Laser* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) {
        return;
    }
    if (oldState == SECURITY_DEVICE_STATE_NONE || oldState == SECURITY_DEVICE_STATE_OFF) {
        StartSoundEffect(SOUND_EFFECT_LASER_HUM, &self->sound, self, NULL, LASER_HUM_FAR_RANGE, LASER_HUM_NEAR_RANGE,
                         LASER_HUM_VOLUME, 0.0f, 0.0f, NULL, NULL);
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
    case SECURITY_DEVICE_STATE_OFF:
        // Bug: the fraction of a second is dropped.
        EndPlayingSound(self->sound, (s32)GetLaserEndDuration(self) * 1000);
        self->desc->removeFromParent(self);
        g_laserStaggerDirty = 1;
        break;
    }
    EnterSecurityDeviceState(self, state);
}

// Returns how far a beam reaches: it grows as the laser comes on and shrinks, from where it was last drawn to, as
// it goes out.
f32 ComputeLaserBeamReach(Laser* self, LaserBeam* beam)
{
    f32 length = beam->fullLength;
    f32 fraction;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_BEGIN: {
        f32 beginDuration = self->beginDuration;
        if (beginDuration == 0.0f) {
            fraction = self->fade;
        } else {
            fraction = ClampBetween(GetTimeInState(self) / beginDuration, 0.0f, self->fade);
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
    case SECURITY_DEVICE_STATE_ALARM_ENDING: {
        // Bug: in a laser that goes out as the alarm sounds, SwitchLaserToAlarm has set the alarm mode already, so its
        // beams shrink within alarmEndDuration although it stays in this state for endDuration (UpdateLaser).
        f32 endDuration = GetLaserEndDuration(self);
        if (endDuration == 0.0f) {
            fraction = 0.0f;
        } else {
            fraction = ClampBetween(1.0f - GetTimeInState(self) / endDuration, 0.0f, self->fade);
        }
        length = beam->drawnLength;
        break;
    }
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

// How long the searchlight has been in its step of the zap.
static inline f32 GetTimeInZapStep(Searchlight* self)
{
    return g_gameClock.time - self->zapStepStartTime;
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
    self->partUntouchable = 1;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    self->descriptor()->enterState(self, self->initialState);
}

// Updates the searchlight. Tripped in alarm mode, the light shrinks, Sly is burned as a beam to him starts, whose
// end at the light then runs up to him, and the light grows back.
void UpdateSearchlight(Searchlight* self, f32 dt)
{
    UpdateSecurityDevice(self, dt);
    s32 state = self->state;
    switch (state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_TRIPPED:
        state = SECURITY_DEVICE_STATE_ENDING;
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ALARM_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        if (self->descriptor()->chooseNextState) {
            self->descriptor()->chooseNextState(self, &state);
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED: {
        s32 step = self->zapStep;
        switch (step) {
        case SEARCHLIGHT_ZAP_STEP_SHRINK:
            if (g_player && g_player->descriptor()->isImmuneToHit(g_player, HIT_KIND_BURN)) {
                step = SEARCHLIGHT_ZAP_STEP_GROW;
            } else if (self->shrinkDuration < GetTimeInZapStep(self)) {
                if (g_player) {
                    if (HitPlayer(HIT_KIND_BURN, self)) {
                        step = SEARCHLIGHT_ZAP_STEP_BEAM;
                        HoldSecurityDeviceTrack(self);
                    }
                } else {
                    step = SEARCHLIGHT_ZAP_STEP_BEAM;
                }
            }
            break;
        case SEARCHLIGHT_ZAP_STEP_BEAM:
            if (self->beamDuration < GetTimeInZapStep(self)) {
                step = SEARCHLIGHT_ZAP_STEP_GROW;
            }
            break;
        case SEARCHLIGHT_ZAP_STEP_GROW:
            if (self->growDuration < GetTimeInZapStep(self)) {
                step = SEARCHLIGHT_ZAP_STEP_NONE;
                state = SECURITY_DEVICE_STATE_ALARM_ARMED;
            }
            break;
        }
        EnterSearchlightZapStep(self, step);
        break;
    }
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->endDuration < GetTimeInState(self)) {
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

// Draws the zap's beam to Sly. Its end at the light runs up to him.
static inline void DrawSearchlightZapBeam(Searchlight* self, Camera* camera, FadedTransform* transform)
{
    if (g_player && self->zapBeamObject) {
        f32 reached;
        if (self->beamDuration == 0.0f) {
            reached = 1.0f;
        } else {
            reached = ClampBetween(GetTimeInZapStep(self) / self->beamDuration, 0.0f, 1.0f);
        }
        Vec4 tail;
        Vu0::Q(tail) = Vu0::PointBetween(self->worldPos, g_player->worldPos, reached);
        DrawBeamBetweenPoints(self->zapBeamObject, camera, &tail, &g_player->worldPos,
                              SEARCHLIGHT_ZAP_WIDTH, transform->outerFade);
    }
}

void DrawSearchlight(Searchlight* self, Camera* camera, FadedTransform* transform)
{
    Vec4 scale;
    FadedTransform drawTransform;
    if (self->state == SECURITY_DEVICE_STATE_OFF) {
        return;
    }
    BuildPlacedObjectTransform(self, transform, &drawTransform);
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_BEGIN: {
        f32 grown;
        if (self->beginDuration == 0.0f) {
            grown = 1.0f;
        } else {
            grown = ClampBetween(GetTimeInState(self) / self->beginDuration, 0.0f, 1.0f);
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
            left = ClampBetween(1.0f - GetTimeInState(self) / self->endDuration, 0.0f, 1.0f);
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
                width = 1.0f - GetTimeInZapStep(self) / self->shrinkDuration;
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
            DrawSearchlightZapBeam(self, camera, &drawTransform);
            scale.z = scale.y = SEARCHLIGHT_THINNEST;
            break;
        case SEARCHLIGHT_ZAP_STEP_GROW:
            if (self->growDuration == 0.0f) {
                width = 1.0f;
            } else {
                width = ClampBetween(GetTimeInZapStep(self) / self->growDuration, SEARCHLIGHT_THINNEST, 1.0f);
            }
            scale.z = scale.y = width;
            break;
        }
        break;
    }
    }
    // In the states of alarm mode the light is drawn with its alarm model.
    Collider* drawn;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_TRIPPED:
    case SECURITY_DEVICE_STATE_ENDING:
        drawn = self;
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        drawn = self->alarmModel;
        break;
    }
    BuildScaledTransformMatrix(&self->worldPos, &self->worldRot, &scale, &drawTransform.matrix);
    drawn->descriptor()->queueModelParts(drawn, camera, &drawTransform);
}

// The contact filter of a searchlight: its light touches nothing.
s32 TestSearchlightIgnoresContact()
{
    return 1;
}

s32 CanColliderBlockSearchlight(SecurityDevice* self, Collider* collider)
{
    if (collider->partUntouchable || collider->root == GetActiveControllable()
        || collider->root == self->root || DoesSecurityDeviceIgnoreObject(self, collider)) {
        return 0;
    }
    return (collider->flags & PLACED_FLAG_HIDDEN) == 0;
}

// Trips the searchlight when Sly stands in its light with nothing in between. It does not see him
// invisible, nor in a barrel that stands still, nor sneaking along something unless he is on the light's side of it.
void SpotPlayerInSearchlight(SecurityDevice* self, s32* state)
{
    Vec4 toPlayer;
    Collider** list;
    s32 count;
    if (!g_player || g_player->descriptor()->isImmuneToHit(g_player, HIT_KIND_BURN) != 0) {
        return;
    }
    Player* player = g_player;
    if (!IsPointInsideCollider(self, &player->worldPos)) {
        return;
    }
    // player is always g_player here.
    if (player == g_player && player->state == PLAYER_STATE_CONTEXT) {
        Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
        FlattenDirection(toPlayer, g_unitXVector);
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
    // Bug: the box reaches from Sly to the root of the light's tree, not to the light, so it can miss what blocks it.
    GatherCollidersInBox(self->world, NULL, &player->worldPos, &self->root->worldPos,
                         (ColliderFilterFn)CanColliderBlockSearchlight, self, &count, &list);
    if (!FindFirstColliderOnSegment(NEAREST_SPAN_SKIP_START, &self->worldPos, &player->worldPos, count, list, NULL)) {
        *state = self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_TRIPPED
                                                             : SECURITY_DEVICE_STATE_ALARM_TRIPPED;
    }
    PopBackMemoryMark();
}

void SetSearchlightAlarmMode(Searchlight* self, s32 alarmMode)
{
    ArmSecurityDevice(self, alarmMode);
}

// Keeps the device off when its alarm was disabled just now.
static inline void KeepOffIfAlarmDisabled(SecurityDevice* self)
{
    Alarm* alarm = self->alarm;
    if (alarm && alarm->state == ALARM_STATE_DISABLED
        && fabsf(g_gameClock.time - alarm->stateTime) < ALARM_DISABLED_JUST_NOW) {
        self->keptOff = 1;
    }
}

// Has the searchlight go out, for good when that is because the alarm was just disabled.
void ShutDownSearchlight(Searchlight* self)
{
    PutOutSecurityDevice(self);
    KeepOffIfAlarmDisabled(self);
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
    if (self->state == state) {
        return;
    }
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

// Starts a step of the zap. The light is aimed at Sly from the start of the zap until it starts to grow back.
void EnterSearchlightZapStep(Searchlight* self, s32 step)
{
    if (self->zapStep == step) {
        return;
    }
    switch (self->zapStep) {
    case SEARCHLIGHT_ZAP_STEP_NONE:
    case SEARCHLIGHT_ZAP_STEP_SHRINK:
    case SEARCHLIGHT_ZAP_STEP_GROW:
        break;
    case SEARCHLIGHT_ZAP_STEP_BEAM:
        EndPlayingSound(self->sound, 0);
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
        PlaySoundEffectWithHandle(SOUND_EFFECT_SECURITY_SHOCK, &self->sound);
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
    self->armedFrames.first = FRAME_RANGE_NONE;
    self->armedFrames.last = FRAME_RANGE_NONE;
    self->alarmFrames.first = FRAME_RANGE_NONE;
    self->alarmFrames.last = FRAME_RANGE_NONE;
    self->offFrames.first = FRAME_RANGE_NONE;
    self->offFrames.last = FRAME_RANGE_NONE;
    self->blinkFrame = FRAME_RANGE_NONE;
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
        if (self->beginDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ARMED:
        if (self->armedDuration >= 0.0f && self->armedDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ENDING;
            break;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ALARM_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        if (self->armedDuration >= 0.0f && self->armedDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_ALARM_ENDING;
            break;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->endDuration < GetTimeInState(self)) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_OFF:
        if (self->keptOff == 0 && self->restartDelay < GetTimeInState(self)) {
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
    ev->Clear();
    ev->target = toucher;
    ev->source = sensor;
    ev->pos = toucher->worldPos;
    ev->velocity = *velocity;
}

// Trips the sensor on a touch of this part by what it accepts. In alarm mode the touch shocks Sly, and sends
// anything else an event of no attack kind, which guards ignore.
void DetectFloorSensorTouch(FloorSensor* self, s32* state)
{
    Collider* body = (Collider*)self->root;
    for (ContactRow* row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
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
                        if (HitPlayer(HIT_KIND_SHOCK, self)) {
                            HoldSecurityDeviceTrack(self);
                        }
                    } else {
                        ObjectEvent touch;
                        InitTouchEvent(&touch, self, toucher, &g_unitZVector);
                        DeliverObjectEvent(&touch, 0, NULL);
                    }
                }
            }
        }
    }
}

void SetFloorSensorAlarmMode(FloorSensor* self, s32 alarmMode)
{
    ArmSecurityDevice(self, alarmMode);
}

void ShutDownFloorSensor(FloorSensor* self)
{
    PutOutSecurityDevice(self);
    KeepOffIfAlarmDisabled(self);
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
// goes on. But when the trip sets the alarm sounding and SwitchFloorSensorToAlarm has the sensor go out, the mark is
// cleared and it does not go back to being armed.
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
        StartSoundEffect(SOUND_EFFECT_FLOOR_SENSOR_ARMED, &self->sound, self, NULL, FLOOR_SENSOR_SOUND_FAR_RANGE,
                         FLOOR_SENSOR_SOUND_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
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
        StartSoundEffect(SOUND_EFFECT_SECURITY_SHOCK, &self->sound, self, NULL, FLOOR_SENSOR_SOUND_FAR_RANGE,
                         FLOOR_SENSOR_SOUND_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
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
        frame = (s32)(GetTimeInState(self) / (1.0f / self->blinkRate)) % 2; // 0 for the blink frame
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
        frame = (s32)(GetTimeInState(self) / (1.0f / self->blinkRate)) % 2; // 0 for the blink frame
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
