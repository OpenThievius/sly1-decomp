// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "object_event.h"
#include "player_state.h"
#include "game_progress.h"
#include "list_walk.h"
#include "scaled_transform.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/explosive_hat.h"
#include "functions/player.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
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
#include "switched_collider.h"
#include "world.h"
#include "globals.h"
#include "camera.h"
#include "object_link.h"
#include "alarm.h"
#include "hit_request.h"
#include "vu0.h"
#include "path_curve.h"
#include "path_curve_object.h"
#include "attachment.h"
#include "cursor_animator.h"

// A laser's cut effect (an effect spawner) of this id is held at a beam's cut only by bodies
// carrying COLLIDER_FLAG_LOCKED_TO_BODY; the others by any body that cuts the beam.
#define LASER_LOCKED_BODY_SPAWNER_ID 0x289

// A laser traces its beams once every 1/30 s, the world's lasers staggered over it.
#define LASER_TRACE_INTERVAL (1.0f / 30.0f)

// The sounds the devices start (StartSoundEffect ids).
#define LASER_HUM_SOUND 0x1A
#define SEARCHLIGHT_ZAP_SOUND 0x1B
#define FLOOR_SENSOR_ARMED_SOUND 15
#define FLOOR_SENSOR_ALARM_ARMED_SOUND 27

// A shutdown that comes less than this long after the device's alarm was disabled keeps the
// device off for good (keptOff).
#define ALARM_DISABLED_JUST_NOW 0.2f

// A searchlight's thinnest cross-section (its scale) and the width of its beam.
#define SEARCHLIGHT_THINNEST 0.1f
#define SEARCHLIGHT_ZAP_WIDTH 10.0f

// FrameRange::mode: how a floor sensor's frame range is stepped through.
#define FRAME_RANGE_LOOP 0
#define FRAME_RANGE_PING_PONG 1

// The beam objects a laser draws its beams with: 0x28A in idle mode, 0x28B in alarm mode.
ObjectLink g_laserLinks[2] = {
    { OBJECT_LINK_UNREAD, 0x28A, offsetof(Laser, idleBeamObject) },
    { OBJECT_LINK_UNREAD, 0x28B, offsetof(Laser, alarmBeamObject) },
};

s32 g_laserStaggerDirty = 0;   // the world's lasers are re-staggered (StaggerLaserSteps) at the next update

ObjectLink g_searchlightLinks[2] = {
    { OBJECT_LINK_UNREAD, 0x28C, offsetof(Searchlight, alarmModel) },
    { OBJECT_LINK_UNREAD, 0x28D, offsetof(Searchlight, zapBeamObject) },
};

// Initializer of the security device: a collider in idle mode, with no state yet.
void InitSecurityDevice(SecurityDevice* self)
{
    InitCollider(self);
    self->alarmMode = SECURITY_ALARM_MODE_IDLE;
    self->state = SECURITY_DEVICE_STATE_NONE;
}

// The setAlarm method: sets the alarm the security device
// sets sounding when it trips (ResolveAlarmObjects).
void SetSecurityDeviceAlarm(SecurityDevice* self, Alarm* alarm)
{
    self->alarm = alarm;
}

