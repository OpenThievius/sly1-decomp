// SPDX-License-Identifier: CC0-1.0
// The camera zones (camera_zone.h) and the follow camera, which takes its settings from them.
#include "common.h"
#include "object_motion.h"
#include "mesh_hit_entry.h"
#include "game_clock.h"
#include "player_state.h"
#include "camera_zone.h"
#include "collider.h"
#include "camera_controller.h"
#include "camera.h"
#include "player.h"
#include "buffered_stream.h"
#include "screen_element.h"
#include "warp_page.h"
#include "vu0.h"
#include "fpu.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "shared_buffers.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/game_clock.h"
#include "functions/activation_group.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/camera_zone.h"
#include "functions/volume_tree.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/object_loading.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/path_curve.h"
#include "functions/world.h"
#include "functions/buffered_stream.h"
#include "math_constants.h"
#include "queued_call.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/float_remainder.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "libm.h"
#include "scalar_math.h"
#include "normalize.h"

// The seconds a zone's return drift waits: after the player last turned the camera, and after a start, a snap
// or the target's own stamp.
#define FOLLOW_CAMERA_RETURN_TURN_DELAY 10.0f
#define FOLLOW_CAMERA_RETURN_DELAY 0.75f

// The points of the target the follow camera looks for (g_followCameraProbeOffsets).
#define FOLLOW_CAMERA_PROBE_COUNT 5

// The spring that takes the look point to the one the player's state chooses.
#define FOLLOW_CAMERA_LOOK_STIFFNESS 8.0f
#define FOLLOW_CAMERA_LOOK_DAMPING -6.0f

// The lead's length on the ground from which the camera drifts at full speed, and the same while Sly sneaks; then the
// weight of the drift in his own zone.
#define FOLLOW_CAMERA_DRIFT_LEAD 600.0f
#define FOLLOW_CAMERA_SNEAK_DRIFT_LEAD 200.0f
#define FOLLOW_CAMERA_OWN_ZONE_WEIGHT 3.0f

// The search for a free place (FindFreeFollowCameraPlace): how far from the target a free point to look from may be,
// and the angle between two tries. A try's score, the lower the better, is
// (VIEW_COST - free share of the way) * (angle + ANGLE_BIAS).
#define FOLLOW_CAMERA_FREE_POINT_RADIUS 500.0f
#define FOLLOW_CAMERA_SEARCH_STEP (PI / 11.0f)
#define FOLLOW_CAMERA_SEARCH_VIEW_COST 1.25f
#define FOLLOW_CAMERA_SEARCH_ANGLE_BIAS (27.0f * RADIANS_PER_DEGREE)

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
// The fastest the camera swings with the target's motion, before turnScale and the boost below, and turns by the
// stick, in radians a second.
f32 g_followCameraTurnLimit = 2.5f;
f32 g_followCameraStickTurnSpeed = 2.5f;
f32 g_followCameraStickTurnAcceleration = 15.0f;
// The swing is faster while the left stick points sideways and back: up to 1.5 times, at 30 degrees below level.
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
    void Clear() { FillMemory(this, 0, sizeof(*this)); }
};

// Computes the point the follow camera looks at: between the target and its look-ahead position, then drawn
// toward the zone's rail by the settings' look scales.
void BlendFollowCameraLookPoint(FollowCameraSettings* settings, CameraTargetPose* targetPose, Vec4* out, CameraZone* zone)
{
    Vu0::Q(*out) = Vu0::PointBetween(targetPose->pose.position, targetPose->lookAheadPosition, settings->lookAheadBlend);
    if (zone) {
        Vec4 railPlace;
        PlacementCurves scales;
        Vec4 railDirection;
        scales.Clear();
        scales.axis[0].c[1] = settings->lookScale.x;
        scales.axis[1].c[1] = settings->lookScale.y;
        scales.axis[2].c[1] = settings->lookScale.z;
        // The scales are along the rail's axes, whatever frame the zone's own curves are in
        s32 savedCylindrical = zone->usesCylindricalFrame;
        zone->usesCylindricalFrame = 0;
        ComputeCameraZoneRailCoordinates(zone, out, &railPlace, &railDirection);
        PlaceFollowCameraOnRail(zone->railPosition, 0.0f, zone, &railPlace, scales.axis,
                                g_cameraZoneSettingsDefaults.placementRanges, FOLLOW_CAMERA_MODE_FORWARD, out);
        zone->usesCylindricalFrame = savedCylindrical;
    }
}

