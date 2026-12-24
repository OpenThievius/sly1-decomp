// SPDX-License-Identifier: CC0-1.0
// The camera: its projection and view, the target it tracks, the stack of controllers that move it, and the
// tests that keep it out of the geometry.
#include "common.h"
#include "shapes.h"
#include "collider.h"
#include "world.h"
#include "camera.h"
#include "pad_record.h"
#include "fpu.h"
#include "vu0.h"
#include "ramp_profile.h"
#include "placed_object.h"
#include "player.h"
#include "game_clock.h"
#include "mul_rotation.h"
#include "value_range.h"
#include "mesh_hit_entry.h"
#include "model_part.h"
#include "vu_programs.h"
#include "visibility_area_tree.h"
#include "functions/active_set_solver.h"
#include "functions/base_object.h"
#include "functions/light.h"
#include "functions/camera_controller.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/packet_writer.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/vif_writer.h"
#include "functions/visibility_area_tree.h"
#include "functions/world.h"
#include "functions/face_tree.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/arctangent.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/camera.h"
#include "functions/class_descriptors.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/pad_input.h"
#include "functions/player.h"
#include "functions/render_frame.h"
#include "functions/sine.h"
#include "functions/tangent.h"
#include "math_constants.h"
#include "screen_to_gs.h"
#include "libm.h"
#include "scalar_math.h"

// The width and height of the GS's drawing space, in pixels.
#define CAMERA_PROJECTION_UNIT 4096.0f
// The fog factor as the last word of a packed XYZF2 holds it: 255, no fog, at bits 4 to 11. The bias of 2^23
// leaves that word in a float's low mantissa bits, and the offset also sets its ADC bit (no drawing kick), for
// the vertices the clipper draws again.
#define CAMERA_FOG_SCALE 4080.0f
#define CAMERA_FOG_INTEGER_BIAS 8388608.0f
#define CAMERA_FOG_TERM_OFFSET 36864.0f
// Things fade out over this distance before the end of their draw distance (ComputeCameraDistanceFade).
#define CAMERA_FADE_BAND 400.0f
#define CAMERA_DEFAULT_ASPECT (SCREEN_WIDTH / SCREEN_HEIGHT)
#define CAMERA_DEFAULT_NEAR 100.0f
#define CAMERA_DEFAULT_FAR 20000.0f
// The springs of TrackCameraTarget.
#define CAMERA_TRACK_STIFFNESS 5.0f
#define CAMERA_TRACK_DAMPING -3.5f
#define CAMERA_SLOW_TRACK_STIFFNESS 1.0f
#define CAMERA_SLOW_TRACK_DAMPING -10.0f
// A shake start long enough ago that no shake is running.
#define CAMERA_NO_SHAKE_TIME -10.0f
// How far into a stretch free of colliders FindNearestFreePointAround puts its point.
#define CAMERA_FREE_POINT_DEPTH 5.0f
// How long a part stays faded once it is out of the way.
#define CAMERA_PART_FADE_TIME 0.1f
// A point no farther ahead than this is taken to be at the camera.
#define CAMERA_MIN_DEPTH 1e-4f