// Class 0x30's enterState method, the end of every subclass's: sets the state and the time it was
// entered. Tripping (armed to tripped) first sets the device's alarm sounding. The sounding alarm
// at once switches every one of its devices, this one too, to alarm mode (its switchToAlarm
// method), which may already have moved this device to another state: that state is kept. Then the
// script hears that the device tripped.
void EnterSecurityDeviceState(SecurityDevice* self, s32 state)
{
    if (self->state == state) return;
    if (self->state == SECURITY_DEVICE_STATE_ARMED && state == SECURITY_DEVICE_STATE_TRIPPED) {
        if (self->alarm != NULL) {
            SetAlarmStateFromMessage(self->alarm, ALARM_MESSAGE_SOUND);
            if (self->state != SECURITY_DEVICE_STATE_ARMED) state = self->state;
        }
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

// Whether a security device reacts to an object: always when it accepts everything, otherwise
// when the object is not excluded and matches one of the accepted ids or accepted classes.
s32 IsObjectInAcceptLists(SecurityDevice* self, BaseObject* object)
{
    if (self->acceptsAll != 0) {
        return 1;
    }
    if (IsObjectExcluded(self, object) != 0) {
        return 0;
    }
    for (s32 i = 0; i < self->acceptedObjectIds.count; i++) {
        if (MatchesObjectId(object, self->acceptedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->acceptedClassIds.count; i++) {
        if (IsObjectOfKind(object, self->acceptedClassIds.items[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Whether an object matches one of the security device's excluded ids or excluded classes.
s32 IsObjectExcluded(SecurityDevice* self, BaseObject* object)
{
    for (s32 i = 0; i < self->excludedObjectIds.count; i++) {
        if (MatchesObjectId(object, self->excludedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->excludedClassIds.count; i++) {
        if (IsObjectOfKind(object, self->excludedClassIds.items[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Whether an object is the only thing the security device accepts: exactly one accepted id, no
// accepted classes, no accept-all, and the object matches it (a laser asks this of the player,
// to trace its beams against him alone).
s32 IsSoleAcceptedObject(SecurityDevice* self, BaseObject* object)
{
    if (object == NULL) return 0;
    if (self->acceptsAll == 0 && self->acceptedObjectIds.count == 1 && self->acceptedClassIds.count == 0
        && MatchesObjectId(object, self->acceptedObjectIds.items[0]) != 0) {
        return 1;
    }
    return 0;
}

// Run when the device has hurt the player: stops the track the device rides (if it has one),
// keeping its speed so that UpdateSecurityDevice can give it back once the player recovers.
void StopTrackPlayer(SecurityDevice* self)
{
    AnimationPlayer* track = FindTrackPlayer(self);

    if (track != NULL) {
        self->heldTrackSpeed = track->speed;
        track->speed = 0.0f;
        self->heldTrack = track;
    }
}

// Per-frame update of a security device: the collider's, and once the player is no longer hurt the
// track it stopped (StopTrackPlayer) gets its speed back.
void UpdateSecurityDevice(SecurityDevice* self, f32 dt)
{
    UpdateCollider(self, dt);
    AnimationPlayer* track = self->heldTrack;
    if (track != NULL) {
        Player* player = g_player;
        if (player != NULL) {
            if (player->state != PLAYER_STATE_HURT) {
                track->speed = self->heldTrackSpeed;
                self->heldTrack = NULL;
                self->heldTrackSpeed = 0.0f;
            }
        }
    }
}

// Adds an id to one of the security device's four-entry id lists (ignored when full).
static inline void AddToIdList(ObjectIdList* list, s32 id)
{
    u32 count = list->count;
    if (count < sizeof(list->items) / sizeof(list->items[0])) {
        list->items[count] = id;
        list->count = count + 1;
    }
}

// Adds an object id that trips the security device.
void AddSecurityDeviceAcceptedObjectId(SecurityDevice* self, s32 id)
{
    AddToIdList(&self->acceptedObjectIds, id);
}

// Adds an object id the security device ignores.
void AddSecurityDeviceExcludedObjectId(SecurityDevice* self, s32 id)
{
    AddToIdList(&self->excludedObjectIds, id);
}

// Adds a class that trips the security device.
void AddSecurityDeviceAcceptedClassId(SecurityDevice* self, s32 classId)
{
    AddToIdList(&self->acceptedClassIds, classId);
}

// Adds a class the security device ignores.
void AddSecurityDeviceExcludedClassId(SecurityDevice* self, u32 classId)
{
    AddToIdList(&self->excludedClassIds, classId);
}

// Initializer of the laser: the security device's, at fade 1.
void InitLaser(Laser* self)
{
    InitSecurityDevice(self);
    self->fade = 1.0f;
}

// Loads a laser's collider from the stream and resolves its two beam objects.
void LoadLaser(Laser* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 2, g_laserLinks);
}

// Class 0x31's post-load method, after loading: sorts the laser's children. Each path curve of kind
// 0 becomes a beam (up to 16), its length the beam's full length; each effect spawner becomes a
// cut effect of the first beam (up to four), stopped until a beam is cut. The laser's reach then
// widens to cover every beam point, and its parents' to cover it.
void PostLoadLaser(Laser* self)
{
    ListFrame frame;
    Vec4 point;
    PostLoadPlacedObject(self);
    BeginListWalk::Of(&frame, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>::Of(&frame)) != NULL) {
        if (IsObjectOfKind(child, CLASS_PATH_CURVE_OBJECT) != 0) {
            if ((u32)self->beamCount < sizeof(self->beams) / sizeof(self->beams[0])) {
                PathCurve* curve = ((PathCurveObject*)child)->curve;
                if (curve->kind == 0) {
                    s32 index = self->beamCount++;
                    self->beams[index].curveObject = (PathCurveObject*)child;
                    self->beams[index].fullLength = curve->lengths[curve->count - 1];
                    // The point buffers of DrawLaser and TraceLaserBeams hold the
                    // longest curve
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
        } else if (IsObjectOfKind(child, CLASS_EFFECT_SPAWNER) != 0) {
            if ((u32)self->beams[0].cutEffectCount < 4) {
                LaserCutEffect* entry = &self->beams[0].cutEffects[self->beams[0].cutEffectCount++];
                entry->spawner = child;
                entry->needsLockedBody = child->id == LASER_LOCKED_BODY_SPAWNER_ID;
                StopEffectSpawner((EffectSpawner*)child);
            }
        }
    }
    // The wider reach changes the visibility mask, here and up through the parents (those whose
    // mask is not asked for every frame: PLACED_VISIBILITY_MASK_QUERIED)
    if (self->visibilityMaskMode != PLACED_VISIBILITY_MASK_QUERIED) {
        QueryVisibilityAreaMask(self->world->visibilityAreaTree, self->boundRadius, (u128*)&self->worldPos, &self->visibilityMask);
    }
    PlacedObject* object = self;
    if (object->parent != NULL) {
        do {
            f32 reach = Vu0::ToFloat(Vu0::Length(Vu0::Q(object->pos))) + object->boundRadius;
            PlacedObject* parent = (PlacedObject*)object->parent;
            if (reach <= parent->boundRadius) {
                break;
            }
            parent->boundRadius = reach;
            if (parent->visibilityMaskMode != PLACED_VISIBILITY_MASK_QUERIED) {
                QueryVisibilityAreaMask(parent->world->visibilityAreaTree, reach, (u128*)&parent->worldPos, &parent->visibilityMask);
            }
            object = (PlacedObject*)object->parent;
        } while (object->parent != NULL);
    }
    g_activeListFrames = frame.prev;
}

// Class 0x31's start method, at start: takes each beam's path curve out of the children and gives
// every beam but the first its own copies of the first beam's cut effects (created, loaded and
// started like the first beam's). Then records whether the laser traces its beams against the
// player alone and enters the initial state.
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
                LaserCutEffect* source = first->cutEffects + j;
                LaserCutEffect* copy = beam->cutEffects + j;
                BaseObject* spawner = (BaseObject*)CreateObjectCopy(source->spawner, self->world, self);
                copy->spawner = spawner;
                if (spawner->desc->postLoad != NULL) {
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

// Spreads the next trace times of the world's lasers that are not off evenly over one trace
// interval, so that they do not all trace their beams in the same frame; clears the dirty flag.
void StaggerLaserSteps()
{
    ListFrame unused;
    s32 count = 0;
    Laser* laser = (Laser*)g_currentWorld->lasers.head;
    while (laser != NULL) {
        if (laser->state != SECURITY_DEVICE_STATE_OFF) {
            count++;
        }
        laser = laser->listNext;
    }
    if (count != 0) {
        s32 index = 0;
        laser = (Laser*)g_currentWorld->lasers.head;
        while (laser != NULL) {
            if (laser->state != SECURITY_DEVICE_STATE_OFF) {
                laser->nextStepTime = g_gameClock.time + (LASER_TRACE_INTERVAL / (f32)count) * (f32)index;
                index++;
            }
            laser = laser->listNext;
        }
    }
    g_laserStaggerDirty = 0;
}

// Lets the device's class change the state the update
// picked (its next-state chooser, when it has one).
static inline void ChooseNextDeviceState(SecurityDevice* self, s32* state)
{
    if (self->descriptor()->chooseNextState) {
        self->descriptor()->chooseNextState(self, state);
    }
}

// Clamps a value to lo..hi.
static inline f32 ClampRange(f32 value, f32 lo, f32 hi)
{
    if (value < lo) {
        return lo;
    }
    if (hi < value) {
        return hi;
    }
    return value;
}

// Class 0x31's update method, every frame: moves the fade by its rate (within 0..1), re-staggers
// the lasers when asked, and steps the state machine: begin turns armed after beginDuration,
// tripped turns ending at once, ending turns off (or, once the alarm switched the laser to alarm
// mode, alarm-begin) after endDuration, and alarm-ending turns off after alarmEndDuration. In
// every state but off (and those two endings' time-outs) TraceLaserBeams may change the result,
// which is then entered.
void UpdateLaser(Laser* self, f32 dt)
{
    s32 state;

    UpdateSecurityDevice(self, dt);
    self->fade = ClampRange(self->fade + dt * self->fadeRate, 0.0f, 1.0f);
    if (g_laserStaggerDirty)
        StaggerLaserSteps();
    state = self->state;
    switch (state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime)
            state = SECURITY_DEVICE_STATE_ARMED;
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
            if (self->alarmMode != SECURITY_ALARM_MODE_SOUNDING)
                break;
            state = SECURITY_DEVICE_STATE_ALARM_BEGIN;
            ChooseNextDeviceState(self, &state);
            break;
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime)
            state = SECURITY_DEVICE_STATE_ALARM_ARMED;
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->alarmEndDuration < g_gameClock.time - self->stateStartTime)
            state = SECURITY_DEVICE_STATE_OFF;
        else
            ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_OFF:
        break;
    }
    self->descriptor()->enterState(self, state);
}

// The freeze method: freezes or unfreezes a laser's collider and keeps it on the world's list of
// lasers that trace their beams (off the list while frozen); the stagger is recomputed next time.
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

// Class 0x31's draw method, when drawn: the collider, then (unless off) each beam: its path in the
// world, cut where an object cut it, drawn segment by segment with the beam object up to the
// beam's reach (ComputeLaserBeamReach). The begin, armed and tripped states record the length
// drawn (drawnLength), from which the ending states shrink the beam. The beam object is the
// laser's idle or alarm one by its mode, or the world's default.
void DrawLaser(Laser* self, Camera* camera, ScaledTransform* transform)
{
    DrawCollider(self, camera, transform);
    s32 state = self->state;
    if (state == SECURITY_DEVICE_STATE_OFF || state < 0) return;
    PlacedObject* beamObject;
    if (state < SECURITY_DEVICE_STATE_ALARM_BEGIN) {
        beamObject = self->idleBeamObject;
    } else if (state < SECURITY_DEVICE_STATE_OFF) {
        beamObject = self->alarmBeamObject;
    } else {
        return;
    }
    if (beamObject == NULL) {
        beamObject = (PlacedObject*)self->world->keyedObjects[WORLD_KEYED_DEFAULT_BEAM];
        if (beamObject == NULL) return;
    }
    PushBackMemoryMark();
    Vec4* points = (Vec4*)AllocateBackMemory(self->maxBeamPoints * sizeof(Vec4));
    for (s32 i = 0; i < self->beamCount; i++) {
        LaserBeam* beam = &self->beams[i];
        f32 drawnLength = 0.0f;
        PathCurve* curve = beam->curveObject->curve;
        s32 pointCount = curve->count;
        f32 rampLength = ComputeLaserBeamReach(self, beam);
        // A beam that hit something ends at the hit point
        if (beam->cutBy != NULL) {
            s32 cutCount = beam->cutSegment + 2;
            if (cutCount < pointCount) pointCount = cutCount;
        }
        s32 k;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, NULL, &curve->points[k], &points[k]);
        }
        if (beam->cutBy != NULL) {
            points[beam->cutSegment + 1] = beam->cutPoint;
        }
        for (k = 0; k < pointCount - 1; k++) {
            u128 step = Vu0::Sub(Vu0::Q(points[k]), Vu0::Q(points[k + 1]));
            f32 segmentLength = Vu0::ToFloat(Vu0::Sqrt(Vu0::Dot(step, step)));
            f32 remaining = rampLength - drawnLength;
            // The segment the ramp ends in stops partway: its end moves back to that point
            if (remaining < segmentLength) {
                f32 t = remaining / segmentLength;
                u128 startWeight = Vu0::Scalar(1.0f - t);
                u128 start = Vu0::Q(points[k]);
                u128 endWeight = Vu0::Scalar(t);
                u128 end = Vu0::Q(points[k + 1]);
                Vu0::Q(points[k + 1]) = Vu0::MulXSum(start, startWeight, end, endWeight);
            }
            DrawBeamBetweenPoints(beamObject, camera, &points[k], &points[k + 1], 1.0f, transform != NULL ? transform->outerFade : 1.0f);
            drawnLength += segmentLength;
            if (rampLength < drawnLength) break;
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

// The filter of a laser's sphere query: whether a collider can cut its beams. Not a part left
// out of queries, one of the laser's own body or one the laser ignores; not invisible Sly when an
// invisibility reward is usable in this world (GetUsableVaultRewards); and only while it is not
// hidden (PLACED_FLAG_HIDDEN, read in the flags' high word).
s32 CanColliderCutLaser(SecurityDevice* self, Collider* collider)
{
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0 || collider->root == self->root || IsObjectExcluded(self, collider) != 0) {
        return 0;
    }
    if (collider == g_player && ((Player*)collider)->state == PLAYER_STATE_CONTEXT && ((Player*)collider)->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
        if ((GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) != 0) {
            return 0;
        }
    }
    s64 highFlags = collider->flagsHi;
    return ((s32)highFlags & (1 << (PLACED_FLAG_HIDDEN_BIT - 32))) == 0;
}

// Class 0x31's next-state chooser, from UpdateLaser: once per trace interval (staggered across the
// lasers), walks each beam's path in the world segment by segment up to the beam's reach and
// looks for the nearest object crossing each segment. A laser after the player alone tests him
// on the segments in view (invisible Sly with a usable invisibility reward slips through), and tests
// nothing on the others; otherwise every candidate near the segment is tested. The first hit
// within the reach cuts the beam there; an accepted object trips the laser (armed to tripped,
// alarm-armed to alarm-tripped), and an alarm-tripped laser burns the player who cuts it. A
// beam cut in alarm mode holds its cut effects at the cut, the others' are stopped.
void TraceLaserBeams(Laser* self, s32* state)
{
    ColliderSpan span;
    Vec4 start;
    Vec4 end;
    Vec4 middle;
    if (g_gameClock.time < self->nextStepTime) {
        return;
    }
    self->nextStepTime = g_gameClock.time + LASER_TRACE_INTERVAL;
    PushBackMemoryMark();
    Vec4* points = (Vec4*)AllocateBackMemory(self->maxBeamPoints * sizeof(Vec4));
    for (s32 i = 0; i < self->beamCount; i++) {
        LaserBeam* beam = &self->beams[i];
        f32 walkedLength = 0.0f;
        s32 k;
        s32 holdSpawners = 0;
        f32 rampLength = ComputeLaserBeamReach(self, beam);
        PathCurve* curve = beam->curveObject->curve;
        s32 pointCount = curve->count;
        beam->cutBy = NULL;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, NULL, &curve->points[k], &points[k]);
        }
        for (k = 0; k < pointCount - 1; k++) {
            s32 searchAround = 1;
            Collider* hit = NULL;
            Vu0::Q(start) = Vu0::Q(points[k]);
            Vu0::Q(end) = Vu0::Q(points[k + 1]);
            Vu0::Q(middle) = Vu0::MulXSum(Vu0::Q(start), Vu0::Scalar(0.5f), Vu0::Q(end), Vu0::Scalar(0.5f));
            f32 segmentLength = Vu0::Distance(start, end);
            f32 radius = segmentLength * 0.5f;
            if (self->watchesPlayerOnly != 0) {
                // Only a segment whose sphere is inside the camera's side planes is looked at
                Camera* camera = g_camera;
                u128 ones = Vu0::Ones();
                u128 fromCamera = Vu0::Sub(Vu0::Q(middle), Vu0::Q(camera->position));
                u32 outside = Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), fromCamera, ones, Vu0::Scalar(radius)) ^ CAMERA_ALL_PLANES_INSIDE;
                searchAround = outside == 0;
                if (searchAround && g_player != NULL && self->sensesPlayer == 1) {
                    if (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_INVISIBLE || (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) == 0) {
                        hit = (Collider*)FindNearestSpanObject(0, &start, &end, 1, (Collider**)&g_player, &span);
                        searchAround = 0;
                    }
                }
            }
            if (searchAround) {
                s32 count;
                Collider** list;
                PushBackMemoryMark();
                GatherCollidersInSphere(self->world, NULL, radius, &middle, (s32 (*)(void*, Collider*))CanColliderCutLaser, self, &count, &list);
                hit = (Collider*)FindNearestSpanObject(0, &start, &end, count, list, &span);
                PopBackMemoryMark();
            }
            if (hit != NULL) {
                s32 withinRamp = walkedLength + Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(start), Vu0::Vec::Of(span.q[0])))) < rampLength;
                if (withinRamp) {
                    Vu0::Q(beam->cutPoint) = Vu0::Q(span.q[0]);
                    beam->cutSegment = k;
                    beam->cutBy = hit;
                    if (*state < SECURITY_DEVICE_STATE_OFF) {
                        holdSpawners = *state >= SECURITY_DEVICE_STATE_ALARM_BEGIN;
                    }
                    if (IsObjectInAcceptLists(self, hit) != 0) {
                        switch (*state) {
                        case SECURITY_DEVICE_STATE_ARMED:
                            *state = SECURITY_DEVICE_STATE_TRIPPED;
                            break;
                        case SECURITY_DEVICE_STATE_ALARM_ARMED:
                            *state = SECURITY_DEVICE_STATE_ALARM_TRIPPED;
                            // fall through: the trip burns at once
                        case SECURITY_DEVICE_STATE_ALARM_BEGIN:
                        case SECURITY_DEVICE_STATE_ALARM_TRIPPED:
                        case SECURITY_DEVICE_STATE_ALARM_ENDING:
                            if (*state == SECURITY_DEVICE_STATE_ALARM_TRIPPED && hit == (Collider*)g_player) {
                                HitRequest burn;
                                InitHitRequest(&burn, HIT_KIND_BURN, self);
                                if (g_player->descriptor()->applyHit(g_player, &burn) != 0) {
                                    StopTrackPlayer(self);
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
            if (rampLength < walkedLength) {
                break;
            }
        }
        // A beam cut in alarm mode holds its cut effects at the cut, but the one flagged at load
        // (needsLockedBody) only for a cutting body flagged COLLIDER_FLAG_LOCKED_TO_BODY
        for (s32 j = 0; j < beam->cutEffectCount; j++) {
            LaserCutEffect* entry = &beam->cutEffects[j];
            Collider* hit;
            if (holdSpawners && (hit = beam->cutBy) != NULL && ((hit->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) != 0 || entry->needsLockedBody == 0)) {
                // the record's direction (at 0x60) takes the surface normal at the cut
                Vec4* record = (Vec4*)GetOwnSpawnRecord((EffectSpawner*)entry->spawner, 1);
                record[6] = span.q[2];
                TransformPointBetweenFrames(NULL, self, &span.q[0], &start);
                PlacedObject* spawner = (PlacedObject*)entry->spawner;
                spawner->descriptor()->setPosition(spawner, &start);
                ResumeEffectSpawner((EffectSpawner*)entry->spawner);
            } else {
                StopEffectSpawner((EffectSpawner*)entry->spawner);
            }
        }
    }
    PopBackMemoryMark();
}

// Class 0x31's setAlarmMode method: sets the laser's alarm
// mode and arms it (alarm-armed in alarm mode).
void SetLaserAlarmMode(Laser* self, s32 alarmMode)
{
    s32 state = SECURITY_DEVICE_STATE_ALARM_ARMED;
    self->alarmMode = alarmMode;
    if (alarmMode == SECURITY_ALARM_MODE_IDLE) {
        state = SECURITY_DEVICE_STATE_ARMED;
    }
    self->descriptor()->enterState(self, state);
}

// Class 0x31's shutDown method: a laser that is not off goes out (alarm-ending in alarm mode); once
// off it leaves the level (EnterLaserState).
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

// Class 0x31's switchToAlarm method, when its alarm sounds: a laser in its idle run (begin, armed
// or tripped) goes out, to come back in alarm mode (UpdateLaser); from now on it is in alarm mode.
void SwitchLaserToAlarm(Laser* self)
{
    if (self->state < SECURITY_DEVICE_STATE_ENDING) {
        if (self->state >= SECURITY_DEVICE_STATE_BEGIN) {
            self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ENDING);
        }
    }
    self->alarmMode = SECURITY_ALARM_MODE_SOUNDING;
}

// Class 0x31's enterState method: a laser coming on (from no state or off) starts its hum; the
// ending states stop every beam's cut effects; turning off fades the hum out over the end duration,
// takes the laser out of its parent (out of the level) and re-staggers the lasers. Then the
// common state change.
void EnterLaserState(Laser* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) return;
    if (oldState == SECURITY_DEVICE_STATE_NONE || oldState == SECURITY_DEVICE_STATE_OFF) {
        StartSoundEffect(LASER_HUM_SOUND, (PlayingSound**)&self->sound, self, NULL, 1000.0f, 100.0f, 0.4f, 0.0f, 0.0f, NULL, NULL);
    }
    switch (state) {
    case SECURITY_DEVICE_STATE_ENDING:
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        for (s32 i = 0; i < self->beamCount; i++) {
            LaserBeam* beam = &self->beams[i];
            for (s32 j = 0; j < beam->cutEffectCount; j++) StopEffectSpawner((EffectSpawner*)beam->cutEffects[j].spawner);
        }
        break;
    case SECURITY_DEVICE_STATE_OFF: {
        f32 endDuration;
        if (self->alarmMode == SECURITY_ALARM_MODE_IDLE) endDuration = self->endDuration; else endDuration = self->alarmEndDuration;
        // in milliseconds, from whole seconds
        StopSoundRecord(self->sound, (s32)endDuration * 1000);
        self->desc->removeFromParent(self);
        g_laserStaggerDirty = 1;
        break;
    }
    default:
        break;
    }
    EnterSecurityDeviceState(self, state);
}

// The length a beam reaches now: its full length times a fraction by state. It grows over
// beginDuration in the begin states and stands at the laser's fade while armed or tripped (the
// fade caps the growth too); in the ending states it shrinks from the length last drawn
// (drawnLength) over the end duration; off it is 0.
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
            fraction = ClampRange((g_gameClock.time - self->stateStartTime) / beginDuration, 0.0f, self->fade);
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
            fraction = ClampRange(1.0f - (g_gameClock.time - self->stateStartTime) / endDuration, 0.0f, self->fade);
        }
        length = beam->drawnLength;
        break;
    case SECURITY_DEVICE_STATE_OFF:
        fraction = 0.0f;
        break;
    }
    return length * fraction;
}

// Sets the fade rate so that the laser's beams fade out in the given number of seconds.
void SetLaserFadeOutTime(Laser* self, f32 seconds)
{
    self->fadeRate = -1.0f / seconds;
}

// Sets the fade rate so that the laser's beams fade in in the given number of seconds.
void SetLaserFadeInTime(Laser* self, f32 seconds) { self->fadeRate = 1.0f / seconds; }

// Initializer of the searchlight: the security device's, with no zap step yet.
void InitSearchlight(Searchlight* self)
{
    InitSecurityDevice(self);
    self->zapStep = SEARCHLIGHT_ZAP_STEP_NONE;
}

// Class 0x32's start method, at start: resolves its two links, draws itself in alarm mode unless an
// alarm model was named and its zap beam with the world's default unless one was, clears its aim
// attachment's key, leaves its parts out of collider queries (the light is not solid), holds
// still (both anchors locked) and enters its initial state.
void StartSearchlight(Searchlight* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 2, g_searchlightLinks);
    if (self->alarmModel == NULL) {
        self->alarmModel = self;
    }
    if (self->zapBeamObject == NULL) {
        self->zapBeamObject = (PlacedObject*)self->world->keyedObjects[WORLD_KEYED_DEFAULT_BEAM];
    }
    if (self->aimAttachment != NULL) {
        self->aimAttachment->nearKey = 0;
    }
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    self->descriptor()->enterState(self, self->initialState);
}

// Class 0x32's update method, every frame: steps the state machine. Begin turns armed after
// beginDuration, tripped turns ending at once, the endings turn off after endDuration; the
// armed states look for the player (SpotPlayerInSearchlight); off begins again (in the current
// mode) unless the alarm's disabling keeps it off. Alarm-tripped runs the zap: the light
// shrinks, then the player is burned (straight to growing back when he is immune) and the beam
// reaches him, the light grows back, then alarm-armed again.
void UpdateSearchlight(Searchlight* self, f32 dt)
{
    s32 state;
    s32 step;
    UpdateSecurityDevice(self, dt);
    state = self->state;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) state = SECURITY_DEVICE_STATE_ARMED;
        break;
    case SECURITY_DEVICE_STATE_TRIPPED:
        state = SECURITY_DEVICE_STATE_ENDING;
        break;
    case SECURITY_DEVICE_STATE_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) state = SECURITY_DEVICE_STATE_OFF;
        break;
    case SECURITY_DEVICE_STATE_ALARM_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) state = SECURITY_DEVICE_STATE_ALARM_ARMED;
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
                        StopTrackPlayer(self);
                    }
                } else {
                    step = SEARCHLIGHT_ZAP_STEP_BEAM;
                }
            }
            break;
        case SEARCHLIGHT_ZAP_STEP_BEAM:
            if (self->beamDuration < g_gameClock.time - self->zapStepStartTime) step = SEARCHLIGHT_ZAP_STEP_GROW;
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
        if (self->endDuration < g_gameClock.time - self->stateStartTime) state = SECURITY_DEVICE_STATE_OFF;
        break;
    case SECURITY_DEVICE_STATE_OFF:
        if (self->keptOff == 0) {
            switch (self->alarmMode) {
            case SECURITY_ALARM_MODE_IDLE: state = SECURITY_DEVICE_STATE_BEGIN; break;
            case SECURITY_ALARM_MODE_SOUNDING: state = SECURITY_DEVICE_STATE_ALARM_BEGIN; break;
            }
        }
        break;
    }
    self->descriptor()->enterState(self, state);
}