// Sets a camera zone's defaults. Its group is always active, wherever the camera is.
void InitCameraZone(CameraZone* self)
{
    InitPlacedObject(self);
    self->cameraSettings = g_cameraZoneSettingsDefaults;
    self->returnDriftRampTime = 2.0f;
    self->returnDriftSpeed = 1.0f;
    ForceGroupOn(self);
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
    RecomputeObjectFrame(self);
    ReadVolumeTree(stream, &self->planeCount, &self->planes, &self->nodeCount, &self->volumeTree);
    s32 curveKind = ReadStreamS8(stream);
    if (curveKind != PATH_CURVE_KIND_NONE) {
        self->curve = CreatePathCurve(curveKind);
        READ_CURVE(self->curve, stream);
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
    self->cameraSettings.lookScale.x = self->cameraSettings.lookScale.y = scale;
    self->cameraSettings.lookScale.z = 1.0f;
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
        SAMPLE_CURVE_AT_LENGTH(self->curve, self->railPosition, &railPoint, dir);
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &railFrame);
        Vu0::Q(*out) = Vu0::RotateTransposed(railFrame, Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(railPoint)));
    } else if (self->hasCircularRail != 0) {
        Vec4 radial;
        ComputePolarOffset(&radial, self->railPosition / self->railRadius, self->railRadius, 0.0f);
        Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(self->railCenter), Vu0::Q(radial));
        Vu0::Q(*dir) = Vu0::Normalize(Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(radial)));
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
void PlaceFollowCameraOnRail(f32 railPosition, f32 offset, CameraZone* self, Vec4* railPlace, PaddedQuadratic* curves,
                             ValueRange* ranges, s32 mode, Vec4* out)
{
    Vec4 railOffset;
    Vec4 dir;
    Vec4 railPoint;
    Mat3 railFrame;
    Vec4 rotated;
    for (s32 i = 0; i < 3; i++) {
        PaddedQuadratic* curve = &curves[i];
        ValueRange* range = &ranges[i];
        (&railOffset.x)[i] = range->Clamp(curve->Eval((&railPlace->x)[i]));
    }
    if (mode == FOLLOW_CAMERA_MODE_BACKWARD) {
        railOffset.x = -railOffset.x;
    }
    if (self->usesCylindricalFrame != 0) {
        ComputePolarOffset(&railOffset, railOffset.x, railOffset.y, railOffset.z);
    }
    if (self->curve) {
        f32 cameraPosition = GetCameraRailPosition(railPosition, offset, mode);
        SAMPLE_CURVE_AT_LENGTH(self->curve, cameraPosition, &railPoint, &dir);
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &railFrame);
        Vu0::Q(rotated) = Vu0::Rotate(railFrame, Vu0::Q(railOffset));
    } else if (self->hasCircularRail != 0) {
        f32 circumference = self->railRadius * TWO_PI;
        f32 cameraPosition = GetCameraRailPosition(railPosition, offset, mode);
        ComputePolarOffset(&railPoint, FloatRemainder(cameraPosition, circumference) / self->railRadius, self->railRadius, 0.0f);
        u128 tangent = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(railPoint));
        Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(railPoint), Vu0::Q(self->railCenter));
        Vu0::Q(dir) = Vu0::Normalize(tangent);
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
            FIND_NEAREST_CURVE_POINT(zone->curve, &localPoint, NULL, NULL, NULL, NULL, &zone->railPosition);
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
        FIND_NEAREST_CURVE_POINT_NEAR_LENGTH(zone->curve, &localPoint, zone->railPosition, NULL, NULL, NULL, NULL,
                                             &zone->railPosition);
    } else {
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(zone->railCenter));
        f32 angle = ArctangentOfRatio(delta.y, delta.x);
        if (angle < 0.0f) {
            angle += TWO_PI;
        }
        zone->railPosition = angle * zone->railRadius;
    }
}

// How fast the camera drifts along with a lead: in proportion to the lead's length on the ground, up to 1.
static inline f32 ComputeDriftSpeed(const Vec4* lead, f32 scale)
{
    return MinF(1.0f, Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(*lead))) * scale);
}

