// SPDX-License-Identifier: CC0-1.0
// The camera zones and the follow camera that takes its settings from them, the face trees of volumes, and
// the world load.
#include "common.h"
#include "mesh_hit_entry.h"
#include "sound_volume_channel.h"
#include "class_id.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "screen_owner.h"
#include "player_state.h"
#include "camera_zone.h"
#include "collider.h"
#include "world.h"
#include "camera_controller.h"
#include "camera.h"
#include "controllable.h"
#include "buffered_stream.h"
#include "disc_file_range.h"
#include "load_progress.h"
#include "game_progress.h"
#include "memory_card.h"
#include "screen_element.h"
#include "vu0.h"
#include "fpu.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "shared_buffers.h"
#include "sound_effect.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/signal_repeater.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/assist_controller.h"
#include "functions/pose_source.h"
#include "functions/selection_menus.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world_contacts.h"
#include "functions/path_curve.h"
#include "functions/world.h"
#include "functions/buffered_stream.h"
#include "math_constants.h"
#include "world_load_request.h"
#include "queued_call.h"
#include "functions/pause_menu.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/float_remainder.h"
#include "functions/global_tables.h"
#include "functions/draw_requests.h"
#include "functions/memory_set.h"
#include "functions/player.h"
#include "functions/screen_element_set.h"
#include "libm.h"
#include "scalar_math.h"
#include "object_finder.h"

// The sound of the player turning the follow camera.
#define FOLLOW_CAMERA_SOUND_TURN 3

// The seconds a zone's return drift waits: after the player last turned the camera, and after a start, a snap
// or the target's own stamp.
#define FOLLOW_CAMERA_RETURN_TURN_DELAY 10.0f
#define FOLLOW_CAMERA_RETURN_DELAY 0.75f

// The points of the target the follow camera looks for (g_followCameraProbeOffsets).
#define FOLLOW_CAMERA_PROBE_COUNT 5

// The seconds since the target was last in sight before it is looked for again, and before the camera snaps.
f32 g_followCameraSightCheckDelay = 0.5f;
f32 g_followCameraOutOfSightDelay = 2.0f;
s32 g_followCameraPushDisabled = 0;
// The settings of a new zone, and of the follow camera without one: 450 back and 125 up from the target.
FollowCameraSettings g_cameraZoneSettingsDefaults = {
    -450.0f, { 0 },
    { { { 0, 1.0f, 0 } }, { { 0, 1.0f, 0 } }, { { 125.0f, 1.0f, 0 } } },
    { { -F32_MAX, F32_MAX }, { -F32_MAX, F32_MAX }, { -F32_MAX, F32_MAX } },
    0, -0.1f,
    1.0f, 1.0f, 1.0f, { 0 },
    1.0f, 1.0f, 1.0f, { 0 },
    1.0f, 1.0f, { 0 }
};
PaddedQuadratic g_cameraZoneLeadCurveDefault = { { 0.0f, 0.5f, 0.0f } };
ValueRange g_cameraZoneLeadRangeDefault = { 0, F32_MAX };
// The fastest the camera swings with the target's motion, and turns by the stick, in radians a second.
f32 g_followCameraTurnLimit = 2.5f;
f32 g_followCameraStickTurnSpeed = 2.5f;
f32 g_followCameraStickTurnAcceleration = 15.0f;
// The swing is up to twice as fast while the left stick points at the camera.
PaddedQuadratic g_followCameraTurnBoostCurve = { { 1.0f, -2.0f, -2.0f } };
ValueRange g_followCameraTurnBoostRange = { 1.0f, 2.0f };
RampProfile g_followCameraDriftRamp = { 0.5f, 0.0f, 0.5f, 0.0f };
// The swing's share by the seconds since the player last turned the camera.
PaddedQuadratic g_followCameraTurnResumeCurve = { { 0.0f, 1.0f, 0.0f } };
RampProfile g_followCameraTurnScaleRamp = { 4.0f, 0.0f, 0.25f, 0.0f };
RampProfile g_followCameraRecenterRamp = { 2.5f, 0.0f, 0.35f, 15.0f };
// The points of the target, seen from the camera, that the camera looks for: one is enough.
Vec4 g_followCameraProbeOffsets[] = {
    { 0, 0, 0, 0 },
    { 0, -50.0f, 0, 0 },
    { 0, 50.0f, 0, 0 },
    { 0, 0, 75.0f, 0 },
    { 0, 0, -50.0f, 0 },
};

// The zone's settings, or the default ones without a zone.
FollowCameraSettings* GetCameraZoneSettings(CameraZone* self)
{
    return self ? &self->cameraSettings : &g_cameraZoneSettingsDefaults;
}

// The placement curves BlendFollowCameraLookPoint makes for itself.
struct PlacementCurves {
    PaddedQuadratic axis[3];
    void Clear() { FillMemory(this, 0, (s32)sizeof(*this)); }
};

// Computes the point the follow camera looks at: between the target and its look-ahead position, then drawn
// toward the zone's rail by the settings' look scales.
void BlendFollowCameraLookPoint(FollowCameraSettings* settings, CameraTargetPose* targetPose, Vec4* out, CameraZone* zone)
{
    f32 lookAheadBlend = settings->lookAheadBlend;
    Vu0::Q(*out) = Vu0::MulXSum(Vu0::Q(targetPose->pose.position), Vu0::Scalar(1.0f - lookAheadBlend),
                                Vu0::Q(targetPose->lookAheadPosition), Vu0::Scalar(lookAheadBlend));
    if (zone) {
        Vec4 railPlace;
        PlacementCurves scales;
        Vec4 railDirection;
        scales.Clear();
        scales.axis[0].c[1] = settings->lookScaleX;
        scales.axis[1].c[1] = settings->lookScaleY;
        scales.axis[2].c[1] = settings->lookScaleZ;
        // The scales are along the rail's axes, whatever frame the zone's own curves are in
        s32 savedCylindrical = zone->usesCylindricalFrame;
        zone->usesCylindricalFrame = 0;
        ComputeCameraZoneRailCoordinates(zone, out, &railPlace, &railDirection);
        PlaceFollowCameraOnRail(zone->railPosition, 0.0f, zone, &railPlace.x, scales.axis,
                                g_cameraZoneSettingsDefaults.placementRanges, FOLLOW_CAMERA_MODE_FORWARD, out);
        zone->usesCylindricalFrame = savedCylindrical;
    }
}

// Sets a camera zone's defaults. Its group is always active: Sly may be in it anywhere.
void InitCameraZone(CameraZone* self)
{
    InitPlacedObject(self);
    self->cameraSettings = g_cameraZoneSettingsDefaults;
    self->returnDriftRampTime = 2.0f;
    self->returnDriftSpeed = 1.0f;
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    self->enterDriftRampTime = 2.0f;
    self->enterDriftSpeed = 1.0f;
    self->turnAxisOverride = CAMERA_TURN_AXIS_FROM_POSE;
    self->leadCurve = g_cameraZoneLeadCurveDefault;
    self->leadRange = g_cameraZoneLeadRangeDefault;
    self->forcedState = CAMERA_ZONE_NOT_FORCED;
}

// Takes the zone out of the world: switched off, with no state update left in the queue.
void UnregisterCameraZone(CameraZone* self)
{
    UnregisterPlacedObject(self);
    SetCameraZoneState(self, CAMERA_ZONE_STATE_OFF);
    RemoveQueuedCalls(self->world, QUEUED_CALL_MATCH_ARG, NULL, self, -1, 0);
}