// Class 0x32's draw method, when drawn (not when off): the searchlight, or in alarm mode its alarm
// model, drawn at its place with its cross-section (y and z) scaled by state: growing from 0
// over beginDuration, shrinking to 0 over endDuration, whole while armed or tripped. In the
// zap it shrinks to its thinnest, sends its beam out to the player over beamDuration while
// thin, then grows back.
void DrawSearchlight(Searchlight* self, Camera* camera, ScaledTransform* transform)
{
    Vec4 scale;
    ScaledTransform drawTransform;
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
                grown = ClampRange((g_gameClock.time - self->stateStartTime) / self->beginDuration, 0.0f, 1.0f);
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
                left = ClampRange(1.0f - (g_gameClock.time - self->stateStartTime) / self->endDuration, 0.0f, 1.0f);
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
                    // below the thinnest the object stays at it
                    if (width < SEARCHLIGHT_THINNEST) {
                        width = SEARCHLIGHT_THINNEST;
                        scale.z = scale.y = width;
                        break;
                    }
                    width = ClampRange(width, SEARCHLIGHT_THINNEST, 1.0f);
                }
                scale.z = scale.y = width;
                break;
            case SEARCHLIGHT_ZAP_STEP_BEAM:
                if (g_player != NULL && self->zapBeamObject != NULL) {
                    // The beam's tail runs from the object to the player
                    f32 reached;
                    if (self->beamDuration == 0.0f) {
                        reached = 1.0f;
                    } else {
                        reached = ClampRange((g_gameClock.time - self->zapStepStartTime) / self->beamDuration, 0.0f, 1.0f);
                    }
                    Vec4 tail;
                    Vu0::Q(tail) = Vu0::MulXSum(Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - reached), Vu0::Q(((Collider*)g_player)->worldPos), Vu0::Scalar(reached));
                    DrawBeamBetweenPoints(self->zapBeamObject, camera, &tail, &(g_player)->worldPos, SEARCHLIGHT_ZAP_WIDTH, drawTransform.outerFade);
                }
                width = SEARCHLIGHT_THINNEST;
                scale.z = scale.y = width;
                break;
            case SEARCHLIGHT_ZAP_STEP_GROW:
                if (self->growDuration == 0.0f) {
                    width = 1.0f;
                } else {
                    width = (g_gameClock.time - self->zapStepStartTime) / self->growDuration;
                    width = ClampRange(width, SEARCHLIGHT_THINNEST, 1.0f);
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

// Class 0x32's contact filter: a searchlight's light touches nothing.
s32 TestSearchlightIgnoresContact() { return 1; }

// The filter of a searchlight's box query: whether a collider stands between it and the player.
// Not a part left out of queries, the body the player switched into, the searchlight's own body
// or one it ignores; and only while it is not hidden (PLACED_FLAG_HIDDEN).
s32 CanColliderBlockSearchlight(SecurityDevice* self, Collider* collider)
{
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0 || (void*)collider->root == GetActiveSwitchedCollider() || collider->root == self->root || IsObjectExcluded(self, collider) != 0) {
        return 0;
    }
    s64 highFlags = collider->flagsHi;
    return ((s32)highFlags & (1 << (PLACED_FLAG_HIDDEN_BIT - 32))) == 0;
}