// Whether the camera has just swung onto one of the rail's two angles: it crossed it since the last update, or
// sits on it, and is not on the far side of the circle.
#define FOLLOW_CAMERA_HAS_REACHED_SIDE(lastAngle, lastSideAngle, angle, sideAngle)              \
    ((WrapAngle((lastAngle) - (lastSideAngle)) * WrapAngle((angle) - (sideAngle)) <= 0.0f || \
      fabsf(WrapAngle((angle) - (sideAngle))) < 0.0001f) &&                    \
     fabsf(WrapAngle((angle) - (sideAngle))) < HALF_PI)

// Sets the mode, and off the rail the angle, for a snap: behind the target, on the rail if there is one, or at the
// angle the snap was given. The angles of the rail's sides are only read for the sides in allowedModes.
static inline void SnapFollowCameraMode(FollowCameraController* self, const Camera* cam, CameraTargetPose* targetPose,
                                        s32 allowedModes, const f32* forwardAngle, const f32* backwardAngle)
{
    if (cam->hasSnapAngle != 0) {
        self->mode = FOLLOW_CAMERA_MODE_FREE;
        self->angle = cam->snapAngle;
    } else if (!(allowedModes & FOLLOW_CAMERA_MODE_RAIL)) {
        self->mode = FOLLOW_CAMERA_MODE_FREE;
        self->angle = targetPose->pose.heading;
    } else if (!(allowedModes & FOLLOW_CAMERA_MODE_BACKWARD)) {
        self->mode = FOLLOW_CAMERA_MODE_FORWARD;
    } else if (allowedModes & FOLLOW_CAMERA_MODE_FORWARD) {
        f32 forwardTurn = WrapAngle(*forwardAngle - targetPose->pose.heading);
        f32 backwardTurn = WrapAngle(*backwardAngle - targetPose->pose.heading);
        if (fabsf(forwardTurn) < fabsf(backwardTurn)) {
            self->mode = FOLLOW_CAMERA_MODE_FORWARD;
        } else {
            self->mode = FOLLOW_CAMERA_MODE_BACKWARD;
        }
    } else {
        self->mode = FOLLOW_CAMERA_MODE_BACKWARD;
    }
}

// Computes the lead, which the camera swings and drifts with: the direction to the zone's lookAtObject, its length
// by the zone's curve of the distance, or without such an object the target's motion.
static inline void ComputeFollowCameraLead(CameraZone* zone, CameraTargetPose* targetPose, Vec4* lead)
{
    if (zone && zone->lookAtObject) {
        Vec4 toObject;
        Vu0::Q(toObject) = Vu0::Sub(Vu0::Q(zone->lookAtObject->worldPos), Vu0::Q(targetPose->pose.position));
        toObject.z = 0.0f;
        f32 distance = NormalizeVector(toObject, g_zeroVector);
        f32 leadLength = zone->leadRange.Limit(zone->leadCurve.Eval(distance));
        Vu0::Set(*lead, Vu0::MulX(Vu0::Q(toObject), Vu0::Scalar(leadLength)));
    } else {
        *lead = targetPose->pose.dir;
    }
}

// Turns the camera by the right stick: at a speed that goes with the square of the push, reached with a limited
// acceleration. Returns the new angle.
static inline f32 TurnFollowCameraByStick(FollowCameraController* self, const PadRecord* pad, f32 dt)
{
    f32 maxChange = g_followCameraStickTurnAcceleration * dt;
    f32 wanted = pad->rightStick.x * fabsf(pad->rightStick.x) * g_followCameraStickTurnSpeed;
    self->angleVelocity = ClampBetween(wanted, self->angleVelocity - maxChange, self->angleVelocity + maxChange);
    return WrapAngle(self->angle + self->angleVelocity * dt);
}

// Returns the speed at which the camera drifts back to the zone's rail. It starts once two delays are over, one since
// the player last turned the camera and one since returnDelayStart, and rises over the zone's ramp time.
static inline f32 GetReturnDriftSpeed(const FollowCameraController* self, const CameraZone* zone)
{
    f32 sinceDelay = g_gameClock.time - (self->returnDelayStart + FOLLOW_CAMERA_RETURN_DELAY);
    f32 sinceTurnDelay = g_gameClock.time - (self->lastTurnTime + FOLLOW_CAMERA_RETURN_TURN_DELAY);
    f32 rampTime = zone->returnDriftRampTime;
    f32 share = 0.0f;
    if (rampTime > 0.0f) {
        share = ClampToRange(&g_unitRange, sinceDelay / rampTime)
              * ClampToRange(&g_unitRange, sinceTurnDelay / zone->returnDriftRampTime);
    } else if (sinceDelay > 0.0f && sinceTurnDelay > 0.0f) {
        share = 1.0f;
    }
    return share * zone->returnDriftSpeed;
}