// Reads a camera zone: its place, its volume, its rail (a curve, or else a fixed frame) and its properties.
void LoadCameraZone(CameraZone* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    ReadVolumeTree(stream, &self->planeCount, &self->planes, &self->nodeCount, &self->volumeTree);
    s32 curveIndex = ReadStreamS8(stream);
    if (curveIndex != -1) {
        PathCurve* curve = CreatePathCurve(curveIndex);
        self->curve = curve;
        if (curve->vt->read) {
            curve->vt->read(curve, stream);
        }
        self->unusedRailLength = self->curve->lengths[self->curve->count - 1];
    } else {
        ReadStreamRotation(stream, &self->fixedFrame);
        ReadStreamVector3(stream, &self->frameOrigin);
        self->unusedRailLength = 0.0f;
    }
    // Only a curve can be followed both ways
    self->allowedModes = self->curve ? (FOLLOW_CAMERA_MODE_RAIL | FOLLOW_CAMERA_MODE_FREE)
                                     : (FOLLOW_CAMERA_MODE_FORWARD | FOLLOW_CAMERA_MODE_FREE);
    ReadPropertyRecords(self, stream);
}

// Starts the zone as the placed object it is.
void StartCameraZone(CameraZone* self)
{
    StartPlacedObject(self);
}

// Switches the zone: on, it pushes the follow camera with its own settings; off, it takes it back. Either way the
// zone's script is told.
void SetCameraZoneState(CameraZone* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    switch (state) {
    case CAMERA_ZONE_STATE_ON:
        PushCameraController(g_camera, self->controllerPriority + CAMERA_PRIORITY_ZONE, &g_camera->followController,
                             self->watchedControllable, self);
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
        break;
    case CAMERA_ZONE_STATE_OFF:
        RemoveCameraControllers(g_camera, CAMERA_MATCH_ARGUMENT, -1, NULL, NULL, self);
        TriggerScriptEvent(self, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
        break;
    }
    self->state = state;
    self->stateChangeTime = g_gameClock.time;
}

// Holds the zone in a state, or with CAMERA_ZONE_NOT_FORCED lets it follow the active controllable again, and
// updates it at once.
void SetCameraZoneForcedState(CameraZone* self, s32 value)
{
    if (value != self->forcedState) {
        self->forcedState = value;
        UpdateCameraZoneState(self, 0, 0);
    }
}

// Switches the zone by where the active controllable is, unless it is forced. A zone that does not
// update in the air stays as it is while Sly jumps, so that the camera does not change in mid-leap, except on
// a snap. Another controllable taking over switches the zone off first. A queued call (QueuedCallFn).
void UpdateCameraZoneState(CameraZone* self, s32 unusedSecond, s32 unusedThird)
{
    Vec4 localPos;
    Controllable* active = GetActiveControllable();
    if (!active) {
        return;
    }
    if (active != self->watchedControllable) {
        SetCameraZoneState(self, CAMERA_ZONE_STATE_OFF);
        self->watchedControllable = active;
    }
    s32 state;
    if (self->forcedState == CAMERA_ZONE_NOT_FORCED) {
        TransformPointBetweenFrames(NULL, self, &active->worldPos, &localPos);
        state = IsPointInsideFaceTree(self->volumeTree, &localPos) != 0;
    } else {
        state = self->forcedState;
    }
    if (self->updatesInAir == 0 && active == g_player && g_player->state == PLAYER_STATE_AIR
        && g_camera->snapping == 0 && self->forcedState == CAMERA_ZONE_NOT_FORCED) {
        return;
    }
    SetCameraZoneState(self, state);
}

// Per-frame update: queues the update of the zone's state for when everything has moved, unless it is forced off.
void UpdateCameraZone(CameraZone* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    if (self->forcedState != CAMERA_ZONE_STATE_OFF) {
        AppendQueuedCall(self->world, (QueuedCallFn)UpdateCameraZoneState, self, 0, 0);
    }
}

// Draws the zone as the placed object it is.
void DrawCameraZone(CameraZone* self, Camera* camera, FadedTransform* transform)
{
    DrawPlacedObject(self, camera, transform);
}

// Freezes or thaws the zone; a frozen one is off.
void SetCameraZoneFrozen(CameraZone* self, s32 frozen)
{
    SetPlacedObjectFrozen(self, frozen);
    if (frozen != 0) {
        SetCameraZoneState(self, CAMERA_ZONE_STATE_OFF);
    }
}

// Sets how much the look point follows the target off the rail; its height always does.
void SetCameraZoneLookScale(CameraZone* self, f32 scale)
{
    self->cameraSettings.lookScaleX = self->cameraSettings.lookScaleY = scale;
    self->cameraSettings.lookScaleZ = 1.0f;
}

// Computes a world point's place in the rail's frame at the zone's rail position, and in *dir the rail's
// direction there, in the zone's own frame.
void ComputeCameraZoneRailCoordinates(CameraZone* self, Vec4* point, Vec4* out, Vec4* dir)
{
    Vec4 localPoint;
    Vec4 railPoint;
    Mat3 railFrame;
    TransformPointBetweenFrames(NULL, self, point, &localPoint);
    if (self->curve) {
        if (self->curve->vt->sampleAtLength) {
            self->curve->vt->sampleAtLength(self->curve, self->railPosition, &railPoint, dir);
        }
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &railFrame);
        Vu0::Q(*out) = Vu0::RotateTransposed(railFrame, Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(railPoint)));
    } else if (self->hasCircularRail != 0) {
        Vec4 radial;
        ComputePolarOffset(&radial, self->railPosition / self->railRadius, self->railRadius, 0.0f);
        Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(self->railCenter), Vu0::Q(radial));
        u128 tangent = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(radial));
        Vu0::Q(*dir) = Vu0::DivX(tangent, Vu0::Length(tangent));
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &railFrame);
        Vu0::Q(*out) = Vu0::RotateTransposed(railFrame, Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(railPoint)));
    } else {
        *dir = g_unitXVector;
        Vu0::Q(*out) = Vu0::RotateTransposed(self->fixedFrame, Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(self->frameOrigin)));
    }
}

// Where along the rail the camera is, offset from the target's place there the way the target faces.
static inline f32 GetCameraRailPosition(f32 railPosition, f32 offset, s32 mode)
{
    return (mode != FOLLOW_CAMERA_MODE_FORWARD) ? railPosition - offset : railPosition + offset;
}