// Class 0x32's next-state chooser, from the armed states: trips the searchlight when the player
// stands inside its light with nothing between them. A player immune to burns is ignored; invisible
// Sly is never seen, a sneaking one (pressed to a wall) only when he faces the light, and one in a
// barrel only while it moves.
void SpotPlayerInSearchlight(SecurityDevice* self, s32* state)
{
    Vec4 toPlayer;
    Collider** list;
    s32 count;
    if (g_player == NULL) {
        return;
    }
    if (g_player->descriptor()->isImmuneToHit(g_player, HIT_KIND_BURN) != 0) {
        return;
    }
    Player* player = g_player;
    if (IsPointInsideCollider(self, &player->worldPos) == 0) {
        return;
    }
    if (player == g_player && player->state == PLAYER_STATE_CONTEXT) {
        // The flat direction from the object to the player, against the way he faces
        Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
        toPlayer.z = 0.0f;
        Vu0::Q(toPlayer) = Vu0::NormalizeOr(Vu0::Q(toPlayer), Vu0::Q(g_unitXVector));
        switch (g_player->contextMode) {
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            return;
        case PLAYER_CONTEXT_MODE_SNEAK:
            if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(toPlayer), Vu0::Q(g_player->worldRot.r[0])))) {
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
    // Trip when nothing stands between the object and the player
    PushBackMemoryMark();
    Vec4* playerPos = &player->worldPos;
    GatherCollidersInBox(self->world, NULL, playerPos, &self->root->worldPos, (s32 (*)(void*, Collider*))CanColliderBlockSearchlight, self, &count, &list);
    if (FindNearestSpanObject(NEAREST_SPAN_LEAVING, &self->worldPos, playerPos, count, list, NULL) == NULL) {
        *state = self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_TRIPPED : SECURITY_DEVICE_STATE_ALARM_TRIPPED;
    }
    PopBackMemoryMark();
}