// Returns the speed at which the camera drifts to the zone's rail after entering the zone.
static inline f32 GetEnterDriftSpeed(const CameraZone* zone)
{
    f32 ramp;
    if (zone->enterDriftRampTime > 0.0f) {
        ramp = ClampToRange(&g_unitRange, (g_gameClock.time - zone->stateChangeTime) / zone->enterDriftRampTime);
    } else {
        ramp = 1.0f;
    }
    return ramp * zone->enterDriftSpeed;
}

// Returns the velocity that the spring gives the camera's distance or height dt seconds later.
static inline f32 GetFollowCameraSpringVelocity(const FollowCameraSettings* settings, f32 velocity, f32 value, f32 goal,
                                                f32 dt)
{
    return (settings->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * velocity
         + (goal - value) * settings->springStiffness * g_cameraAimSpringStiffness * dt;
}

// Has the look offset spring to the look point that the player's state chooses, when it chooses one.
static inline void SpringLookPointOffset(const Collider* target, const Vec4* blended, f32 dt)
{
    if (target == g_player && g_player->cameraSpringMode == CAMERA_SPRING_LOOK_POINT) {
        Vec4 goal;
        Vu0::Q(goal) = Vu0::Sub(Vu0::Q(g_player->cameraLookPoint), Vu0::Q(*blended));
        SpringCameraVector(g_camera, &g_camera->lookOffset, &g_camera->lookVelocity, &goal,
                           FOLLOW_CAMERA_LOOK_STIFFNESS, FOLLOW_CAMERA_LOOK_DAMPING, dt);
    }
}

// For a zone with the cylindrical frame, turns a place in the rail's frame into its angle, distance and height. The
// angle stays within the zone's lag limit of the last one.
static inline void ApplyCylindricalFrame(FollowCameraController* self, CameraZone* zone, Vec4* railPlace)
{
    if (zone->usesCylindricalFrame != 0) {
        ConvertOffsetToCylindrical(railPlace, &g_zeroVector, &railPlace->x, &railPlace->y, &railPlace->z);
        if (self->justActivated == 0) {
            railPlace->x += ClampToMagnitude(WrapAngle(self->frameAngle - railPlace->x), zone->frameAngleLagLimit);
        }
        self->frameAngle = railPlace->x;
    }
}

// Starts turning the camera, at a push of the stick's button, to where the target faces.
static inline void StartRecentering(FollowCameraController* self, PadRecord* pad, const CameraTargetPose* targetPose)
{
    ClearPadPressedBits(pad, PAD_BUTTON_R3);
    PlaySoundEffect(SOUND_EFFECT_CAMERA_TURN);
    self->recentering = 1;
    self->recenterAngle = WrapAngle(targetPose->pose.heading);
    self->lastTurnTime = g_gameClock.time;
    self->enterDriftDone = 1;
}

// Gets the direction the left stick points in, right without a push.
static inline void GetLeftStickDirection(const PadRecord* pad, Vec4* out)
{
    Vu0::V(*out) = Vu0::Vec::Of(Vu0::FromFloats(pad->leftStick.x, pad->leftStick.y, 0.0f));
    Vu0::Set(*out, Vu0::NormalizeOr(Vu0::Vec::Of(*out), Vu0::Vec::Of(g_unitXVector)));
}

// Gets the direction that the lead turns the camera with its part along: across the view or along it, as the zone or
// else the pose asks.
static inline void GetFollowCameraTurnAxis(const CameraZone* zone, const CameraTargetPose* targetPose,
                                           const Vec4* toLookPoint, Vec4* axis)
{
    s32 turnAxis =
        (zone && zone->turnAxisOverride != CAMERA_TURN_AXIS_FROM_POSE) ? zone->turnAxisOverride : targetPose->pose.turnAxis;
    switch (turnAxis) {
    case CAMERA_TURN_AXIS_ACROSS:
        Vu0::Q(*axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(*toLookPoint));
        break;
    case CAMERA_TURN_AXIS_ALONG:
        *axis = *toLookPoint;
        break;
    }
}

// Returns the angle that a drift toward goal at a share of the full speed brings the camera to, or the one the swing
// alone brings it to when that is nearer.
static inline f32 DriftFollowCamera(f32 angle, f32 goal, f32 freeAngle, f32 speed, f32 dt)
{
    RampProfileHead driftRamp;
    driftRamp.Set(g_followCameraDriftRamp.ramp.maxSpeed * speed, g_followCameraDriftRamp.ramp.endSpeed * speed,
                  g_followCameraDriftRamp.ramp.rampTime);
    f32 driftAngle = ApproachAngleWithRamp(angle, WrapAngle(angle + WrapAngle(goal - angle)), dt,
                                           &driftRamp, NULL);
    f32 driftMiss = fabsf(WrapAngle(goal - driftAngle));
    if (fabsf(WrapAngle(goal - freeAngle)) < driftMiss) {
        driftAngle = freeAngle;
    }
    return driftAngle;
}

// Gets the direction the target faces on the ground. A rolling Sly spins, so he faces where he moves.
static inline void GetTargetFacing(const Collider* target, Vec4* out)
{
    if (target == g_player && g_player->state == PLAYER_STATE_ROLL) {
        *out = target->velocity;
    } else {
        *out = target->worldRot.r[0];
    }
    FlattenDirection(*out, g_unitXVector);
}

// Puts the eye behind the near plane, which stands at offset from the look point.
static inline void PlaceEyeBehindNearPlane(const Camera* cam, const Vec4& lookPoint, const Vec4& offset, Vec4* eye)
{
    f32 length = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(offset)));
    Vu0::Q(*eye) = Vu0::Add(Vu0::Q(lookPoint), Vu0::MulX(Vu0::Q(offset), Vu0::Scalar((length + cam->nearDistance) / length)));
}