Vec4 g_cameraResetPosition = { 0.0f, -2000.0f, 500.0f, 0.0f };
Vec4 g_cameraResetTarget = { 0.0f, 0.0f, 0.0f, 0.0f };
f32 g_cameraDefaultFogNear = 500.0f;
f32 g_cameraDefaultFogFar = 20000.0f;
f32 g_cameraDefaultFogStrength = 0.5f;
ConstructedRgba g_cameraDefaultFogColor(0x80303030);
RampProfile g_cameraDefaultRamp = { 0.5f, 0.0f, 0.1f, 10.0f };
f32 g_cameraShakeDuration = 0.5f;
f32 g_cameraShakeAngularFrequency = 50.0f;
PaddedQuadratic g_cameraShakeFalloffCurve = { { 1.0f, -2.0f, 1.0f } };
Vec4 g_cameraShakeOffset = { 0.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_cameraShakeRotation = { 0.05f, 0.0f, 0.0f, 0.0f };
Vec4 g_cameraShakeProjectionScale = { 0.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_cameraShakeProjectionShift = { 0.0f, 0.0f, 0.0f, 0.0f };
f32 g_cameraAimSpringStiffness = 15.0f;
f32 g_cameraAimSpringDamping = -8.0f;
f32 g_freePointRingSamples[] = { 1.0f, 5.0f, 10.0f, 12.0f, 15.0f, 12.0f, 10.0f, 5.0f, 1.0f };
f32 g_cameraProbeRadius = 250.0f;
f32 g_cameraProbeLimitMargin = 1500.0f;
RampProfile g_cameraClearanceRamp = { 2500.0f, 0.0f, 0.25f, 0.0f };
Vec4 g_cameraProbeBoxMin = { -250.0f, -250.0f, -250.0f, 0.0f };
Vec4 g_cameraProbeBoxMax = { 250.0f, 250.0f, 250.0f, 0.0f };
Camera* g_camera = NULL;

// The camera's startup initializer (g_startupInitializers), with nothing to set up.
void InitCameraModule(void)
{
}

// Computes the point ahead of the target that its pose asks the camera to lead it by, as an offset from it. The
// pose's heading is the camera's side of the target, so that ahead is the other way.
void ComputeTargetLookAheadOffset(Camera* camera, Collider* target, CameraTargetPose* targetPose, Vec4* out)
{
    ComputePolarOffset(out, targetPose->pose.heading + PI, targetPose->pose.lookAheadDistance, 0.0f);
}

// One step of a damped spring that pulls pos toward target. A snapping camera puts it there, at rest.
void SpringCameraVector(Camera* self, Vec4* pos, Vec4* vel, const Vec4* target, f32 stiffness, f32 damping, f32 dt)
{
    if (self->snapping != 0) {
        *pos = *target;
        Vu0::Q(*vel) = Vu0::Zero();
        return;
    }
    Vec4 toTarget;
    Vec4 accel;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(*target), Vu0::Q(*pos));
    Vu0::Q(accel) = Vu0::MulXSum(Vu0::Q(toTarget), Vu0::Scalar(stiffness), Vu0::Q(*vel), Vu0::Scalar(damping));
    Vu0::Q(*vel) = Vu0::MulAddX(Vu0::Q(*vel), Vu0::Q(accel), Vu0::Scalar(dt));
    Vu0::Q(*pos) = Vu0::MulAddX(Vu0::Q(*pos), Vu0::Q(*vel), Vu0::Scalar(dt));
}

// Sets the look-ahead point of the target's pose. The point is sprung, so that it lags behind a turn; what Sly
// is doing sets how (his cameraSpringMode).
void TrackCameraTarget(Camera* self, Collider* target, f32 dt, CameraTargetPose* targetPose)
{
    Vec4 lookAhead;

    ComputeTargetLookAheadOffset(self, target, targetPose, &lookAhead);
    if (target == g_player) {
        switch (g_player->cameraSpringMode) {
        case CAMERA_SPRING_NORMAL:
            SpringCameraVector(self, &self->lookAheadOffset, &self->lookAheadVelocity, &lookAhead, CAMERA_TRACK_STIFFNESS,
                               CAMERA_TRACK_DAMPING, dt);
            SpringCameraVector(self, &self->lookOffset, &self->lookVelocity, &g_zeroVector, CAMERA_TRACK_STIFFNESS,
                               CAMERA_TRACK_DAMPING, dt);
            break;
        case CAMERA_SPRING_SLOW:
            // The look offset is its own target, so it only slows down
            SpringCameraVector(self, &self->lookAheadOffset, &self->lookAheadVelocity, &lookAhead,
                               CAMERA_SLOW_TRACK_STIFFNESS, CAMERA_SLOW_TRACK_DAMPING, dt);
            SpringCameraVector(self, &self->lookOffset, &self->lookVelocity, &self->lookOffset, 0.0f,
                               CAMERA_SLOW_TRACK_DAMPING, dt);
            break;
        case CAMERA_SPRING_LOOK_POINT:
            SpringCameraVector(self, &self->lookAheadOffset, &self->lookAheadVelocity, &lookAhead, CAMERA_TRACK_STIFFNESS,
                               CAMERA_TRACK_DAMPING, dt);
            break;
        }
    } else {
        SpringCameraVector(self, &self->lookAheadOffset, &self->lookAheadVelocity, &lookAhead, CAMERA_TRACK_STIFFNESS,
                           CAMERA_TRACK_DAMPING, dt);
        SpringCameraVector(self, &self->lookOffset, &self->lookVelocity, &g_zeroVector, CAMERA_TRACK_STIFFNESS,
                           CAMERA_TRACK_DAMPING, dt);
    }
    Vu0::Q(targetPose->lookAheadPosition) = Vu0::Add(Vu0::Q(targetPose->pose.position), Vu0::Q(self->lookAheadOffset));
}

// Starts tracking a new target, with the springs at rest.
void ResetCameraTracking(Camera* self, Collider* target, CameraTargetPose* targetPose)
{
    ComputeTargetLookAheadOffset(self, target, targetPose, &self->lookAheadOffset);
    Vu0::Q(self->lookAheadVelocity) = Vu0::Zero();
    Vu0::Q(self->lookOffset) = Vu0::Zero();
    Vu0::Q(self->lookVelocity) = Vu0::Zero();
}

// Gets the pose of a target: the tracked one as it already is, any other captured now.
void GetCameraTargetPose(Camera* self, Collider* target, CameraTargetPose* out, f32 dt)
{
    Vec4 lookAhead;
    if (target == self->currentTarget) {
        *out = self->targetPose;
    } else {
        target->descriptor()->capturePose(target, dt, &out->pose);
        ComputeTargetLookAheadOffset(self, target, out, &lookAhead);
        Vu0::Q(out->lookAheadPosition) = Vu0::Add(Vu0::Q(out->pose.position), Vu0::Q(lookAhead));
    }
}

// Computes the four fog terms the VU programs take, for a share (factor) of the camera's fog strength. They make
// the fog factor at depth d as out[0] + out[1] * min(1, out[2] / d): a reciprocal fitted through no fog at
// fogNear and fogStrength at fogFar, so that the fog keeps thickening beyond. out[3] is out[0] for the
// vertices the clipper draws again.
void ComputeCameraFogTerms(Camera* self, f32* out, f32 factor)
{
    f32 strength = self->fogStrength * factor;
    FitReciprocalThroughPoints(1.0f, CAMERA_FOG_SCALE, self->fogFar / self->fogNear,
                               (1.0f - strength) * CAMERA_FOG_SCALE, out, out + 1);
    out[0] += CAMERA_FOG_INTEGER_BIAS;
    out[2] = self->fogNear;
    out[3] = out[0] + CAMERA_FOG_TERM_OFFSET;
}

// Rebuilds everything that depends on the field of view, the clip distances or the fog.
void UpdateCameraProjection(Camera* self)
{
    f32 halfTan = Tangent(self->fieldOfView * 0.5f);
    f32 inverseZoom = 1.0f / self->fieldOfView;
    f32 aspect = self->aspectRatio;
    self->projectionScaleY = halfTan;
    self->projectionScaleX = halfTan * aspect;
    self->zoomedDistanceScale = MaxF(1.0f, self->distanceScale * inverseZoom);
    self->nearClearance = halfTan * Fpu::Sqrt(aspect * aspect + 1.0f) * self->nearDistance + 1.0f;
    BuildProjectionMatrix(&self->projection, GS_FIELD_WIDTH / (halfTan * aspect * CAMERA_PROJECTION_UNIT),
                          GS_FIELD_HEIGHT / (halfTan * CAMERA_PROJECTION_UNIT), 0.0f, 0.0f, self->nearDistance,
                          self->farDistance);
    ComputeCameraFogTerms(self, self->fogTerms, 1.0f);
    UpdateCameraMatrices(self);
}

// Sets the camera's defaults and sets up its five controllers.
void InitCamera(Camera* self)
{
    InitObject(self);
    self->distanceScale = 1.0f;
    self->fieldOfView = 1.0f;
    self->fieldOfViewGoal = 1.0f;
    self->fieldOfViewRamp = g_cameraDefaultRamp;
    self->aspectRatio = CAMERA_DEFAULT_ASPECT;
    self->nearDistance = CAMERA_DEFAULT_NEAR;
    self->farDistance = CAMERA_DEFAULT_FAR;
    self->fogNear = g_cameraDefaultFogNear;
    self->fogFar = g_cameraDefaultFogFar;
    self->fogStrength = g_cameraDefaultFogStrength;
    self->fogColor = g_cameraDefaultFogColor;
    self->rotationMatrix = g_identityMatrix;
    UpdateCameraProjection(self);
    self->idleController.vt = &g_idleCameraControllerMethods;
    SetCameraControllerOwner(&self->idleController, self);
    self->targetController.vt = &g_targetCameraControllerMethods;
    InitTargetCameraController(&self->targetController, self);
    self->mountedController.vt = &g_mountedCameraControllerMethods;
    InitMountedCameraController(&self->mountedController, self);
    self->shotController.vt = &g_shotCameraControllerMethods;
    SetCameraControllerOwner(&self->shotController, self);
    self->followController.vt = &g_followCameraControllerMethods;
    SetCameraControllerOwner(&self->followController, self);
    ResetCamera(self, 1);
}

// SnapCameraFieldOfView on the current camera.
void SnapCurrentCameraFieldOfView(void* object, f32 fieldOfView)
{
    SnapCameraFieldOfView(g_camera, fieldOfView);
}

// SetCameraNearDistance on the current camera.
void SetCurrentCameraNearDistance(void* object, f32 distance)
{
    SetCameraNearDistance(g_camera, distance);
}

// SetCameraFarDistance on the current camera.
void SetCurrentCameraFarDistance(void* object, f32 distance)
{
    SetCameraFarDistance(g_camera, distance);
}

// SetCameraFogNear on the current camera.
void SetCurrentCameraFogNear(void* object, f32 distance)
{
    SetCameraFogNear(g_camera, distance);
}

// SetCameraFogFar on the current camera.
void SetCurrentCameraFogFar(void* object, f32 distance)
{
    SetCameraFogFar(g_camera, distance);
}

// SetCameraFogStrength on the current camera.
void SetCurrentCameraFogStrength(void* object, f32 strength)
{
    SetCameraFogStrength(g_camera, strength);
}

// SetCameraFogColor on the current camera.
void SetCurrentCameraFogColor(void* object, const Rgba* color)
{
    SetCameraFogColor(g_camera, color);
}

// SetCameraDistanceScale on the current camera.
void SetCurrentCameraDistanceScale(void* object, f32 scale)
{
    SetCameraDistanceScale(g_camera, scale);
}

// Moves the camera without turning it.
void SetCameraPosition(Camera* self, Vec4* position)
{
    SetCameraPlacement(self, position, NULL);
}

// Turns the camera without moving it.
void SetCameraOrientation(Camera* self, const Mat3* orientation)
{
    SetCameraPlacement(self, NULL, orientation);
}

// Sets the field of view at once, without easing.
void SnapCameraFieldOfView(Camera* self, f32 fieldOfView)
{
    self->fieldOfView = fieldOfView;
    self->fieldOfViewGoal = fieldOfView;
    self->fieldOfViewSpeed = 0.0f;
    UpdateCameraProjection(self);
}

// Sets the distance of the near plane.
void SetCameraNearDistance(Camera* self, f32 distance)
{
    self->nearDistance = distance;
    UpdateCameraProjection(self);
}

// Sets the distance of the far plane.
void SetCameraFarDistance(Camera* self, f32 distance)
{
    self->farDistance = distance;
    UpdateCameraProjection(self);
}

// Sets the distance where the fog starts.
void SetCameraFogNear(Camera* self, f32 distance)
{
    self->fogNear = distance;
    UpdateCameraProjection(self);
}

// Sets the distance where the fog reaches its strength.
void SetCameraFogFar(Camera* self, f32 distance)
{
    self->fogFar = distance;
    UpdateCameraProjection(self);
}

// Sets how strong the fog is, 0 to 1.
void SetCameraFogStrength(Camera* self, f32 strength)
{
    self->fogStrength = strength;
    UpdateCameraProjection(self);
}

// Sets the color of the fog.
void SetCameraFogColor(Camera* self, const Rgba* color)
{
    self->fogColor = *color;
    UpdateCameraProjection(self);
}

// Sets the scale of every draw distance.
// Bug: rebuilds the current camera's projection, not self's.
void SetCameraDistanceScale(Camera* self, f32 scale)
{
    self->distanceScale = scale;
    UpdateCameraProjection(g_camera);
}

// Leaves the camera with the idle controller alone, snapping, for a new level; placeAtStart also moves it to
// its first place.
void ResetCamera(Camera* self, s32 placeAtStart)
{
    if (placeAtStart != 0) {
        PlaceCameraLookingAt(self, &g_cameraResetPosition, &g_cameraResetTarget);
    }
    self->controllerCount = 0;
    SetIdleCameraControllerValue(&self->idleController, 0);
    PushCameraController(self, CAMERA_PRIORITY_IDLE, &self->idleController, NULL, NULL);
    SnapCamera(self, NULL);
    self->areaMask = VISIBILITY_ALL_AREAS;
    self->shakeStartTime = CAMERA_NO_SHAKE_TIME;
}

// Drops all the tracked objects.
void ClearCameraTrackedObjects(Camera* self)
{
    self->trackedObjectCount = 0;
}

// Tracks an object: what stands between it and the camera fades. Left out when there is no room.
void AddCameraTrackedObject(Camera* self, PlacedObject* object)
{
    if (self->trackedObjectCount < ARRAY_COUNT(self->trackedObjects)) {
        self->trackedObjects[self->trackedObjectCount++] = object;
    }
}

// Stops tracking an object.
void RemoveCameraTrackedObject(Camera* self, PlacedObject* object)
{
    for (s32 i = 0; i < self->trackedObjectCount; i++) {
        if (object == self->trackedObjects[i]) {
            CopyMemory(&self->trackedObjects[i], &self->trackedObjects[i + 1],
                       (self->trackedObjectCount - i - 1) * sizeof(self->trackedObjects[0]));
            self->trackedObjectCount--;
            return;
        }
    }
}

// Collider filter: what may stand between the camera and what it tracks.
s32 IsCameraObstacle(void* context, Collider* collider)
{
    return collider->cameraClass == CAMERA_CLASS_OBSTACLE
        || collider->nodeFadeGroups;
}

// Fades the parts of a collider's model in a span's fade group: the entries from the span's group up to the next one
// that starts a group.
static inline void FadePartGroup(Collider* collider, ColliderSpan* span)
{
    for (s32 i = span->group; i < collider->fadePartCount; i++) {
        FadeGroupPart* entry = &collider->fadeParts[i];
        if (entry->group >= 0 && i != span->group) {
            break;
        }
        collider->model.partStates[entry->part].fadeUntil = g_gameClock.elapsed + CAMERA_PART_FADE_TIME;
    }
}

// Fades the model parts that stand between the camera and the objects it tracks.
void FadeCameraObstructingParts(Camera* self)
{
    Vec4 boxMin;
    Vec4 boxMax;
    ColliderSpan spans[32];
    s32 colliderCount;
    Collider** colliders;
    PushBackMemoryMark();
    boxMin = boxMax = self->position;
    for (s32 i = 0; i < self->trackedObjectCount; i++) {
        PlacedObject* object = self->trackedObjects[i];
        if (object->flags & PLACED_FLAG_IN_ACTIVE_LISTS) {
            Vu0::Q(boxMin) = Vu0::Min(Vu0::Q(boxMin), Vu0::Q(object->worldPos));
            Vu0::Q(boxMax) = Vu0::Max(Vu0::Q(boxMax), Vu0::Q(object->worldPos));
        }
    }
    GatherCollidersInBox(g_currentWorld, NULL, &boxMin, &boxMax, IsCameraObstacle, NULL, &colliderCount, &colliders);
    for (s32 j = 0; j < colliderCount; j++) {
        Collider* collider = colliders[j];
        for (s32 k = 0; k < self->trackedObjectCount; k++) {
            PlacedObject* object = self->trackedObjects[k];
            if (!(object->flags & PLACED_FLAG_IN_ACTIVE_LISTS)) {
                continue;
            }
            s32 spanCount = CollectFaceTreeSpans(collider->tree.nodes, &self->position, &object->worldPos,
                                                 collider->nodeFadeGroups, ARRAY_COUNT(spans), spans);
            ColliderSpan* end = &spans[spanCount];
            for (ColliderSpan* span = spans; span < end; span++) {
                if (span->group >= 0) {
                    FadePartGroup(collider, span);
                }
            }
        }
    }
    PopBackMemoryMark();
}

// Per-frame update: the first controller moves the camera, and if that puts another one first, so does that
// one. A snap lasts until an update with endSnap.
void UpdateCamera(Camera* self, s32 endSnap, f32 dt)
{
    if (self->snapQueued != 0) {
        self->snapQueued = 0;
        self->snapping = 1;
        self->hasSnapAngle = 0;
    }
    if (self->controllerCount > 0) {
        CameraController* controller = self->controllers[0].controller;
        CameraController* previous = NULL;
        Collider* trackedTarget = NULL;
        while (controller != previous) {
            // A target's pose is captured once a frame, however many controllers follow it
            Collider* target = self->controllers[0].target;
            CameraTargetPose* targetPose;
            if (target) {
                targetPose = &self->targetPose;
                if (target != trackedTarget) {
                    target->descriptor()->capturePose(target, dt, &targetPose->pose);
                    if (previous || target != self->currentTarget) {
                        ResetCameraTracking(self, target, targetPose);
                    }
                    TrackCameraTarget(self, target, dt, targetPose);
                    self->currentTarget = target;
                    trackedTarget = target;
                }
            } else {
                targetPose = NULL;
            }
            if (controller->vt->update) {
                controller->vt->update(controller, targetPose,
                                       (g_padRouting & PAD_ROUTING_CAMERA) ? &g_padRecord : &g_blankPadRecord, dt);
            }
            previous = controller;
            if (self->controllerCount <= 0) {
                break;
            }
            controller = self->controllers[0].controller;
        }
    }
    if (self->snapping != 0) {
        SnapCameraFieldOfView(self, self->fieldOfViewGoal);
    } else if (self->fieldOfView != self->fieldOfViewGoal) {
        self->fieldOfView = ApproachValueLimitingAcceleration(self->fieldOfView, self->fieldOfViewSpeed, self->fieldOfViewGoal,
                                                          dt, &self->fieldOfViewRamp, &self->fieldOfViewSpeed);
        UpdateCameraProjection(self);
    }
    if (endSnap != 0) {
        self->hasSnapAngle = 0;
        self->snapping = 0;
    }
}

// Builds the two frames that face the camera: groundFrame stands upright and billboardFrame tilts with it.
void BuildCameraFacingFrames(Camera* self)
{
    Mat3 m;
    Vu0::Set(m.r[0], Vu0::Vec::Of(Vu0::FromFloats(-self->forward.x, -self->forward.y, 0.0f)));
    Vu0::Set(m.r[0], Vu0::NormalizeOr(Vu0::Vec::Of(m.r[0]), Vu0::Vec::Of(g_unitXVector)));
    Vu0::Q(m.r[1]) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(m.r[0]));
    m.r[2] = g_unitZVector;
    self->groundFrame = m;
    Vu0::Q(m.r[0]) = Vu0::Negate(Vu0::Q(self->forward));
    Vu0::Q(m.r[1]) = Vu0::Negate(Vu0::Q(self->left));
    m.r[2] = self->up;
    self->billboardFrame = m;
}