// Class 0x32's setAlarmMode method: sets the searchlight's alarm mode and arms it (alarm-armed in
// alarm mode).
void SetSearchlightAlarmMode(Searchlight* self, s32 alarmMode)
{
    s32 state = SECURITY_DEVICE_STATE_ALARM_ARMED;
    self->alarmMode = alarmMode;
    if (alarmMode == SECURITY_ALARM_MODE_IDLE) {
        state = SECURITY_DEVICE_STATE_ARMED;
    }
    self->descriptor()->enterState(self, state);
}

// Class 0x32's shutDown method: a searchlight that is not off goes out (alarm-ending in alarm
// mode). When its alarm was disabled (alarm state 1) just
// now, it is kept off: it does not come on again.
void ShutDownSearchlight(Searchlight* self)
{
    if (self->state != SECURITY_DEVICE_STATE_OFF) {
        self->descriptor()->enterState(self, self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ENDING : SECURITY_DEVICE_STATE_ALARM_ENDING);
    }
    Alarm* alarm = self->alarm;
    if (alarm != NULL) {
        if (alarm->state == ALARM_STATE_DISABLED) {
            if (__builtin_fabsf(g_gameClock.time - alarm->stateTime) < ALARM_DISABLED_JUST_NOW) {
                self->keptOff = alarm->state;
            }
        }
    }
}