// Computes the follow camera's place in the world for a target at railPlace in the rail's frame: its own place
// there comes from the curves and ranges, offset along the rail. mode is FOLLOW_CAMERA_MODE_FORWARD, or
// FOLLOW_CAMERA_MODE_BACKWARD for the mirrored place of a target that faces the other way.
void PlaceFollowCameraOnRail(f32 railPosition, f32 offset, CameraZone* self, f32* railPlace, PaddedQuadratic* curves,
                             ValueRange* ranges, s32 mode, Vec4* out)
{
    Vec4 railOffset;
    Vec4 dir;
    Vec4 railPoint;
    Mat3 railFrame;
    Vec4 rotated;
    f32* coordinate = &railOffset.x;
    for (s32 i = 0; i < 3; i++) {
        *coordinate++ = ranges->Clamp(curves->Eval(*railPlace));
        railPlace++;
        ranges++;
        curves++;
    }
    if (mode == FOLLOW_CAMERA_MODE_BACKWARD) {
        railOffset.x = -railOffset.x;
    }
    if (self->usesCylindricalFrame != 0) {
        ComputePolarOffset(&railOffset, railOffset.x, railOffset.y, railOffset.z);
    }
    if (self->curve) {
        f32 cameraPosition = GetCameraRailPosition(railPosition, offset, mode);
        if (self->curve->vt->sampleAtLength) {
            self->curve->vt->sampleAtLength(self->curve, cameraPosition, &railPoint, &dir);
        }
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &railFrame);
        Vu0::Q(rotated) = Vu0::Rotate(railFrame, Vu0::Q(railOffset));
    } else if (self->hasCircularRail != 0) {
        f32 circumference = self->railRadius * TWO_PI;
        f32 cameraPosition = GetCameraRailPosition(railPosition, offset, mode);
        f32 wrapped = FloatRemainder(cameraPosition, circumference);
        ComputePolarOffset(&railPoint, wrapped / self->railRadius, self->railRadius, 0.0f);
        u128 tangent = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(railPoint));
        Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(railPoint), Vu0::Q(self->railCenter));
        Vu0::Q(dir) = Vu0::DivX(tangent, Vu0::Length(tangent));
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &railFrame);
        Vu0::Q(rotated) = Vu0::Rotate(railFrame, Vu0::Q(railOffset));
    } else {
        railOffset.x += offset;
        railPoint = self->frameOrigin;
        Vu0::Q(rotated) = Vu0::Rotate(self->fixedFrame, Vu0::Q(railOffset));
    }
    Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(railPoint), Vu0::Q(rotated));
    TransformPointBetweenFrames(self, NULL, &railPoint, out);
}

// Starts the follow camera on a zone, or on none, from where the camera is now, unless the zone snaps it into
// place. The zone's field of view, if it has one, takes over.
void ActivateFollowCameraController(FollowCameraController* self, CameraZone* zone)
{
    CameraTargetPose targetPose;
    Vec4 blended;
    Vec4 localPoint;
    Vec4 lookPoint;
    Vec4 offset;
    Camera* cam = self->owner;
    self->justActivated = 1;
    self->zone = zone;
    Collider* target = cam->controllers[0].target;
    FollowCameraSettings* settings = GetCameraZoneSettings(zone);
    GetCameraTargetPose(cam, target, &targetPose, 0.0f);
    BlendFollowCameraLookPoint(settings, &targetPose, &blended, NULL);
    // The look point depends on the rail position, which is found from the look point off the rail
    if (zone) {
        if (zone->curve) {
            TransformPointBetweenFrames(NULL, zone, &blended, &localPoint);
            if (zone->curve->vt->findNearestPoint) {
                zone->curve->vt->findNearestPoint(zone->curve, &localPoint, NULL, NULL, NULL, NULL, &zone->railPosition);
            }
        } else if (zone->hasCircularRail != 0) {
            UpdateCameraZoneRailPosition(self, &targetPose);
        }
        BlendFollowCameraLookPoint(settings, &targetPose, &blended, zone);
    }
    // The near plane, not the eye, is what keeps clear of the geometry
    Vu0::Q(lookPoint) = Vu0::Add(Vu0::Q(blended), Vu0::Q(g_camera->lookOffset));
    ConvertOffsetToCylindrical(&cam->position, &lookPoint, &self->angle, &self->distance, &self->height);
    f32 reach = Fpu::Sqrt(self->distance * self->distance + self->height * self->height);
    f32 scale = (reach - cam->nearDistance) / reach;
    self->distance *= scale;
    self->height *= scale;
    ComputePolarOffset(&offset, self->angle, self->distance, self->height);
    Vu0::Q(self->placedPosition) = Vu0::Add(Vu0::Q(lookPoint), Vu0::Q(offset));
    self->mode = FOLLOW_CAMERA_MODE_NONE;
    if (zone && zone->snapsCamera != 0) {
        SnapCamera(cam, NULL);
    }
    self->lastSeenTime = g_gameClock.time;
    self->returnDelayStart = g_gameClock.time;
    self->lastTurnTime = g_gameClock.time - FOLLOW_CAMERA_RETURN_TURN_DELAY;
    self->enterDriftDone = 0;
    if (zone && zone->fieldOfViewOverride != 0.0f) {
        zone->savedFieldOfView = g_camera->fieldOfViewGoal;
        g_camera->fieldOfViewGoal = zone->fieldOfViewOverride;
    }
    SetCameraAimOffsetFromScreenPoint(cam, &lookPoint, settings->screenOffsetX, settings->screenOffsetY);
}

// Leaves the zone, and restores the field of view it overrode.
void DeactivateFollowCameraController(FollowCameraController* self, void* arg)
{
    CameraZone* zone = self->zone;
    if (zone && zone->fieldOfViewOverride != 0.0f) {
        g_camera->fieldOfViewGoal = zone->savedFieldOfView;
    }
    self->zone = NULL;
}

// The follow camera starts only when it is activated.
void HandleFollowCameraControllerPushed(FollowCameraController* self, void* arg)
{
}

// The follow camera ends when it is deactivated.
void HandleFollowCameraControllerRemoved(FollowCameraController* self, void* arg) {}

// Moves the zone's rail position along with the target: the nearest length along a curve, searched for near
// the last one, or the arc length round a circle.
void UpdateCameraZoneRailPosition(FollowCameraController* self, CameraTargetPose* targetPose)
{
    Vec4 blended;
    Vec4 localPoint;
    Vec4 delta;
    CameraZone* zone = self->zone;
    if (!zone || (!zone->curve && !zone->hasCircularRail)) {
        return;
    }
    BlendFollowCameraLookPoint(GetCameraZoneSettings(zone), targetPose, &blended, NULL);
    TransformPointBetweenFrames(NULL, zone, &blended, &localPoint);
    if (zone->curve) {
        if (zone->curve->vt->findNearestNearLength) {
            zone->curve->vt->findNearestNearLength(zone->curve, &localPoint, zone->railPosition, NULL, NULL, NULL, NULL,
                                                   &zone->railPosition);
        }
    } else {
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(zone->railCenter));
        f32 angle = ArctangentOfRatio(delta.y, delta.x);
        if (angle < 0.0f) {
            angle += TWO_PI;
        }
        zone->railPosition = angle * zone->railRadius;
    }
}

// Makes v unit length, or the fallback when it is too short. Returns the length it had.
static inline Vu0::Vec NormalizeWithLength(Vec4* v, const u128& fallback)
{
    Vu0::Vec original = Vu0::Vec::Of(*v);
    Vu0::Vec length = Vu0::Length(original);
    if (Vu0::ToFloat(length) < 0.0001f) {
        Vu0::Set(*v, fallback);
    } else {
        Vu0::Set(*v, Vu0::DivX(original, length).q);
    }
    return length;
}

// How fast the camera drifts along with a lead: in proportion to the lead's length on the ground, up to 1.
static inline f32 ComputeDriftSpeed(const Vec4* lead, f32 scale)
{
    f32 fullSpeed = 1.0f;
    return MinF(fullSpeed, Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(*lead), Vu0::Q(*lead)))) * scale);
}