// Computes the world point at a place on the screen and a depth: the inverse of ProjectPointToCamera.
void UnprojectCameraPoint(Camera* camera, const Vec4* screen, Vec4* out)
{
    Vec4 local;
    local.x = screen->z;
    local.y = -screen->x;
    local.z = screen->y;
    if (local.x > CAMERA_MIN_DEPTH) {
        local.y *= local.x;
        local.z *= local.x;
    }
    local.y *= camera->projectionScaleX;
    local.z *= camera->projectionScaleY;
    Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(camera->rotationMatrix, Vu0::Q(local)), Vu0::Q(camera->position));
}

// Computes where a world point is on the screen: x to the right and y up, from -1 to 1, and its depth in z.
void ProjectPointToCamera(Camera* camera, const Vec4* point, Vec4* out)
{
    Vec4 local;
    Vu0::Q(local) = Vu0::RotateTransposed(camera->rotationMatrix, Vu0::Sub(Vu0::Q(*point), Vu0::Q(camera->position)));
    out->z = local.x;
    out->y = local.z;
    out->x = -local.y;
    out->x /= camera->projectionScaleX;
    out->y /= camera->projectionScaleY;
    if (local.x > CAMERA_MIN_DEPTH) {
        out->x /= local.x;
        out->y /= local.x;
    }
}