// Class 0x32's switchToAlarm method, when its alarm sounds: the first time, the searchlight goes
// out (unless off), to come back in alarm mode.
void SwitchSearchlightToAlarm(Searchlight* self)
{
    if (self->alarmMode == SECURITY_ALARM_MODE_IDLE) {
        self->alarmMode = SECURITY_ALARM_MODE_SOUNDING;
        if (self->state != SECURITY_DEVICE_STATE_OFF) {
            self->descriptor()->enterState(self, SECURITY_DEVICE_STATE_ENDING);
        }
    }
}

// Class 0x32's enterState method: leaving alarm-tripped ends the zap, leaving off clears keptOff,
// entering alarm-tripped starts the zap's shrink; then the common state change.
void EnterSearchlightState(Searchlight* self, s32 state)
{
    if (self->state != state) {
        switch (self->state) {
        case SECURITY_DEVICE_STATE_NONE: case SECURITY_DEVICE_STATE_BEGIN: case SECURITY_DEVICE_STATE_ARMED: case SECURITY_DEVICE_STATE_TRIPPED:
        case SECURITY_DEVICE_STATE_ENDING: case SECURITY_DEVICE_STATE_ALARM_BEGIN: case SECURITY_DEVICE_STATE_ALARM_ARMED: case SECURITY_DEVICE_STATE_ALARM_ENDING:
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
        case SECURITY_DEVICE_STATE_BEGIN: case SECURITY_DEVICE_STATE_ARMED: case SECURITY_DEVICE_STATE_TRIPPED: case SECURITY_DEVICE_STATE_ENDING:
        case SECURITY_DEVICE_STATE_ALARM_BEGIN: case SECURITY_DEVICE_STATE_ALARM_ARMED: case SECURITY_DEVICE_STATE_ALARM_ENDING: case SECURITY_DEVICE_STATE_OFF:
            break;
        }
        EnterSecurityDeviceState(self, state);
    }
}