// Returns the share of its full speed at which the camera drifts, by how fast Sly moves for his gait; 0 without him.
static inline f32 GetGaitDriftSpeed(const Vec4* lead)
{
    if (g_player) {
        if (g_player->state == PLAYER_STATE_CONTEXT && g_player->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            return ComputeDriftSpeed(lead, 1.0f / FOLLOW_CAMERA_SNEAK_DRIFT_LEAD);
        }
        return ComputeDriftSpeed(lead, 1.0f / FOLLOW_CAMERA_DRIFT_LEAD);
    }
    return 0.0f;
}

// Moves the camera's distance and height on toward their goals by their springs.
static inline void SpringFollowCameraPlace(FollowCameraController* self, const FollowCameraSettings* settings, f32* distance,
                                           f32* height, f32 dt)
{
    self->distanceVelocity = GetFollowCameraSpringVelocity(settings, self->distanceVelocity, self->distance,
                                                           *distance, dt);
    *distance = self->distance + self->distanceVelocity * dt;
    self->heightVelocity = GetFollowCameraSpringVelocity(settings, self->heightVelocity, self->height, *height, dt);
    *height = self->height + self->heightVelocity * dt;
}

// Sets the mode the frame starts with: free when the camera was just activated, the snap's for a snap, and free when
// the zone does not allow the side it is on. The angles are as in SnapFollowCameraMode.
static inline void SettleFollowCameraMode(FollowCameraController* self, const Camera* cam, CameraTargetPose* targetPose,
                                          s32 allowedModes, const f32* forwardAngle, const f32* backwardAngle)
{
    if (self->justActivated != 0) {
        self->mode = FOLLOW_CAMERA_MODE_FREE;
    }
    if (cam->snapping != 0) {
        SnapFollowCameraMode(self, cam, targetPose, allowedModes, forwardAngle, backwardAngle);
        self->returnDelayStart = g_gameClock.time;
        self->lastTurnTime = g_gameClock.time - FOLLOW_CAMERA_RETURN_TURN_DELAY;
    }
    if (!(self->mode & allowedModes) && self->mode > FOLLOW_CAMERA_MODE_NONE && self->mode < FOLLOW_CAMERA_MODE_RAIL) {
        self->mode = FOLLOW_CAMERA_MODE_FREE;
    }
}

// Returns how fast the camera swings with the lead's part along axis: less just after the player turned the camera, and
// more while the left stick points sideways and back.
static inline f32 ComputeSwingRate(const FollowCameraController* self, const Vec4* lead, const Vec4* axis, f32 lookDistance,
                                   const Vec4* stick)
{
    f32 rate = ClampToMagnitude(Vu0::ToFloat(Vu0::Dot(Vu0::Q(*lead), Vu0::Q(*axis))) / lookDistance,
                                g_followCameraTurnLimit) * self->turnScale;
    rate *= g_followCameraTurnBoostRange.Limit(g_followCameraTurnBoostCurve.Eval(stick->y));
    rate *= g_unitRange.Limit(g_followCameraTurnResumeCurve.Eval(g_gameClock.time - self->lastTurnTime));
    return rate;
}