// Updates what depends on where the camera ended up: the frames that face it and the areas it sees. Outside
// every area it goes on seeing those it saw last.
void UpdateCameraLocation(Camera* self)
{
    BuildCameraFacingFrames(self);
    World* world = g_currentWorld;
    if (world) {
        Vec4 position = self->position;
        s32 areaMask;
        FindVisibilityAreasAtPoint(world->visibilityAreaTree, &position, &areaMask);
        if (areaMask != 0) {
            self->areaMask = areaMask;
        }
    }
}

// Builds the matrix from the world to the GS's drawing space for a camera at position, turned by rotation.
void BuildViewProjectionMatrix(const Vec4* position, const Mat3* rotation, const Mat4A* projection, Mat4A* out)
{
    Mat4A frame;
    Mat4A view;
    // The GS's axes are right, down and into the screen
    InitIdentityMatrix(&frame);
    for (s32 i = 0; i < 3; i++) {
        frame.m[0][i] = -(&rotation->r[1].x)[i];
        frame.m[1][i] = -(&rotation->r[2].x)[i];
        frame.m[2][i] = (&rotation->r[0].x)[i];
        frame.m[3][i] = (&position->x)[i];
    }
    InvertMatrix4x4(&frame, &view);
    *out = MultiplyMatrices(*projection, view);
}

// Computes the normals of the four side planes of a view along axes->r[0], from the tangents of half its
// fields of view.
void BuildFrustumSideNormals(Mat3* axes, Vec4* out, f32 halfWidth, f32 halfHeight)
{
    Vu0::Q(out[0]) = Vu0::Cross(Vu0::Q(axes->r[2]),
                                Vu0::Normalize(Vu0::MulAddX(Vu0::Q(axes->r[0]), Vu0::Q(axes->r[1]), Vu0::Scalar(halfWidth))));
    Vu0::Q(out[1]) = Vu0::Cross(Vu0::Normalize(Vu0::MulAddX(Vu0::Q(axes->r[0]), Vu0::Q(axes->r[1]), Vu0::Scalar(-halfWidth))),
                                Vu0::Q(axes->r[2]));
    Vu0::Q(out[2]) = Vu0::Cross(Vu0::Normalize(Vu0::MulAddX(Vu0::Q(axes->r[0]), Vu0::Q(axes->r[2]), Vu0::Scalar(halfHeight))),
                                Vu0::Q(axes->r[1]));
    Vu0::Q(out[3]) = Vu0::Cross(Vu0::Q(axes->r[1]),
                                Vu0::Normalize(Vu0::MulAddX(Vu0::Q(axes->r[0]), Vu0::Q(axes->r[2]), Vu0::Scalar(-halfHeight))));
}