// Switches the searchlight's zap step and records when: the beam's sound stops when the beam
// ends and starts with it; the shrink sets the aim attachment's near key to 4 and growing back
// clears it [inference: the light turns to aim at the player while it zaps].
void EnterSearchlightZapStep(Searchlight* self, s32 step)
{
    if (self->zapStep == step) return;
    switch (self->zapStep) {
    case SEARCHLIGHT_ZAP_STEP_NONE:
        break;
    case SEARCHLIGHT_ZAP_STEP_SHRINK:
        break;
    case SEARCHLIGHT_ZAP_STEP_BEAM:
        StopSoundRecord(self->sound, 0);
        break;
    case SEARCHLIGHT_ZAP_STEP_GROW:
        break;
    }
    switch (step) {
    case SEARCHLIGHT_ZAP_STEP_NONE:
        break;
    case SEARCHLIGHT_ZAP_STEP_SHRINK:
        if (self->aimAttachment != NULL) {
            self->aimAttachment->nearKey = 4;
        }
        break;
    case SEARCHLIGHT_ZAP_STEP_BEAM:
        StartSoundEffect(SEARCHLIGHT_ZAP_SOUND, (PlayingSound**)&self->sound, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        break;
    case SEARCHLIGHT_ZAP_STEP_GROW:
        if (self->aimAttachment != NULL) {
            self->aimAttachment->nearKey = 0;
        }
        break;
    }
    self->zapStep = step;
    self->zapStepStartTime = g_gameClock.time;
}

// Initializer of the floor sensor: the security device's, with its three frame ranges and its
// blink frame unset (-1).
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

// Class 0x33's start method, at start: takes the first of its animators that runs through frames
// (with its record bound) as the one that shows its frames, and enters its initial state.
void StartFloorSensor(FloorSensor* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->elemCount; i++) {
        CursorAnimator* animator = self->elems[i];
        if (animator->type == ANIMATOR_FRAME_RUN && animator->cursor.record != NULL) {
            self->frameAnimator = animator;
            break;
        }
    }
    self->descriptor()->enterState(self, self->initialState);
}

// Class 0x33's update method, every frame: steps the state machine and shows the state's frame.
// Begin turns armed after beginDuration; armed turns ending (where it blinks) after
// armedDuration unless that is negative, and looks for a touch otherwise
// (DetectFloorSensorTouch); ending turns off after endDuration; off begins again (in the current
// mode) after restartDelay unless the alarm's disabling keeps it off.
void UpdateFloorSensor(FloorSensor* self, f32 dt)
{
    s32 state;

    UpdateSecurityDevice(self, dt);
    state = self->state;
    switch (state) {
    case SECURITY_DEVICE_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_ARMED;
        }
        break;
    case SECURITY_DEVICE_STATE_ARMED:
        if (0.0f <= self->armedDuration) {
            if (self->armedDuration < g_gameClock.time - self->stateStartTime) {
                state = SECURITY_DEVICE_STATE_ENDING;
                break;
            }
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
        if (0.0f <= self->armedDuration) {
            if (self->armedDuration < g_gameClock.time - self->stateStartTime) {
                state = SECURITY_DEVICE_STATE_ALARM_ENDING;
                break;
            }
        }
        ChooseNextDeviceState(self, &state);
        break;
    case SECURITY_DEVICE_STATE_ALARM_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = SECURITY_DEVICE_STATE_OFF;
        }
        break;
    case SECURITY_DEVICE_STATE_OFF:
        if (self->keptOff == 0) {
            if (self->restartDelay < g_gameClock.time - self->stateStartTime) {
                switch (self->alarmMode) {
                case SECURITY_ALARM_MODE_IDLE:
                    state = SECURITY_DEVICE_STATE_BEGIN;
                    break;
                case SECURITY_ALARM_MODE_SOUNDING:
                    state = SECURITY_DEVICE_STATE_ALARM_BEGIN;
                    break;
                }
            }
        }
        break;
    }
    self->descriptor()->enterState(self, state);
    SetFloorSensorFrame(self);
}