// Whether the camera has just swung onto one of the rail's two angles: it crossed it since the last update, or
// sits on it, and is not on the far side of the circle.
#define FOLLOW_CAMERA_HAS_REACHED_SIDE(lastAngle, lastSideAngle, angle, sideAngle)              \
    ((WrapAngle((lastAngle) - (lastSideAngle)) * WrapAngle((angle) - (sideAngle)) <= 0.0f || \
      fabsf(WrapAngle((angle) - (sideAngle))) < 0.0001f) &&                    \
     fabsf(WrapAngle((angle) - (sideAngle))) < HALF_PI)

// Per-frame update of the follow camera. It stays behind or ahead of the target along the zone's rail, or
// swings round it with its motion. The right stick turns it by hand and the stick's button turns it to where
// the target faces; left alone, it drifts back to the rail.
void UpdateFollowCameraController(FollowCameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
    // The player turns the camera in real time, whatever the game's speed, but for the map screen's
    f32 step = (g_warpMenu.open != 0) ? g_gameClock.dt : g_gameClock.step;
    Camera* cam = self->owner;
    CameraZone* zone = self->zone;
    Player* target = (Player*)cam->controllers[0].target;
    s32 allowedModes;
    s32 enterDriftEnabled;
    s32 returnDriftEnabled;
    if (zone) {
        allowedModes = zone->allowedModes;
        enterDriftEnabled = zone->enterDriftEnabled;
        returnDriftEnabled = zone->returnDriftEnabled;
    } else {
        allowedModes = FOLLOW_CAMERA_MODE_FREE;
        enterDriftEnabled = returnDriftEnabled = 0;
    }
    UpdateCameraZoneRailPosition(self, targetPose);
    FollowCameraSettings* settings = GetCameraZoneSettings(zone);
    Vec4 blended;
    Vec4 lookPoint;
    BlendFollowCameraLookPoint(settings, targetPose, &blended, zone);
    // The player's state may choose the look point: the look offset springs there
    if (target == g_player && target->cameraSpringMode == CAMERA_SPRING_LOOK_POINT) {
        Vec4 goal;
        Vu0::Q(goal) = Vu0::Sub(Vu0::Q(target->cameraLookPoint), Vu0::Q(blended));
        SpringCameraVector(g_camera, &g_camera->lookOffset, &g_camera->lookVelocity, &goal, 8.0f, -6.0f, dt);
    }
    Vu0::Q(lookPoint) = Vu0::Add(Vu0::Q(blended), Vu0::Q(g_camera->lookOffset));
    self->turnScale = ApproachValueWithRamp(
        self->turnScale, (targetPose->pose.flags & COLLIDER_POSE_FLAG_NO_CAMERA_TURN) ? 0.0f : settings->turnRate, dt,
        &g_followCameraTurnScaleRamp.ramp, NULL);
    self->returnDelayStart = MaxF(targetPose->pose.stampTime, self->returnDelayStart);
    Vec4 railPlace;
    Vec4 railDirection;
    Vec4 forwardPlace;
    Vec4 backwardPlace;
    f32 forwardAngle, forwardDistance, forwardHeight;
    f32 backwardAngle, backwardDistance, backwardHeight;
    // The rail's places for the camera, around the look point: one behind the target as it goes forward along
    // the rail and one as it comes back
    if (zone && (allowedModes & FOLLOW_CAMERA_MODE_RAIL)) {
        ComputeCameraZoneRailCoordinates(zone, &blended, &railPlace, &railDirection);
        if (zone->usesCylindricalFrame != 0) {
            ConvertOffsetToCylindrical(&railPlace, &g_zeroVector, &railPlace.x, &railPlace.y, &railPlace.z);
            if (self->justActivated == 0) {
                railPlace.x += ClampToMagnitude(WrapAngle(self->frameAngle - railPlace.x), zone->frameAngleStepLimit);
            }
            self->frameAngle = railPlace.x;
        }
        if (allowedModes & FOLLOW_CAMERA_MODE_FORWARD) {
            PlaceFollowCameraOnRail(zone->railPosition, zone->cameraSettings.distance, zone, &railPlace.x,
                                    zone->cameraSettings.placementCurves, zone->cameraSettings.placementRanges,
                                    FOLLOW_CAMERA_MODE_FORWARD, &forwardPlace);
            ConvertOffsetToCylindrical(&forwardPlace, &lookPoint, &forwardAngle, &forwardDistance, &forwardHeight);
        }
        if (zone->allowedModes & FOLLOW_CAMERA_MODE_BACKWARD) {
            PlaceFollowCameraOnRail(zone->railPosition, zone->cameraSettings.distance, zone, &railPlace.x,
                                    zone->cameraSettings.placementCurves, zone->cameraSettings.placementRanges,
                                    FOLLOW_CAMERA_MODE_BACKWARD, &backwardPlace);
            ConvertOffsetToCylindrical(&backwardPlace, &lookPoint, &backwardAngle, &backwardDistance, &backwardHeight);
        }
    }
    // A snap puts the camera behind the target, on the rail if there is one, or at the angle it was given
    if (self->justActivated != 0) {
        self->mode = FOLLOW_CAMERA_MODE_FREE;
    }
    if (cam->snapping != 0) {
        if (cam->hasSnapAngle != 0) {
            self->mode = FOLLOW_CAMERA_MODE_FREE;
            self->angle = cam->snapAngle;
        } else if (!(allowedModes & FOLLOW_CAMERA_MODE_RAIL)) {
            self->mode = FOLLOW_CAMERA_MODE_FREE;
            self->angle = targetPose->pose.heading;
        } else if (!(allowedModes & FOLLOW_CAMERA_MODE_BACKWARD)) {
            self->mode = FOLLOW_CAMERA_MODE_FORWARD;
        } else if (allowedModes & FOLLOW_CAMERA_MODE_FORWARD) {
            f32 forwardTurn = WrapAngle(forwardAngle - targetPose->pose.heading);
            f32 backwardTurn = WrapAngle(backwardAngle - targetPose->pose.heading);
            if (fabsf(forwardTurn) < fabsf(backwardTurn)) {
                self->mode = FOLLOW_CAMERA_MODE_FORWARD;
            } else {
                self->mode = FOLLOW_CAMERA_MODE_BACKWARD;
            }
        } else {
            self->mode = FOLLOW_CAMERA_MODE_BACKWARD;
        }
        self->returnDelayStart = g_gameClock.time;
        self->lastTurnTime = g_gameClock.time - FOLLOW_CAMERA_RETURN_TURN_DELAY;
    }
    if ((self->mode & allowedModes) == 0 && self->mode > FOLLOW_CAMERA_MODE_NONE && self->mode < FOLLOW_CAMERA_MODE_RAIL) {
        self->mode = FOLLOW_CAMERA_MODE_FREE;
    }
    Vec4 lead;
    // What turns the camera: the zone's object to look at, more or less by its distance, or the target's motion
    if (zone && zone->lookAtObject) {
        Vec4 toObject;
        Vu0::Q(toObject) = Vu0::Sub(Vu0::Q(zone->lookAtObject->worldPos), Vu0::Q(targetPose->pose.position));
        toObject.z = 0.0f;
        Vu0::Vec length = NormalizeWithLength(&toObject, Vu0::Q(g_zeroVector));
        f32 distance = Vu0::ToFpuFloat(length);
        f32 leadLength = zone->leadRange.Clamp(zone->leadCurve.Eval(distance));
        Vu0::Set(lead, Vu0::MulX(Vu0::Vec::Of(toObject).q, Vu0::Scalar(leadLength)));
    } else {
        lead = targetPose->pose.dir;
    }
    f32 angle = self->angle;
    if ((pad->pressed & PAD_BUTTON_R3) && (allowedModes & FOLLOW_CAMERA_MODE_FREE)) {
        ClearPadPressedBits(pad, PAD_BUTTON_R3);
        PlaySoundEffect(FOLLOW_CAMERA_SOUND_TURN);
        self->recentering = 1;
        self->recenterAngle = WrapAngle(targetPose->pose.heading);
        self->lastTurnTime = g_gameClock.time;
        self->enterDriftDone = 1;
    } else if (!(pad->pressed & PAD_BUTTON_R3) && (allowedModes & FOLLOW_CAMERA_MODE_FREE)
               && (pad->secondStickMagnitude > 0.0f || self->angleVelocity != 0.0f || self->recentering != 0)) {
        if (self->mode != FOLLOW_CAMERA_MODE_FREE) {
            PlaySoundEffect(FOLLOW_CAMERA_SOUND_TURN);
        }
        if (pad->secondStickMagnitude > 0.0f) {
            self->recentering = 0;
        }
        if (self->recentering != 0) {
            angle = ApproachAngleLimitingAcceleration(self->angle, self->angleVelocity, self->recenterAngle, step,
                                                  &g_followCameraRecenterRamp, &self->angleVelocity);
            if (angle == self->recenterAngle) {
                self->recentering = 0;
            }
        } else {
            f32 maxChange = g_followCameraStickTurnAcceleration * step;
            f32 wanted = pad->secondStickX * fabsf(pad->secondStickX) * g_followCameraStickTurnSpeed;
            self->angleVelocity = ClampBetween(wanted, self->angleVelocity - maxChange, self->angleVelocity + maxChange);
            angle = WrapAngle(self->angle + self->angleVelocity * step);
        }
        self->mode = FOLLOW_CAMERA_MODE_FREE;
        self->lastTurnTime = g_gameClock.time;
        self->enterDriftDone = 1;
    } else if (self->mode == FOLLOW_CAMERA_MODE_FREE) {
        // Swing with the lead's part across the view (or along it, if the pose asks), less just after the
        // player turned the camera and more while Sly runs toward it
        Vec4 stick;
        Vu0::Vec stickVector;
        stickVector.q = Vu0::FromFloats(pad->stickX, pad->stickY, 0.0f);
        Vu0::V(stick) = stickVector;
        *(Vu0::Vec*)&stick = Vu0::NormalizeOr(Vu0::Vec::Of(stick), Vu0::Vec::Of(g_unitXVector));
        Vec4 toLookPoint;
        Vu0::Q(toLookPoint) = Vu0::Sub(Vu0::Q(lookPoint), Vu0::Q(cam->position));
        toLookPoint.z = 0.0f;
        f32 lookDistance = Vu0::ToFloat(NormalizeWithLength(&toLookPoint, Vu0::Q(g_unitXVector)));
        s32 turnAxis =
            (zone && zone->turnAxisOverride != CAMERA_TURN_AXIS_FROM_POSE) ? zone->turnAxisOverride : targetPose->pose.turnAxis;
        Vec4 axis;
        switch (turnAxis) {
        case CAMERA_TURN_AXIS_ACROSS:
            Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(toLookPoint));
            break;
        case CAMERA_TURN_AXIS_ALONG:
            axis = toLookPoint;
            break;
        }
        f32 turn = ClampToMagnitude(Vu0::ToFloat(Vu0::Dot(Vu0::Q(lead), Vu0::Q(axis))) / lookDistance,
                                    g_followCameraTurnLimit) * self->turnScale;
        turn *= g_followCameraTurnBoostRange.Clamp(g_followCameraTurnBoostCurve.Eval(stick.y));
        turn *= g_unitRange.Limit(g_followCameraTurnResumeCurve.Eval(g_gameClock.time - self->lastTurnTime));
        f32 freeAngle = WrapAngle(angle + turn * dt);
        if (!(allowedModes & FOLLOW_CAMERA_MODE_RAIL)) {
            angle = freeAngle;
        } else {
            // Which of the rail's places to drift to, and how much of the turn is that drift
            f32 weight;
            f32 goal;
            if (!zone->curve && zone->hasCircularRail == 0) {
                weight = 1.0f;
                goal = forwardAngle;
            } else if (target == g_player && zone == target->ownCameraZone) {
                weight = 3.0f;
                goal = forwardAngle;
            } else if (self->mode == FOLLOW_CAMERA_MODE_FORWARD) {
                weight = 1.0f;
                goal = forwardAngle;
            } else if (self->mode == FOLLOW_CAMERA_MODE_BACKWARD) {
                weight = 1.0f;
                goal = backwardAngle;
            } else {
                // The more the target faces along the rail, the stronger; a rolling Sly spins, so he faces
                // where he moves
                Vec4 forward;
                Mat3 unusedBasis;
                if (target == g_player && target->state == PLAYER_STATE_ROLL) {
                    forward = target->velocity;
                } else {
                    forward = target->worldRot.r[0];
                }
                forward.z = 0.0f;
                Vu0::Set(forward, Vu0::NormalizeOr(Vu0::Vec::Of(forward).q, Vu0::Q(g_unitXVector)));
                TransformDirectionBetweenFrames(zone, NULL, &railDirection, &railDirection);
                f32 facing = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(forward).q, Vu0::Vec::Of(railDirection).q));
                weight = facing * facing * (3.0f - fabsf(facing));
                if (!(allowedModes & FOLLOW_CAMERA_MODE_BACKWARD)) {
                    goal = forwardAngle;
                } else if (facing > 0.0f) {
                    goal = forwardAngle;
                } else {
                    goal = backwardAngle;
                }
            }
            // As fast as Sly moves, for his gait; the zone's drifts keep it moving while he stands
            f32 speed;
            if (g_player) {
                if (g_player->state == PLAYER_STATE_CONTEXT && g_player->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                    speed = ComputeDriftSpeed(&lead, 1.0f / 200.0f);
                } else {
                    speed = ComputeDriftSpeed(&lead, 1.0f / 600.0f);
                }
            } else {
                speed = 0.0f;
            }
            speed *= settings->followSpeed;
            if (returnDriftEnabled != 0) {
                f32 sinceDelay = g_gameClock.time - (self->returnDelayStart + FOLLOW_CAMERA_RETURN_DELAY);
                f32 sinceTurnDelay = g_gameClock.time - (self->lastTurnTime + FOLLOW_CAMERA_RETURN_TURN_DELAY);
                f32 rampTime = zone->returnDriftRampTime;
                f32 returnDriftSpeed = 0.0f;
                if (rampTime > 0.0f) {
                    returnDriftSpeed = ClampToRange(&g_unitRange, sinceDelay / rampTime);
                    returnDriftSpeed *= ClampToRange(&g_unitRange, sinceTurnDelay / zone->returnDriftRampTime);
                } else if (sinceDelay > 0.0f && sinceTurnDelay > 0.0f) {
                    returnDriftSpeed = 1.0f;
                }
                returnDriftSpeed *= zone->returnDriftSpeed;
                if (speed * weight < returnDriftSpeed) {
                    weight = 1.0f;
                    speed = returnDriftSpeed;
                }
            }
            if (enterDriftEnabled != 0 && self->enterDriftDone == 0) {
                f32 enterRamp;
                if (zone->enterDriftRampTime > 0.0f) {
                    enterRamp = ClampToRange(&g_unitRange, (g_gameClock.time - zone->stateChangeTime) / zone->enterDriftRampTime);
                } else {
                    enterRamp = 1.0f;
                }
                f32 enterDriftSpeed = enterRamp * zone->enterDriftSpeed;
                if (speed * weight < enterDriftSpeed) {
                    weight = 1.0f;
                    speed = enterDriftSpeed;
                }
            }
            // Blend the drift with the swing, unless the swing alone brings the camera nearer; once it reaches
            // one of the rail's places it stays there
            RampProfile driftProfile;
            driftProfile.ramp.maxSpeed = g_followCameraDriftRamp.ramp.maxSpeed * speed;
            driftProfile.ramp.endSpeed = g_followCameraDriftRamp.ramp.endSpeed * speed;
            driftProfile.ramp.rampTime = g_followCameraDriftRamp.ramp.rampTime;
            f32 driftAngle = ApproachAngleWithRamp(angle, WrapAngle(angle + WrapAngle(goal - angle)), dt,
                                                   &driftProfile.ramp, NULL);
            f32 driftMiss = fabsf(WrapAngle(goal - driftAngle));
            if (fabsf(WrapAngle(goal - freeAngle)) < driftMiss) {
                driftAngle = freeAngle;
            }
            angle = WrapAngle(angle + (1.0f - weight) * WrapAngle(freeAngle - angle) + weight * WrapAngle(driftAngle - angle));
            if (self->justActivated == 0) {
                if ((allowedModes & FOLLOW_CAMERA_MODE_FORWARD)
                    && FOLLOW_CAMERA_HAS_REACHED_SIDE(self->angle, self->lastForwardAngle, angle, forwardAngle)) {
                    self->mode = FOLLOW_CAMERA_MODE_FORWARD;
                    self->enterDriftDone = 1;
                } else if ((allowedModes & FOLLOW_CAMERA_MODE_BACKWARD)
                    && FOLLOW_CAMERA_HAS_REACHED_SIDE(self->angle, self->lastBackwardAngle, angle, backwardAngle)) {
                    self->mode = FOLLOW_CAMERA_MODE_BACKWARD;
                    self->enterDriftDone = 1;
                }
            }
        }
    }
    f32 placeAngle, placeDistance, placeHeight;
    f32 screenX;
    f32 screenY;
    // Where the camera goes and where on the screen it keeps the look point; between the rail's two places,
    // a blend of both
    switch (self->mode) {
    case FOLLOW_CAMERA_MODE_FORWARD:
        placeAngle = forwardAngle;
        placeDistance = forwardDistance;
        placeHeight = forwardHeight;
        screenX = settings->screenOffsetX;
        screenY = settings->screenOffsetY;
        break;
    case FOLLOW_CAMERA_MODE_BACKWARD:
        placeAngle = backwardAngle;
        placeDistance = backwardDistance;
        placeHeight = backwardHeight;
        screenX = -settings->screenOffsetX;
        screenY = settings->screenOffsetY;
        break;
    case FOLLOW_CAMERA_MODE_FREE:
        placeAngle = angle;
        if (!(allowedModes & FOLLOW_CAMERA_MODE_RAIL)) {
            placeDistance = fabsf(settings->distance);
            placeHeight = settings->placementCurves[2].c[0];
            screenX = settings->screenOffsetX;
            screenY = settings->screenOffsetY;
        } else {
            f32 blend;
            if (!(allowedModes & FOLLOW_CAMERA_MODE_BACKWARD)) {
                blend = 1.0f;
            } else if ((allowedModes & FOLLOW_CAMERA_MODE_FORWARD) == 0) {
                blend = 0.0f;
            } else {
                // Unwrap the two angles so that the camera's lies between them
                if (forwardAngle > self->angle && backwardAngle > self->angle) {
                    if (backwardAngle < forwardAngle) {
                        forwardAngle -= TWO_PI;
                    } else {
                        backwardAngle -= TWO_PI;
                    }
                } else if (forwardAngle < self->angle && backwardAngle < self->angle) {
                    if (forwardAngle < backwardAngle) {
                        forwardAngle += TWO_PI;
                    } else {
                        backwardAngle += TWO_PI;
                    }
                }
                blend = (self->angle - backwardAngle) / (forwardAngle - backwardAngle);
                blend = blend * blend * (3.0f - (2.0f * blend));
            }
            f32 otherBlend = 1.0f - blend;
            placeDistance = blend * forwardDistance + otherBlend * backwardDistance;
            placeHeight = blend * forwardHeight + otherBlend * backwardHeight;
            screenX = blend * settings->screenOffsetX + otherBlend * -settings->screenOffsetX;
            screenY = settings->screenOffsetY;
        }
        break;
    }
    if (cam->snapping == 0) {
        self->distanceVelocity = (settings->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * self->distanceVelocity
                               + (placeDistance - self->distance) * settings->springStiffness * g_cameraAimSpringStiffness * dt;
        placeDistance = self->distance + self->distanceVelocity * dt;
        self->heightVelocity = (settings->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * self->heightVelocity
                             + (placeHeight - self->height) * settings->springStiffness * g_cameraAimSpringStiffness * dt;
        placeHeight = self->height + self->heightVelocity * dt;
    } else {
        self->distanceVelocity = self->heightVelocity = 0.0f;
    }
    Vec4 offset;
    ComputePolarOffset(&offset, placeAngle, placeDistance, placeHeight);
    Vec4 pos;
    Vu0::Set(pos, Vu0::Add(Vu0::Q(lookPoint), Vu0::Q(offset)));
    if (!zone || zone->skipsGeometryPush == 0) {
        if (cam->snapping != 0) {
            if (cam->hasSnapAngle == 0) {
                FindFreeFollowCameraPlace(self, &lookPoint, &pos, &pos);
            }
        } else if (g_followCameraPushDisabled == 0) {
            PushCameraOutOfGeometry(cam, &self->placedPosition, &pos, &pos);
        }
    }
    // That was the place of the near plane; the eye is behind it
    ConvertOffsetToCylindrical(&pos, &lookPoint, &placeAngle, &placeDistance, &placeHeight);
    self->placedPosition = pos;
    ComputePolarOffset(&offset, placeAngle, placeDistance, placeHeight);
    f32 length = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(offset)));
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(lookPoint), Vu0::MulX(Vu0::Q(offset), Vu0::Scalar((length + cam->nearDistance) / length)));
    AimCameraAtPointWithSpring(cam, &lookPoint, &pos, screenX, screenY);
    self->angle = placeAngle;
    self->distance = placeDistance;
    self->height = placeHeight;
    self->lastForwardAngle = forwardAngle;
    self->lastBackwardAngle = backwardAngle;
    FadeCameraObstructingParts(cam);
    self->justActivated = 0;
    CheckFollowCameraTargetInSight(self, &lookPoint);
}