// Rebuilds the matrices and side planes of the view after the camera moved or turned. A shaking camera only
// draws the shake, a roll that dies away: its own place and rotation stay as they are.
void UpdateCameraMatrices(Camera* self)
{
    Vec4 pos;
    Vec4 turn;
    Mat3 rotation;
    f32 elapsed = g_gameClock.time - self->shakeStartTime;
    if (g_cameraShakeDuration < elapsed) {
        BuildViewProjectionMatrix(&self->position, &self->rotationMatrix, &self->projection, &self->viewProjection);
    } else {
        f32 progress = elapsed / g_cameraShakeDuration;
        f32 amount = g_unitRange.Limit(g_cameraShakeFalloffCurve.Eval(progress));
        f32 shake = Sine(elapsed * g_cameraShakeAngularFrequency) * amount;
        u128 offset = Vu0::Rotate(self->rotationMatrix, Vu0::Q(g_cameraShakeOffset));
        Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->position), offset, Vu0::Scalar(shake));
        Vu0::Q(turn) = Vu0::MulX(Vu0::Q(g_cameraShakeRotation), Vu0::Scalar(shake));
        BuildRotationFromVector(&turn, &rotation);
        rotation = MulRotation(self->rotationMatrix, rotation);
        Vec4 scale;
        Vec4 shift;
        Mat4A projection;
        Vu0::Q(scale) = Vu0::MulAddX(Vu0::Q(g_unitScale), Vu0::Q(g_cameraShakeProjectionScale), Vu0::Scalar(shake));
        Vu0::Q(shift) = Vu0::MulX(Vu0::Q(g_cameraShakeProjectionShift), Vu0::Scalar(shake));
        BuildProjectionMatrix(&projection, scale.x * GS_FIELD_WIDTH / (self->projectionScaleX * CAMERA_PROJECTION_UNIT),
                              scale.y * GS_FIELD_HEIGHT / (self->projectionScaleY * CAMERA_PROJECTION_UNIT), shift.x, shift.y,
                              self->nearDistance, self->farDistance);
        BuildViewProjectionMatrix(&pos, &rotation, &projection, &self->viewProjection);
    }
    InvertMatrix4x4(&self->viewProjection, &self->inverseViewProjection);
    BuildFrustumSideNormals(&self->rotationMatrix, self->sideNormals, self->projectionScaleX, self->projectionScaleY);
    // The sphere tests take the four planes at once, a component at a time
    f32* normal3 = &self->sideNormals[3].x;
    f32* row = self->planes[0];
    f32* normal2 = &self->sideNormals[2].x;
    f32* normal1 = &self->sideNormals[1].x;
    f32* normal0 = &self->sideNormals[0].x;
    for (s32 i = 0; i < 3; i++) {
        row[0] = *normal0++;
        row[1] = *normal1++;
        row[2] = *normal2++;
        row[3] = *normal3++;
        row += 4;
    }
}

// Writes the packet that gives the VU programs the camera's matrices.
void WriteCameraMatricesPacket(Camera* self)
{
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifBaseOffset(&g_vifPacketWriter, 0, 0);
    WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, &self->viewProjection, VU1_VIEW_PROJECTION);
    WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, &self->inverseViewProjection, VU1_INVERSE_VIEW_PROJECTION);
    CloseDmaTag(&g_vifPacketWriter);
}

// Moves and turns the camera, each only if given, and stops its orbit's springs.
void SetCameraPlacement(Camera* self, const Vec4* position, const Mat3* orientation)
{
    if (position) {
        self->position = *position;
    }
    if (orientation) {
        self->forward = orientation->r[0];
        self->left = orientation->r[1];
        self->up = orientation->r[2];
    }
    UpdateCameraMatrices(self);
    self->distanceRate = self->headingRate = self->pitchRate = self->yawRate = self->tiltRate = 0.0f;
}

// Puts the camera at eye, looking at focus.
void PlaceCameraLookingAt(Camera* self, const Vec4* eye, const Vec4* focus)
{
    UpdateOrbitCameraPlacement(self, 0, eye, focus, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
}

// Closer to its focus than this, an orbit's angles turn no faster than they would here.
#define CAMERA_ORBIT_MIN_RADIUS 100.0f

// Turns a velocity at eye into the rates of an orbit around focus: of its heading, its pitch and its distance.
// Near the focus the angles' rates are held down.
void ComputeOrbitRates(const Vec4* focus, const Vec4* eye, const Vec4* velocity, f32* headingRate, f32* pitchRate,
                       f32* distanceRate)
{
    Mat3 basis;
    Vec4 offset;
    Vec4 local;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*eye), Vu0::Q(*focus));
    BuildBasisFromX(&offset, &basis);
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
    if (len < 1e-4f) {
        *distanceRate = *headingRate = *pitchRate = 0.0f;
    } else {
        Vu0::Q(local) = Vu0::RotateTransposed(basis, Vu0::Q(*velocity));
        if (len < CAMERA_ORBIT_MIN_RADIUS) {
            len = CAMERA_ORBIT_MIN_RADIUS;
        }
        *distanceRate = local.x;
        *headingRate = local.y / len;
        *pitchRate = local.z / len;
    }
}

// Computes the velocity at eye of an orbit around focus: the inverse of ComputeOrbitRates.
void ComputeOrbitVelocity(const Vec4* focus, const Vec4* eye, Vec4* velocity, f32 headingRate, f32 pitchRate, f32 distanceRate)
{
    Mat3 basis;
    Vec4 offset;
    Vec4 local;
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*eye), Vu0::Q(*focus));
    BuildBasisFromX(&offset, &basis);
    f32 len = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(offset)));
    Vu0::Q(local) = Vu0::FromFloats(distanceRate, len * headingRate, len * pitchRate);
    Vu0::Q(*velocity) = Vu0::RotateXyz(basis, Vu0::Q(local));
}

// Moves the orbit to another focus, keeping the camera's velocity, so that its motion does not jump.
void MoveCameraOrbitFocus(Camera* self, const Vec4* focus)
{
    Vec4 velocity;
    ComputeOrbitVelocity(&self->orbitFocus, &self->position, &velocity, self->headingRate, self->pitchRate, self->distanceRate);
    ComputeOrbitRates(focus, &self->position, &velocity, &self->headingRate, &self->pitchRate, &self->distanceRate);
    self->orbitFocus = *focus;
}

// Where position and view each have more than this to turn, in opposite ways, one goes the other way round.
#define CAMERA_ORBIT_FAR_TURN 2.0f
// The farthest the orbit's springs may pull at once: turns in radians, the distance in units.
#define CAMERA_ORBIT_MAX_TURN 1.5f
#define CAMERA_ORBIT_MAX_PITCH 0.75f
#define CAMERA_ORBIT_MAX_DISTANCE 500.0f

// Returns a turn that ends at the same angle the other way round.
static inline f32 TurnOtherWay(f32 turn)
{
    if (turn < 0.0f) {
        return turn + TWO_PI;
    }
    return turn - TWO_PI;
}

// Steps one of the orbit's rates as a damped spring with delta left to go.
static inline void SpringOrbitRate(f32* rate, f32 delta, f32 stiffness, f32 damping, f32 dt)
{
    *rate += (delta * stiffness + *rate * damping) * dt;
}

// Returns how many times too far an orbit's springs would pull with this much left to go, at least 1.
static inline f32 ComputeOrbitOvershoot(f32 heading, f32 pitch, f32 distance, f32 yaw, f32 tilt)
{
    f32 overshoot = 1.0f;
    f32 ratio = fabsf(heading) * (1.0f / CAMERA_ORBIT_MAX_TURN);
    if (overshoot < ratio) {
        overshoot = ratio;
    }
    ratio = fabsf(pitch) * (1.0f / CAMERA_ORBIT_MAX_PITCH);
    if (overshoot < ratio) {
        overshoot = ratio;
    }
    ratio = fabsf(distance) * (1.0f / CAMERA_ORBIT_MAX_DISTANCE);
    if (overshoot < ratio) {
        overshoot = ratio;
    }
    ratio = fabsf(yaw) * (1.0f / CAMERA_ORBIT_MAX_TURN);
    if (overshoot < ratio) {
        overshoot = ratio;
    }
    ratio = fabsf(tilt) * (1.0f / CAMERA_ORBIT_MAX_PITCH);
    if (overshoot < ratio) {
        overshoot = ratio;
    }
    return overshoot;
}