// The event a floor sensor sends an object other than the player that touched it: itself as
// source, the toucher as target at its position, and the unit z as velocity.
inline void InitTouchEvent(ObjectEvent* const ev, FloorSensor* sensor, Collider* toucher, const Vec4* velocity)
{
    FillMemory(ev, 0, sizeof(ObjectEvent));
    ev->target = toucher;
    ev->source = sensor;
    ev->pos = toucher->worldPos;
    ev->velocity = *velocity;
}

// Class 0x33's next-state chooser, from the armed states: for each contact of the sensor's body in
// which this sensor is the touched part and the other body is one it accepts, trips the sensor
// (unless it already did: it stays armed, EnterFloorSensorState) and, in alarm mode, shocks the
// player (HIT_KIND_SHOCK, stopping the track the sensor rides) or sends any other toucher an event.
void DetectFloorSensorTouch(FloorSensor* self, s32* state)
{
    HitRequest shock;
    ObjectEvent touch;
    Collider* body = (Collider*)self->root;
    s32 lastSide = 1;       // a contact has two ends: end[lastSide - side] is the other one
    ContactRow* row = body->contacts->head;
    if (row != NULL) {
        do {
            BodyContact* contact = row->head;
            if (contact != NULL) {
                do {
                    s32 side = body != contact->end[0].body;
                    ContactEnd* other = &contact->end[lastSide - side];
                    ContactEnd* own = &contact->end[side];
                    Collider* toucher = other->body;
                    if (own->part == self && IsObjectInAcceptLists(self, toucher) != 0) {
                        if (self->tripped == 0) {
                            *state = self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_TRIPPED : SECURITY_DEVICE_STATE_ALARM_TRIPPED;
                        }
                        if (*state == SECURITY_DEVICE_STATE_ALARM_ARMED || *state == SECURITY_DEVICE_STATE_ALARM_TRIPPED) {
                            if (toucher == g_player) {
                                InitHitRequest(&shock, HIT_KIND_SHOCK, self);
                                if (g_player->descriptor()->applyHit(g_player, &shock) != 0) {
                                    StopTrackPlayer(self);
                                }
                            } else {
                                InitTouchEvent(&touch, self, toucher, &g_unitZVector);
                                DeliverObjectEvent(&touch, 0, NULL);
                            }
                        }
                    }
                    contact = contact->next;
                } while (contact != NULL);
            }
            row = row->next;
        } while (row != NULL);
    }
}

// Class 0x33's setAlarmMode method: sets the floor sensor's alarm mode and arms it (alarm-armed in
// alarm mode).
void SetFloorSensorAlarmMode(FloorSensor* self, s32 alarmMode)
{
    self->alarmMode = alarmMode;
    self->descriptor()->enterState(self, alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ARMED : SECURITY_DEVICE_STATE_ALARM_ARMED);
}

// Class 0x33's shutDown method: the same as ShutDownSearchlight, for a floor sensor.
void ShutDownFloorSensor(FloorSensor* self)
{
    if (self->state != SECURITY_DEVICE_STATE_OFF) {
        self->descriptor()->enterState(self, self->alarmMode == SECURITY_ALARM_MODE_IDLE ? SECURITY_DEVICE_STATE_ENDING : SECURITY_DEVICE_STATE_ALARM_ENDING);
    }
    Alarm* alarm = self->alarm;
    if (alarm != NULL) {
        if (alarm->state == ALARM_STATE_DISABLED) {
            if (__builtin_fabsf(g_gameClock.time - alarm->stateTime) < ALARM_DISABLED_JUST_NOW) {
                self->keptOff = alarm->state;
            }
        }
    }
}

// Class 0x33's switchToAlarm method, when its alarm sounds: the sensor turns to alarm mode; one
// without an armed time of its own (a negative armedDuration) now leaves its armed state for the
// ending, tripping again once it comes back on.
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

// Class 0x33's enterState method: leaving an armed state stops its sound and keeps its start time;
// leaving off clears keptOff and the trip. The armed states start their sound (15 idle, 27 in
// alarm mode). A trip marks the sensor as tripped and then puts it straight back into the armed
// state it came from, with that state's start time, so that its timing goes on.
void EnterFloorSensorState(FloorSensor* self, s32 state)
{
    if (self->state == state) return;
    switch (self->state) {
    case SECURITY_DEVICE_STATE_ARMED:
    case SECURITY_DEVICE_STATE_ALARM_ARMED:
        StopSoundRecord(self->sound, 0);
        self->armedStartTime = self->stateStartTime;
        break;
    case SECURITY_DEVICE_STATE_OFF:
        self->keptOff = 0;
        self->tripped = 0;
        break;
    }
    switch (state) {
    case SECURITY_DEVICE_STATE_ARMED:
        StartSoundEffect(FLOOR_SENSOR_ARMED_SOUND, (PlayingSound**)&self->sound, self, NULL, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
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
        StartSoundEffect(FLOOR_SENSOR_ALARM_ARMED_SOUND, (PlayingSound**)&self->sound, self, NULL, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        break;
    }
    EnterSecurityDeviceState(self, state);
    if (self->tripped != 0 && (state == SECURITY_DEVICE_STATE_TRIPPED || state == SECURITY_DEVICE_STATE_ALARM_TRIPPED)) {
        self->state = (state == SECURITY_DEVICE_STATE_TRIPPED) ? SECURITY_DEVICE_STATE_ARMED : SECURITY_DEVICE_STATE_ALARM_ARMED;
        self->stateStartTime = self->armedStartTime;
    }
}

// Shows the floor sensor's frame for its state: offFrames in begin and off, armedFrames while
// armed, alarmFrames while alarm-armed, stepped over the range's time from when the state began.
// The endings blink, blinkRate times a second, between the fixed blinkFrame and the armed state's
// range (timed from when that state began).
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

    // Step through the range over its duration: around and around, or forth and back (where a
    // period of 2 * count - 2 steps visits the ends once)
    s32 count = last - first + 1;
    if (count == 1 || duration <= 0.0f) {
        frame = first;
    } else {
        switch (mode) {
        case FRAME_RANGE_LOOP:
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)count)) % count;
            break;
        case FRAME_RANGE_PING_PONG: {
            s32 period = count * 2 - 2;
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)period)) % period;
            if (frame >= count)
                frame -= (frame - count + 1) * 2;   // on the way back
            break;
        }
        }
        frame += first;
    }
    SetCursorFrame(&self->frameAnimator->cursor, frame);
}