// Snaps the camera when it has not seen the target for g_followCameraOutOfSightDelay. A camera that may pass
// through the geometry never looks, and a scene counts as seeing it.
void CheckFollowCameraTargetInSight(FollowCameraController* self, Vec4* center)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 nearPoint;
    Vec4 probes[FOLLOW_CAMERA_PROBE_COUNT];
    Mat3 basis;
    s32 count;
    Collider** list;
    f32 spanEnd;
    u32 i;
    Camera* cam = self->owner;
    Collider* target = cam->controllers[0].target;
    if (g_padSelectFlags & PAD_SELECT_SCENE) {
        self->lastSeenTime = g_gameTime;
        return;
    }
    if ((self->zone && self->zone->skipsGeometryPush != 0) || g_followCameraPushDisabled != 0) {
        return;
    }
    if (g_gameClock.time - self->lastSeenTime < g_followCameraSightCheckDelay) {
        return;
    }
    // The probes stand around the target, facing the camera.
    // Bug: the box's top grows from its bottom, not from the top so far, so it only holds the last probe for sure.
    lo = hi = cam->position;
    Vu0::V(basis.r[2]) = Vu0::Vec::Of(g_unitZVector);
    Vu0::Vec side = Vu0::NormalizeOr(
        Vu0::Cross(Vu0::Vec::Of(g_unitZVector), Vu0::Sub(Vu0::Vec::Of(target->worldPos), Vu0::Vec::Of(cam->position))),
        Vu0::Vec::Of(g_unitXVector));
    Vu0::Q(basis.r[1]) = side.q;
    Vu0::V(basis.r[0]) = Vu0::Cross(Vu0::Vec::Of(basis.r[2]), side);
    for (i = 0; i < FOLLOW_CAMERA_PROBE_COUNT; i++) {
        Vu0::Vec probe = Vu0::Add(Vu0::Vec::Of(target->worldPos),
                                  Vu0::Rotate(basis, Vu0::Vec::Of(g_followCameraProbeOffsets[i])));
        Vu0::V(lo) = Vu0::Min(Vu0::Vec::Of(lo), probe);
        Vu0::V(hi) = Vu0::Max(Vu0::Vec::Of(lo), probe);
        Vu0::Q(probes[i]) = probe.q;
    }
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, NULL, &lo, &hi, (ColliderFilterFn)HasCameraTree, NULL, &count, &list);
    for (i = 0; i < FOLLOW_CAMERA_PROBE_COUNT; i++) {
        ProjectPointToCamera(cam, &probes[i], &nearPoint);
        nearPoint.z = cam->nearDistance;
        UnprojectCameraPoint(cam, &nearPoint.x, &nearPoint);
        if (FindFirstFreeSpan(count, list, &probes[i], &nearPoint, 0.0f, NULL, &spanEnd) != 0 && spanEnd >= 1.0f) {
            self->lastSeenTime = g_gameClock.time;
            break;
        }
    }
    PopBackMemoryMark();
    if (g_followCameraOutOfSightDelay < g_gameClock.time - self->lastSeenTime) {
        QueueCameraSnap(cam);
    }
}