// Puts the camera at eye, looking at focus, which it keeps at (screenOffsetX, screenOffsetY) on the screen,
// from -1 to 1 to the right and up. With CAMERA_ORBIT_EASED it springs there, turning around focus rather
// than cutting across. unusedMode and unusedScale have no effect.
void UpdateOrbitCameraPlacement(Camera* self, s32 flags, const Vec4* eye, const Vec4* focus, s32 unusedMode, f32 stiffness,
                                f32 damping, f32 unusedScale, f32 screenOffsetX, f32 screenOffsetY, f32 dt)
{
    Vec4 offset;
    Vec4 pos;
    Mat3 m;
    f32 heading, pitch, dist;
    f32 curHeading, curPitch, curDist, curYaw, curTilt;
    f32 newHeading, newPitch, newDist, newYaw, newTilt;
    if (self->snapping != 0) {
        flags &= ~CAMERA_ORBIT_EASED;
    }
    ConvertOffsetToSpherical(eye, focus, &heading, &pitch, &dist);
    f32 yaw = heading + PI + screenOffsetX * self->fieldOfView * self->aspectRatio * 0.5f;
    f32 tilt = -pitch - screenOffsetY * self->fieldOfView * 0.5f;
    ConvertOffsetToSpherical(&self->position, &self->orbitFocus, &curHeading, &curPitch, &curDist);
    ConvertVectorToAngles(&self->forward, &curYaw, &curTilt);
    if ((flags & CAMERA_ORBIT_EASED) == 0) {
        newYaw = yaw;
        newTilt = tilt;
        newHeading = heading;
        newPitch = pitch;
        newDist = dist;
    } else {
        f32 dHeading = WrapAngle(heading - curHeading);
        f32 dPitch = pitch - curPitch;
        f32 dDist = dist - curDist;
        f32 dYaw = WrapAngle(yaw - curYaw);
        f32 dTilt = tilt - curTilt;
        // When the position and the view both have far to turn, in opposite ways, the one with less to turn goes
        // round the other way, so that they turn together
        if (fabsf(dHeading) > CAMERA_ORBIT_FAR_TURN && fabsf(dYaw) > CAMERA_ORBIT_FAR_TURN && dHeading * dYaw < 0.0f) {
            if (fabsf(dYaw) < fabsf(dHeading)) {
                dYaw = TurnOtherWay(dYaw);
            } else {
                dHeading = TurnOtherWay(dHeading);
            }
        }
        // Scale all five down together, so that the path stays the same
        f32 overshoot = ComputeOrbitOvershoot(dHeading, dPitch, dDist, dYaw, dTilt);
        dHeading /= overshoot;
        dPitch /= overshoot;
        dDist /= overshoot;
        dYaw /= overshoot;
        dTilt /= overshoot;
        SpringOrbitRate(&self->headingRate, dHeading, stiffness, damping, dt);
        SpringOrbitRate(&self->pitchRate, dPitch, stiffness, damping, dt);
        SpringOrbitRate(&self->distanceRate, dDist, stiffness, damping, dt);
        SpringOrbitRate(&self->yawRate, dYaw, stiffness, damping, dt);
        SpringOrbitRate(&self->tiltRate, dTilt, stiffness, damping, dt);
        newHeading = curHeading + self->headingRate * dt;
        newPitch = curPitch + self->pitchRate * dt;
        newDist = curDist + self->distanceRate * dt;
        newYaw = curYaw + self->yawRate * dt;
        newTilt = curTilt + self->tiltRate * dt;
    }
    ComputeDirectionFromAngles(&offset, newHeading, newPitch, newDist);
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(*focus), Vu0::Q(offset));
    BuildYawPitchMatrix(newYaw, newTilt, &m);
    self->position = pos;
    self->forward = m.r[0];
    self->left = m.r[1];
    self->up = m.r[2];
    UpdateCameraMatrices(self);
    self->orbitFocus = *focus;
}

// Computes the heading in the world that a stick (CameraRelativeStick) points to on the screen.
void ComputeCameraRelativeStickHeading(Camera* self, PadRecord* pad, s32 stick, f32* out)
{
    f32 stickAngle;
    switch (stick) {
    case CAMERA_RELATIVE_STICK_LEFT:
        stickAngle = ArctangentOfRatio(-pad->leftStick.x, pad->leftStick.y);
        break;
    case CAMERA_RELATIVE_STICK_RIGHT:
        stickAngle = ArctangentOfRatio(-pad->rightStick.x, pad->rightStick.y);
        break;
    default:
        stickAngle = 0.0f;
        break;
    }
    *out = WrapAngle(stickAngle + ArctangentOfRatio(self->forward.y, self->forward.x));
}

// Moves count entries of the controllers up or down their list.
static inline void MoveControllerEntries(CameraControllerEntry* dst, const CameraControllerEntry* src, s32 count)
{
    MoveMemory(dst, src, count * sizeof(CameraControllerEntry));
}

// Adds a controller to the camera, after those of the same priority or a higher one. The first moves the camera.
void PushCameraController(Camera* self, s32 priority, CameraController* controller, Collider* target, void* argument)
{
    s32 i;
    for (i = 0; i < self->controllerCount; i++) {
        CameraControllerEntry* entry = &self->controllers[i];
        if (entry->priority < priority) {
            break;
        }
    }
    // Bug: the capacity is not checked, so with too many controllers this writes past the entries.
    MoveControllerEntries(&self->controllers[i + 1], &self->controllers[i], self->controllerCount - i);
    self->controllers[i].priority = priority;
    self->controllers[i].controller = controller;
    self->controllers[i].target = target;
    self->controllers[i].argument = argument;
    self->controllerCount++;
    if (controller->vt->pushed) {
        controller->vt->pushed(controller, argument);
    }
    if (i == 0) {
        if (self->controllerCount >= 2) {
            CameraController* oldTop = self->controllers[1].controller;
            if (oldTop->vt->deactivate) {
                oldTop->vt->deactivate(oldTop, self->controllers[1].argument);
            }
        }
        self->controllerSwitchTime = g_gameClock.time;
        if (controller->vt->activate) {
            controller->vt->activate(controller, argument);
        }
    }
}

// Removes the controllers that match all of the arguments that flags (CameraControllerMatch) select. When the
// first one goes, the next takes over.
void RemoveCameraControllers(Camera* self, s32 flags, s32 priority, CameraController* controller, Collider* target,
                             void* argument)
{
    void* topArgument = NULL;
    CameraController* topController = NULL;
    CameraControllerEntry* kept = self->controllers;
    CameraControllerEntry* entry = kept;
    for (s32 i = 0; i < self->controllerCount; i++, entry++) {
        if ((!(flags & CAMERA_MATCH_PRIORITY) || priority == entry->priority)
            && (!(flags & CAMERA_MATCH_CONTROLLER) || controller == entry->controller)
            && (!(flags & CAMERA_MATCH_TARGET) || target == entry->target)
            && (!(flags & CAMERA_MATCH_ARGUMENT) || argument == entry->argument)) {
            if (i == 0) {
                topArgument = entry->argument;
                topController = entry->controller;
            }
            if (entry->controller->vt->removed) {
                entry->controller->vt->removed(entry->controller, entry->argument);
            }
        } else {
            *kept++ = *entry;
        }
    }
    self->controllerCount = kept - self->controllers;
    if (topController) {
        if (topController->vt->deactivate) {
            topController->vt->deactivate(topController, topArgument);
        }
        if (self->controllerCount > 0) {
            self->controllerSwitchTime = g_gameClock.time;
            CameraController* newTop = self->controllers[0].controller;
            if (newTop->vt->activate) {
                newTop->vt->activate(newTop, self->controllers[0].argument);
            }
        }
    }
}