// Per-frame update of the follow camera. It stays behind or ahead of the target along the zone's rail, or
// swings round it with its motion. The right stick turns it by hand and the stick's button turns it to where
// the target faces; left alone, it drifts back to the rail.
void UpdateFollowCameraController(FollowCameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
    // The player turns the camera in real time, whatever the game's speed, or in game time while the map screen is open
    f32 step = (g_warpMenu.open != 0) ? g_gameClock.dt : g_gameClock.step;
    Camera* cam = self->owner;
    CameraZone* zone = self->zone;
    Collider* target = cam->controllers[0].target;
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
    SpringLookPointOffset(target, &blended, dt);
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
        ApplyCylindricalFrame(self, zone, &railPlace);
        if (allowedModes & FOLLOW_CAMERA_MODE_FORWARD) {
            PlaceFollowCameraOnRail(zone->railPosition, zone->cameraSettings.distance, zone, &railPlace,
                                    zone->cameraSettings.placementCurves, zone->cameraSettings.placementRanges,
                                    FOLLOW_CAMERA_MODE_FORWARD, &forwardPlace);
            ConvertOffsetToCylindrical(&forwardPlace, &lookPoint, &forwardAngle, &forwardDistance, &forwardHeight);
        }
        if (zone->allowedModes & FOLLOW_CAMERA_MODE_BACKWARD) {
            PlaceFollowCameraOnRail(zone->railPosition, zone->cameraSettings.distance, zone, &railPlace,
                                    zone->cameraSettings.placementCurves, zone->cameraSettings.placementRanges,
                                    FOLLOW_CAMERA_MODE_BACKWARD, &backwardPlace);
            ConvertOffsetToCylindrical(&backwardPlace, &lookPoint, &backwardAngle, &backwardDistance, &backwardHeight);
        }
    }
    SettleFollowCameraMode(self, cam, targetPose, allowedModes, &forwardAngle, &backwardAngle);
    Vec4 lead;
    ComputeFollowCameraLead(zone, targetPose, &lead);
    f32 angle = self->angle;
    if ((pad->pressed & PAD_BUTTON_R3) && (allowedModes & FOLLOW_CAMERA_MODE_FREE)) {
        StartRecentering(self, pad, targetPose);
    } else if (!(pad->pressed & PAD_BUTTON_R3) && (allowedModes & FOLLOW_CAMERA_MODE_FREE)
               && (pad->rightStick.magnitude > 0.0f || self->angleVelocity != 0.0f || self->recentering != 0)) {
        if (self->mode != FOLLOW_CAMERA_MODE_FREE) {
            PlaySoundEffect(SOUND_EFFECT_CAMERA_TURN);
        }
        if (pad->rightStick.magnitude > 0.0f) {
            self->recentering = 0;
        }
        if (self->recentering != 0) {
            angle = ApproachAngleLimitingAcceleration(self->angle, self->angleVelocity, self->recenterAngle, step,
                                                  &g_followCameraRecenterRamp, &self->angleVelocity);
            if (angle == self->recenterAngle) {
                self->recentering = 0;
            }
        } else {
            angle = TurnFollowCameraByStick(self, pad, step);
        }
        self->mode = FOLLOW_CAMERA_MODE_FREE;
        self->lastTurnTime = g_gameClock.time;
        self->enterDriftDone = 1;
    } else if (self->mode == FOLLOW_CAMERA_MODE_FREE) {
        // Swing with the lead's part across the view, or along it
        Vec4 stick;
        GetLeftStickDirection(pad, &stick);
        Vec4 toLookPoint;
        Vu0::Q(toLookPoint) = Vu0::Sub(Vu0::Q(lookPoint), Vu0::Q(cam->position));
        toLookPoint.z = 0.0f;
        f32 lookDistance = NormalizeVector(toLookPoint, g_unitXVector);
        Vec4 axis;
        GetFollowCameraTurnAxis(zone, targetPose, &toLookPoint, &axis);
        f32 freeAngle = WrapAngle(angle + ComputeSwingRate(self, &lead, &axis, lookDistance, &stick) * dt);
        if (!(allowedModes & FOLLOW_CAMERA_MODE_RAIL)) {
            angle = freeAngle;
        } else {
            // Which of the rail's places to drift to, and how much of the turn is that drift
            f32 weight;
            f32 goal;
            if (!zone->curve && zone->hasCircularRail == 0) {
                weight = 1.0f;
                goal = forwardAngle;
            } else if (target == g_player && zone == g_player->ownCameraZone) {
                weight = FOLLOW_CAMERA_OWN_ZONE_WEIGHT;
                goal = forwardAngle;
            } else if (self->mode == FOLLOW_CAMERA_MODE_FORWARD) {
                weight = 1.0f;
                goal = forwardAngle;
            } else if (self->mode == FOLLOW_CAMERA_MODE_BACKWARD) {
                weight = 1.0f;
                goal = backwardAngle;
            } else {
                // The more the target faces along the rail, the stronger
                Vec4 forward;
                Mat3 unusedBasis;
                GetTargetFacing(target, &forward);
                TransformDirectionBetweenFrames(zone, NULL, &railDirection, &railDirection);
                f32 facing = Vu0::ToFloat(Vu0::Dot(Vu0::Q(forward), Vu0::Q(railDirection)));
                weight = facing * facing * (3.0f - fabsf(facing));
                if (!(allowedModes & FOLLOW_CAMERA_MODE_BACKWARD)) {
                    goal = forwardAngle;
                } else {
                    goal = facing > 0.0f ? forwardAngle : backwardAngle;
                }
            }
            // The zone's drifts keep the camera moving while Sly stands
            f32 speed = GetGaitDriftSpeed(&lead);
            speed *= settings->followSpeed;
            if (returnDriftEnabled != 0) {
                f32 returnDriftSpeed = GetReturnDriftSpeed(self, zone);
                if (speed * weight < returnDriftSpeed) {
                    weight = 1.0f;
                    speed = returnDriftSpeed;
                }
            }
            if (enterDriftEnabled != 0 && self->enterDriftDone == 0) {
                f32 enterDriftSpeed = GetEnterDriftSpeed(zone);
                if (speed * weight < enterDriftSpeed) {
                    weight = 1.0f;
                    speed = enterDriftSpeed;
                }
            }
            // Blend the drift with the swing. Once the camera reaches one of the rail's places it stays there
            f32 driftAngle = DriftFollowCamera(angle, goal, freeAngle, speed, dt);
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
                blend = blend * blend * (3.0f - 2.0f * blend);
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
        SpringFollowCameraPlace(self, settings, &placeDistance, &placeHeight, dt);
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
    PlaceEyeBehindNearPlane(cam, lookPoint, offset, &pos);
    AimCameraAtPointWithSpring(cam, &lookPoint, &pos, screenX, screenY);
    self->angle = placeAngle;
    self->distance = placeDistance;
    self->height = placeHeight;
    // Only set for the sides the zone allows, and only used for those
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
    u32 i;
    Camera* cam = self->owner;
    Collider* target = cam->controllers[0].target;
    if (g_padSelectFlags & PAD_SELECT_SCENE) {
        self->lastSeenTime = g_gameClock.time;
        return;
    }
    if ((self->zone && self->zone->skipsGeometryPush != 0) || g_followCameraPushDisabled != 0
        || g_gameClock.time - self->lastSeenTime < g_followCameraSightCheckDelay) {
        return;
    }
    Vec4 lo;
    Vec4 hi;
    Vec4 nearPoint;
    Vec4 probes[FOLLOW_CAMERA_PROBE_COUNT];
    Mat3 basis;
    // The probes stand around the target, facing the camera.
    // Bug: the box's top grows from its bottom, not from the top so far, so it only holds the last probe for sure.
    lo = hi = cam->position;
    basis.r[2] = g_unitZVector;
    Vu0::Set(basis.r[1], Vu0::NormalizeOr(
        Vu0::Cross(Vu0::Vec::Of(g_unitZVector), Vu0::Sub(Vu0::Vec::Of(target->worldPos), Vu0::Vec::Of(cam->position))),
        Vu0::Vec::Of(g_unitXVector)));
    Vu0::V(basis.r[0]) = Vu0::Cross(Vu0::Vec::Of(basis.r[2]), Vu0::Vec::Of(basis.r[1]));
    for (i = 0; i < FOLLOW_CAMERA_PROBE_COUNT; i++) {
        Vu0::Vec probe = Vu0::Add(Vu0::Vec::Of(target->worldPos),
                                  Vu0::Rotate(basis, Vu0::Vec::Of(g_followCameraProbeOffsets[i])));
        Vu0::V(lo) = Vu0::Min(Vu0::Vec::Of(lo), probe);
        Vu0::V(hi) = Vu0::Max(Vu0::Vec::Of(lo), probe);
        Vu0::V(probes[i]) = probe;
    }
    s32 count;
    Collider** list;
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, NULL, &lo, &hi, HasCameraTree, NULL, &count, &list);
    for (i = 0; i < FOLLOW_CAMERA_PROBE_COUNT; i++) {
        f32 spanEnd;
        ProjectPointToCamera(cam, &probes[i], &nearPoint);
        nearPoint.z = cam->nearDistance;
        UnprojectCameraPoint(cam, &nearPoint, &nearPoint);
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
f32 GetHitDepth(void* context, Vec4* center, Vec4* value, MeshHitEntry* hit)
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
    Camera* cam = self->owner;
    Collider* target = cam->controllers[0].target;
    s32 count;
    Collider** list;
    PushBackMemoryMark();
    Vu0::Q(lo) = Vu0::Min(Vu0::Q(*from), Vu0::Min(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    Vu0::Q(hi) = Vu0::Max(Vu0::Q(*from), Vu0::Max(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    GatherCollidersInBox(g_currentWorld, NULL, &lo, &hi, HasCameraTree, NULL, &count, &list);
    // Look from a free point, as the target itself may stand in the geometry.
    // Bug: when the geometry covers the whole way, spanLo and spanHi keep what the last search left, at first garbage.
    FindNearestFreePointAround(count, list, &target->worldPos, &freePoint, FOLLOW_CAMERA_FREE_POINT_RADIUS);
    f32 spanLo;
    f32 spanHi;
    FindFirstFreeSpan(count, list, &freePoint, wanted, 0.0f, &spanLo, &spanHi);
    if (spanHi < 1.0f) {
        Vec4 offset;
        Vec4 candidate;
        Vec4 bestFree;
        self->mode = FOLLOW_CAMERA_MODE_FREE;
        f32 wantedAngle;
        f32 wantedDistance;
        f32 wantedHeight;
        ConvertOffsetToCylindrical(wanted, from, &wantedAngle, &wantedDistance, &wantedHeight);
        f32 bestScore = F32_MAX;
        f32 angle = 0.0f;
        // Try both sides in turn, wider each time, preferring a clear view and then a small angle, until
        // even a clear view at a wider angle would score worse
        do {
            ComputePolarOffset(&offset, wantedAngle + angle, wantedDistance, wantedHeight);
            Vu0::Q(candidate) = Vu0::Add(Vu0::Q(*from), Vu0::Q(offset));
            FindFirstFreeSpan(count, list, &freePoint, &candidate, 0.0f, &spanLo, &spanHi);
            f32 score = (FOLLOW_CAMERA_SEARCH_VIEW_COST - spanHi) * (fabsf(angle) + FOLLOW_CAMERA_SEARCH_ANGLE_BIAS);
            if (score < bestScore) {
                bestScore = score;
                Vu0::Q(bestFree) = Vu0::PointBetween(freePoint, candidate, spanHi);
            }
            angle = (angle <= 0.0f) ? -angle + FOLLOW_CAMERA_SEARCH_STEP : -angle;
            if (bestScore < (fabsf(angle) + FOLLOW_CAMERA_SEARCH_ANGLE_BIAS) * (FOLLOW_CAMERA_SEARCH_VIEW_COST - 1.0f)) {
                break;
            }
        } while (angle < PI);
        best = bestFree;
    } else {
        Vu0::Q(best) = Vu0::PointBetween(freePoint, *wanted, spanHi);
    }
    // Clear of the geometry; where that push is itself blocked, stop halfway into the free part
    ComputeConstrainedPushOut(cam, count, list, GetHitDepth, cam->nearClearance, cam->nearClearance, &best, &best, out);
    FindFirstFreeSpan(count, list, &best, out, 0.0f, &spanLo, &spanHi);
    if (spanHi != 1.0f) {
        Vu0::Q(*out) = Vu0::PointBetween(best, *out, (spanLo + spanHi) * 0.5f);
    }
    PopBackMemoryMark();
}