// The clearance of a hit of a camera that stands still (MeshHitClearanceFn): how far the sphere is from the mesh.
f32 GetHitDepth(void* context, void* center, void* value, MeshHitEntry* hit)
{
    return hit->depth;
}

// Finds a place for a snapping camera that sees the target: the wanted one, or if the geometry hides it, the
// best of those round the look point (from), at the same distance and height.
void FindFreeFollowCameraPlace(FollowCameraController* self, Vec4* from, Vec4* wanted, Vec4* out)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 freePoint;
    Vec4 best;
    s32 count;
    Collider** list;
    f32 spanLo;
    f32 spanHi;
    f32 wantedAngle;
    f32 wantedDistance;
    f32 wantedHeight;
    Camera* cam = self->owner;
    Collider* target = cam->controllers[0].target;
    PushBackMemoryMark();
    Vu0::Q(lo) = Vu0::Min(Vu0::Q(*from), Vu0::Min(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    Vu0::Q(hi) = Vu0::Max(Vu0::Q(*from), Vu0::Max(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    GatherCollidersInBox(g_currentWorld, NULL, &lo, &hi, (ColliderFilterFn)HasCameraTree, NULL, &count, &list);
    // Look from a free point, as the target itself may stand in the geometry.
    // Bug: when the geometry covers the whole way, spanLo and spanHi keep what the last search left, at first garbage.
    FindNearestFreePointAround(count, list, &target->worldPos, &freePoint, 500.0f);
    FindFirstFreeSpan(count, list, &freePoint, wanted, 0.0f, &spanLo, &spanHi);
    if (spanHi < 1.0f) {
        Vec4 offset;
        Vec4 candidate;
        Vec4 bestFree;
        self->mode = FOLLOW_CAMERA_MODE_FREE;
        ConvertOffsetToCylindrical(wanted, from, &wantedAngle, &wantedDistance, &wantedHeight);
        f32 bestScore = F32_MAX;
        f32 angle = 0.0f;
        // Try both sides in turn, wider each time, preferring a clear view and then a small angle, until
        // even a clear view at a wider angle would score worse
        do {
            ComputePolarOffset(&offset, wantedAngle + angle, wantedDistance, wantedHeight);
            Vu0::Q(candidate) = Vu0::Add(Vu0::Q(*from), Vu0::Q(offset));
            FindFirstFreeSpan(count, list, &freePoint, &candidate, 0.0f, &spanLo, &spanHi);
            f32 score = (1.25f - spanHi) * (fabsf(angle) + 27.0f * RADIANS_PER_DEGREE);
            if (score < bestScore) {
                bestScore = score;
                Vu0::Q(bestFree) = Vu0::MulXSum(Vu0::Q(freePoint), Vu0::Scalar(1.0f - spanHi), Vu0::Q(candidate),
                                                Vu0::Scalar(spanHi));
            }
            angle = (angle <= 0.0f) ? -angle + PI / 11.0f : -angle;
            if (bestScore < (fabsf(angle) + 27.0f * RADIANS_PER_DEGREE) * 0.25f) {
                break;
            }
        } while (angle < PI);
        best = bestFree;
    } else {
        Vu0::Q(best) = Vu0::MulXSum(Vu0::Q(freePoint), Vu0::Scalar(1.0f - spanHi), Vu0::Q(*wanted), Vu0::Scalar(spanHi));
    }
    // Clear of the geometry; where that push is itself blocked, stop halfway into the free part
    ComputeConstrainedPushOut(cam, count, list, GetHitDepth, cam->nearClearance, cam->nearClearance, &best, &best, out);
    FindFirstFreeSpan(count, list, &best, out, 0.0f, &spanLo, &spanHi);
    if (spanHi != 1.0f) {
        f32 blend = (spanLo + spanHi) * 0.5f;
        Vu0::Q(*out) = Vu0::MulXSum(Vu0::Q(best), Vu0::Scalar(1.0f - blend), Vu0::Q(*out), Vu0::Scalar(blend));
    }
    PopBackMemoryMark();
}

// Links one of a node's two children by its index in the table, -1 for none.
static inline void SetChild(FaceTreeNode* node, s32 side, FaceTreeNode* nodes, s32 index)
{
    if (index == -1) {
        node->children[side] = NULL;
    } else {
        node->children[side] = &nodes[index];
    }
}

// Reads the face tree of a volume: its planes, then the nodes that split space by them.
void ReadVolumeTree(BufferedStream* stream, s32* planeCountOut, FaceTreePlane** planesOut, s32* nodeCountOut,
                    FaceTreeNode** nodesOut)
{
    s32 planeCount = ReadStreamU16(stream);
    FaceTreePlane* planes = (FaceTreePlane*)AllocateFrontMemory(planeCount * sizeof(FaceTreePlane));
    for (s32 i = 0; i < planeCount; i++) {
        planes[i].dist = ReadStreamFloat(stream);
        ReadStreamVector3(stream, &planes[i].normal);
    }
    s32 nodeCount = ReadStreamU16(stream);
    FaceTreeNode* nodes = (FaceTreeNode*)AllocateFrontMemory(nodeCount * sizeof(FaceTreeNode));
    for (s32 i = 0; i < nodeCount; i++) {
        FaceTreeNode* node = &nodes[i];
        node->plane = &planes[ReadStreamU16(stream)];
        SetChild(node, 0, nodes, ReadStreamS16(stream));
        SetChild(node, 1, nodes, ReadStreamS16(stream));
    }
    *planeCountOut = planeCount;
    *planesOut = planes;
    *nodeCountOut = nodeCount;
    *nodesOut = nodes;
}

// Whether a point is inside a volume: whether its walk down the tree ends behind a plane.
s32 IsPointInsideFaceTree(FaceTreeNode* self, Vec4* point)
{
    while (self) {
        FaceTreePlane* plane = self->plane;
        if (Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(plane->normal), Vu0::Q(*point))) - plane->dist < 0.0f) {
            self = self->back;
            if (!self) {
                return 1;
            }
        } else {
            self = self->front;
            if (!self) {
                return 0;
            }
        }
    }
    return 0;
}

// Starts with no world wanted and none loaded.
WorldLoadRequest::WorldLoadRequest()
{
    key = NULL;
    flags = 0;
    arrivalScopeId = arrivalPointId = OBJECT_ID_NONE;
    FillMemory(&current, 0, sizeof(current));
}

WorldLoadRequest g_worldLoadRequest;

// Asks for a world to be loaded before the next frame, unless a load is already waiting.
void QueueWorldLoad(WorldLoadRequest* self, const DiscFileKey* key, s32 arrivalPointId, s32 arrivalScopeId, s32 flags)
{
    if (self->state == 0) {
        self->state = 1;
        self->key = key;
        self->arrivalPointId = arrivalPointId;
        self->arrivalScopeId = arrivalScopeId;
        self->flags = flags;
    }
}

// Carries out the queued load: replaces the world, if another is wanted, and saves the game when autosave is
// on, then puts Sly at the arrival point. A world that is not on the disc leaves the old one running. The
// load reports to a loading bar, which is never shown (load_progress.h).
void RunPendingWorldLoad(WorldLoadRequest* self)
{
    DiscFileRange file;
    DiscFileKey requested;
    LoadProgress progress;
    Rgba green, gray, yellow, red;
    SetScreenOwner(SCREEN_OWNER_WORLD_LOAD);
    if (self->key) {
        ClearDiscFileRange(&file);
        requested = *self->key;
        self->key = NULL;
        file.size = requested.maskedSize ^ requested.sizeMask;
        file.sector = requested.maskedSector ^ requested.sectorMask;
        if (file.size == 0) {
            goto end;
        }
        DiscFileKey* currentKey = &self->current;
        s32 isNewLevel = !IsSameDiscFile(&requested, currentKey);
        green.word = 0x3F00;
        gray.word = 0x3F3F3F;
        yellow.word = 0x3F3F;
        red.word = 0x3F;
        InitLoadProgress(&progress, &green, &gray, &yellow, &red);
        BufferedStream stream(sizeof(g_sharedBuffers.levelStream), g_sharedBuffers.levelStream,
                              BUFFERED_STREAM_FLAG_LOW_LEVEL_DISC | BUFFERED_STREAM_FLAG_PACKED);
        stream.SetProgress(&progress);
        if (stream.progress) {
            BeginLoadProgress(stream.progress);
        }
        if (OpenBufferedDiscFileStream(&stream, &file) == 0) {
            goto end;
        }
        ResetWorldSubsystems(g_currentWorld);
        g_currentWorld = NULL;
        ReadLevelFileHeader(isNewLevel, &stream);
        SetGameClockTime(&g_gameClock, 0.0f);
        SetPadSelectFlags(PAD_SELECT_LEVEL_LOAD);
        self->current = requested;
        EnterLevel(currentKey, self->flags);
        g_currentWorld = (World*)CreateObject(CLASS_WORLD, NULL, NULL, CREATED_WORLD_ID, -1);
        SetVolumeChannelFactor(VOLUME_ROW_WORLD_LOAD, VOLUME_CHANNEL_EFFECTS, 0.0f);
        g_currentWorld->desc->load(g_currentWorld, &stream);
        CloseBufferedStream(&stream);
        if (stream.progress) {
            EndLoadProgress(stream.progress);
        }
        // Autosave a change of level, once the player has been told of autosaving
        if (g_saveData->flags & GAME_FLAG_AUTOSAVE_NOTICE_SEEN) {
            CardSlot* saved = g_memoryCard.saveSlot;
            if (saved && (saved->data.episodeIndex != g_saveData->episodeIndex
                          || saved->data.levelIndex != g_saveData->levelIndex)) {
                StartMemoryCardSave(&g_memoryCard);
            }
        }
    }
    ResetCamera(g_camera, 1);
    UpdateSoundSystem();
    SetVolumeChannelFactor(VOLUME_ROW_WORLD_LOAD, VOLUME_CHANNEL_EFFECTS, 1.0f);
    PlacePlayerAtArrivalId(g_currentWorld, self->arrivalPointId, self->arrivalScopeId);
    NotifyAssistControllerLoaded(&g_assistController);
    ResetCounter(&g_sprintSpeedUpCounter);
    RestoreHideoutCamera(&g_hideoutCaptionText);
    UpdateWorldContacts(g_currentWorld, 0);
    UpdateCamera(g_camera, 0, g_gameClock.step);
    if (self->flags & WORLD_LOAD_FLAG_SHOW_LIVES) {
        g_livesCaption.vt->show(&g_livesCaption);
    }
    SetGameClockScale(1.0f);
end:
    ResetVolumeChannelFactors();
    SetVolumeChannelFactor(VOLUME_ROW_LEVEL_MUSIC, VOLUME_CHANNEL_MUSIC, g_currentWorld->musicVolume);
    ClearScreenOwner(SCREEN_OWNER_WORLD_LOAD);
    self->state = 0;
}

// Starts the current level again, from its beginning or from the last checkpoint; mode is a ReloadLevelMode.
void ReloadLevel(s32 mode)
{
    s32 loadFlags;
    SetMasterVolume(0.0f);
    switch (mode) {
    case RELOAD_LEVEL_KEEP_LIVES:
        loadFlags = 0;
        break;
    case RELOAD_LEVEL_FROM_CHECKPOINT:
        ReloadLevelFromCheckpoint(&g_flagTable);
        return;
    case RELOAD_LEVEL_RESET_LIVES:
        loadFlags = WORLD_LOAD_FLAG_RESET_LIVES;
        break;
    case RELOAD_LEVEL_NEW_SESSION:
        loadFlags = WORLD_LOAD_FLAG_NEW_SESSION;
        break;
    }
    QueueWorldLoad(&g_worldLoadRequest, &g_worldLoadRequest.current, OBJECT_ID_NONE, OBJECT_ID_NONE, loadFlags);
}