// Whether a sphere at an offset from the camera is within a draw distance, which the zoom stretches, and in
// *fade the alpha to draw it at: it falls from 1 to 0 over the last CAMERA_FADE_BAND.
s32 ComputeCameraDistanceFade(Camera* self, u128 offset, f32* fade, f32 radius, f32 drawDistance)
{
    f32 scale = self->zoomedDistanceScale;
    f32 dist2 = Vu0::ToFloat(Vu0::Dot(offset, offset));
    f32 far = drawDistance * scale + radius;
    f32 far2 = far * far;
    if (far2 < dist2) {
        return 0;
    }
    f32 near = far - scale * CAMERA_FADE_BAND;
    f32 near2 = near * near;
    *fade = (near2 < dist2) ? (far2 - dist2) / (far2 - near2) : 1.0f;
    return 1;
}

// Computes a point's place around origin, or around the world's when that is null: its angle, its distance on
// the ground and its height, each optional.
void ConvertOffsetToCylindrical(const Vec4* point, const Vec4* origin, f32* angle, f32* dist, f32* height)
{
    Vec4 d;
    if (origin) {
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(*origin));
    } else {
        d = *point;
    }
    if (angle) {
        *angle = WrapAngle(ArctangentOfRatio(d.y, d.x));
    }
    if (dist) {
        Vu0::StoreX(*dist, Vu0::LengthXY(Vu0::Q(d)));
    }
    if (height) {
        *height = d.z;
    }
}

// Computes a point's place around origin, or around the world's when that is null: its heading, its pitch above
// the ground and its distance, each optional.
void ConvertOffsetToSpherical(const Vec4* point, const Vec4* origin, f32* heading, f32* pitch, f32* dist)
{
    Vec4 d;
    if (origin) {
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(*point), Vu0::Q(*origin));
    } else {
        d = *point;
    }
    if (heading) {
        *heading = WrapAngle(ArctangentOfRatio(d.y, d.x));
    }
    if (pitch) {
        *pitch = WrapAngle(ArctangentOfRatio(d.z, Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(d)))));
    }
    if (dist) {
        Vu0::StoreX(*dist, Vu0::Length(Vu0::Q(d)));
    }
}

// Makes the camera go straight to its place instead of easing: to the given angle around its target, or with a
// null angle to one the controller chooses.
void SnapCamera(Camera* self, f32* angle)
{
    self->snapping = 1;
    if (angle) {
        self->hasSnapAngle = 1;
        self->snapAngle = *angle;
    }
}

// Makes the camera snap on its next update.
void QueueCameraSnap(Camera* self)
{
    self->snapQueued = 1;
}

// Snaps the camera to an angle its controller chooses.
void SnapCameraWithoutAngle(Camera* self)
{
    SnapCamera(self, NULL);
}

// Makes the camera ease from what it shows at (screenX, screenY) now to point, for a controller that takes
// over: the aim starts off point by as far as it is from there.
void SetCameraAimOffsetFromScreenPoint(Camera* self, Vec4* point, f32 screenX, f32 screenY)
{
    Vec4 dir;
    Vec4 rayPoint;
    f32 along;
    f32 dist;
    self->aimOffsetVelocity = g_zeroVector;
    dir.x = 1.0f;
    dir.y = -screenX * self->projectionScaleX;
    dir.z = screenY * self->projectionScaleY;
    Vu0::Q(rayPoint) = Vu0::MulAddX(Vu0::Q(self->position), Vu0::Rotate(self->rotationMatrix, Vu0::Q(dir)), Vu0::Scalar(100.0f));
    MeasurePointToLine(point, &self->position, &rayPoint, &along, &dist);
    Vu0::Q(rayPoint) = Vu0::PointBetween(self->position, rayPoint, along);
    Vu0::Q(self->aimOffset) = Vu0::Sub(Vu0::Q(rayPoint), Vu0::Q(*point));
}

// Puts the camera at eye and turns it so that target is at (screenX, screenY) on the screen, once the aim offset
// that SetCameraAimOffsetFromScreenPoint set has sprung back to 0.
void AimCameraAtPointWithSpring(Camera* self, Vec4* target, Vec4* eye, f32 screenX, f32 screenY)
{
    Vec4 aimed;
    f32 yaw;
    f32 pitch;
    f32 dist;

    self->position = *eye;
    SpringCameraVector(self, &self->aimOffset, &self->aimOffsetVelocity, &g_zeroVector, g_cameraAimSpringStiffness,
                       g_cameraAimSpringDamping, g_gameClock.dt);
    Vu0::Q(aimed) = Vu0::Add(Vu0::Q(*target), Vu0::Q(self->aimOffset));
    ConvertOffsetToSpherical(&aimed, eye, &yaw, &pitch, &dist);
    yaw += Arctangent(screenX * self->projectionScaleX);
    pitch -= Arctangent(screenY * self->projectionScaleY);
    BuildYawPitchMatrix(yaw, pitch, &self->rotationMatrix);
    UpdateCameraMatrices(self);
}

// Finds the first stretch of a segment longer than minLength that none of the colliders is in, and where it
// starts and ends (each optional), all as fractions of the segment. Returns 0, with neither set, when there is
// none.
s32 FindFirstFreeSpan(s32 count, Collider** colliders, Vec4* from, Vec4* to, f32 minLength, f32* gapStart, f32* gapEnd)
{
    ColliderSpan spans[64];
    s32 total = 0;
    f32 start;
    f32 end;
    for (s32 i = 0; i < count; i++) {
        total += CollectFaceTreeSpans(colliders[i]->cameraTree.nodes, from, to, NULL, ARRAY_COUNT(spans) - total, &spans[total]);
    }
    total = MergeOverlappingSpans(total, spans);
    s32 k;
    for (k = 0; k <= total; k++) {
        start = (k > 0) ? spans[k - 1].time[1] : 0.0f;
        end = (k < total) ? spans[k].time[0] : 1.0f;
        if (minLength < end - start) {
            break;
        }
    }
    if (k > total) {
        return 0;
    }
    if (gapStart) {
        *gapStart = start;
    }
    if (gapEnd) {
        *gapEnd = end;
    }
    return 1;
}

// Finds the free point nearest origin, no farther than radius, along directions sampled round it; origin itself
// if there is none.
// Bug: the headings cover only half a turn, so the free points on the other side are missed.
void FindNearestFreePointAround(s32 count, Collider** colliders, Vec4* origin, Vec4* out, f32 radius)
{
    Vec4 dir;
    Vec4 candidate;
    Vec4 best;
    f32 gapStart;
    f32 gapEnd;
    // A free stretch has to be longer than twice the depth the point is put at in it
    f32 step = CAMERA_FREE_POINT_DEPTH / radius;
    f32 nearest = F32_MAX;
    best = *origin;
    // Rings from straight down to straight up, with more directions nearer the level
    for (s32 i = 0; i < (s32)ARRAY_COUNT(g_freePointRingSamples); i++) {
        f32 sampleCount = g_freePointRingSamples[i];
        f32 pitch = (i - (s32)ARRAY_COUNT(g_freePointRingSamples) / 2) * (PI / 8.0f);
        for (s32 j = 0; j < sampleCount; j++) {
            ComputeDirectionFromAngles(&dir, j * PI / sampleCount, pitch, radius);
            Vu0::Q(candidate) = Vu0::Add(Vu0::Q(*origin), Vu0::Q(dir));
            if (FindFirstFreeSpan(count, colliders, origin, &candidate, 2.0f * step, &gapStart, &gapEnd) != 0) {
                if (gapStart > 0.0f) {
                    gapStart += step;
                }
                if (gapStart < nearest) {
                    nearest = gapStart;
                    Vu0::Q(best) = Vu0::PointBetween(*origin, candidate, nearest);
                }
            }
        }
    }
    *out = best;
}

// Pushes value (a position or a velocity) away from the colliders' meshes that a sphere at center touches, by as
// little as leaves no hit with a negative clearance (getClearance), and no farther than limit. context and center
// go to getClearance.
void ComputeConstrainedPushOut(void* context, s32 count, Collider** colliders, MeshHitClearanceFn getClearance, f32 radius,
                               f32 limit, Vec4* center, Vec4* value, Vec4* out)
{
    MeshHitEntry hits[64];
    Vec4 sum;
    s32 total = 0;
    s32 i;
    s32 j;
    for (s32 k = 0; k < count; k++) {
        Collider* collider = colliders[k];
        if (collider->cameraTree.nodes) {
            total += CollectSphereMeshHits(center, radius, collider->cameraTree.cutNodeCapacity,
                                           collider->cameraTree.nodes, NULL, &collider->cameraMeshCopy,
                                           ARRAY_COUNT(hits) - total, &hits[total]);
        }
    }
    if (total == 0) {
        *out = *value;
        return;
    }
    // The push is a sum of the hits' normals: solve for how much of each
    PushBackMemoryMark();
    f32* dots = (f32*)AllocateBackMemory(total * total * sizeof(f32));
    f32* rhs = (f32*)AllocateBackMemory(total * sizeof(f32));
    f32* weights = (f32*)AllocateBackMemory(total * sizeof(f32));
    f32* cursor = dots;
    for (i = 0; i < total; i++) {
        for (j = 0; j < total; j++) {
            Vu0::StoreX(*cursor, Vu0::Dot(Vu0::Q(hits[i].normal), Vu0::Q(hits[j].normal)));
            cursor++;
        }
    }
    cursor = rhs;
    for (i = 0; i < total; i++) {
        *cursor++ = getClearance(context, center, value, &hits[i]);
    }
    SolveActiveSetSystem(total, dots, rhs, weights);
    sum = g_zeroVector;
    cursor = weights;
    for (i = 0; i < total; i++) {
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(hits[i].normal), Vu0::Scalar(*cursor++));
    }
    ClampVectorLength(&sum, &sum, limit);
    PopBackMemoryMark();
    Vu0::Q(*out) = Vu0::Add(Vu0::Q(*value), Vu0::Q(sum));
}

// Collider filter: what the camera may not pass through.
s32 HasCameraTree(void* context, Collider* collider)
{
    return collider->cameraTree.nodes != NULL;
}

// The clearance of a hit of the moving camera (MeshHitClearanceFn): how much faster its velocity leaves the hit
// than the speed that eases it out to its near clearance.
f32 ComputeCameraHitClearance(Camera* self, Vec4* center, Vec4* velocity, MeshHitEntry* hit)
{
    f32 wantedSpeed;
    ApproachValueWithRamp(hit->depth, self->nearClearance - g_cameraProbeRadius, g_gameClock.step,
                          &g_cameraClearanceRamp.ramp, &wantedSpeed);
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(*velocity), Vu0::Q(hit->normal))) - wantedSpeed;
}

// Moves the camera from origin toward dest, sliding along the geometry it would come too close to.
void PushCameraOutOfGeometry(Camera* self, Vec4* origin, Vec4* dest, Vec4* out)
{
    Vec4 velocity;
    Vec4 allowedVelocity;
    Vec4 boxMin;
    Vec4 boxMax;
    s32 colliderCount;
    Collider** colliders;
    Vu0::Set(velocity, Vu0::DivX(Vu0::Sub(Vu0::Q(*dest), Vu0::Q(*origin)), Vu0::LoadScalar(g_gameClock.step)));
    Vu0::Set(boxMin, Vu0::Add(Vu0::Q(*origin), Vu0::Q(g_cameraProbeBoxMin)));
    Vu0::Set(boxMax, Vu0::Add(Vu0::Q(*origin), Vu0::Q(g_cameraProbeBoxMax)));
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, NULL, &boxMin, &boxMax, HasCameraTree, NULL, &colliderCount, &colliders);
    ComputeConstrainedPushOut(self, colliderCount, colliders, (MeshHitClearanceFn)ComputeCameraHitClearance,
                              g_cameraProbeRadius,
                              Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(velocity))) + g_cameraProbeLimitMargin, origin,
                              &velocity, &allowedVelocity);
    Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(*origin), Vu0::Q(allowedVelocity), Vu0::LoadScalar(g_gameClock.step));
    PopBackMemoryMark();
}

// Puts the target controller in a mode (TargetCameraMode) until PopCameraViewMode.
void PushCameraViewMode(Camera* self, s32 mode)
{
    PushTargetCameraMode(&self->targetController, mode);
}

// Puts the target controller back in the mode before. Returns the one that ended, -1 for none.
s32 PopCameraViewMode(Camera* self)
{
    return PopTargetCameraMode(&self->targetController);
}

// The mode the target controller is in, -1 for none.
s32 GetCameraViewMode(Camera* self)
{
    return GetTargetCameraMode(&self->targetController);
}

// Sets the object the target controller zooms in on, the share of the view's height it is to fill, and its
// radius if positive, instead of its own.
void SetCameraFramedObject(Camera* self, PlacedObject* framedObject, f32 frameFraction, f32 framedRadius)
{
    self->targetController.framedObject = framedObject;
    self->targetController.frameFraction = frameFraction;
    self->targetController.framedRadius = framedRadius;
}

// Shakes the camera.
void StartCameraShake(Camera* self)
{
    self->shakeStartTime = g_gameClock.time;
}

// Whether any part of a sphere may be in view, and within a draw distance.
s32 IsSphereInCameraView(Camera* self, Vec4* center, f32 radius, f32 drawDistance)
{
    f32 fade;
    u128 offset = Vu0::Sub(Vu0::Q(*center), Vu0::Q(self->position));
    return IsSphereInFrustum(self, offset, radius) && ComputeCameraDistanceFade(self, offset, &fade, radius, drawDistance);
}
