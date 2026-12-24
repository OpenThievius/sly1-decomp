// SPDX-License-Identifier: CC0-1.0
// The camera's controllers but the follow camera (camera_zone.cpp): idle, target, mounted and shot.
#include "common.h"
#include "placed_object.h"
#include "game_clock.h"
#include "player_state.h"
#include "player.h"
#include "turret.h"
#include "camera.h"
#include "game_progress.h"
#include "binocucom.h"
#include "portrait_window.h"
#include "shapes.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "caption_speaker.h"
#include "camera_shot.h"
#include "functions/camera.h"
#include "functions/iop_commands.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/point_object.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/arctangent.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "playing_sound.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// The milliseconds the Binocucom's ambient loop fades out over.
#define CAMERA_SOUND_AMBIENT_FADE 500

// The camera's near distance while the target camera runs: it stands closer than the others.
#define TARGET_CAMERA_NEAR_DISTANCE 49.0f
// Fields of view this close are the same.
#define FIELD_OF_VIEW_EPSILON 0.0001f

// The springs the camera follows its orbit with: the default ones, those while the sticks turn the view, and those of
// the mounted camera.
#define ORBIT_STIFFNESS 20.0f
#define ORBIT_DAMPING -7.0f
#define STICK_ORBIT_STIFFNESS 400.0f
#define STICK_ORBIT_DAMPING -50.0f
#define MOUNTED_ORBIT_STIFFNESS 100.0f
#define MOUNTED_ORBIT_DAMPING -15.0f

// How far the zoom must be from the one that frames the object before it starts to move there.
#define ZOOM_OUT_THRESHOLD 0.025f
#define ZOOM_IN_THRESHOLD 0.035f

f32 g_targetCameraStartPitch = 0.0f;
f32 g_targetCameraScreenOffsetY = 0.3f;
f32 g_targetCameraAnchorHeight = 70.0f;
f32 g_targetCameraPitchMin = -1.0f;
f32 g_targetCameraPitchMax = 1.0f;
Vec4 g_targetCameraEyeOffset = { -150.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_binocucomEyeOffset = { -25.0f, 0.0f, 0.0f, 0.0f };
PaddedQuadratic g_targetCameraZoomStickCurve = { { 2.0f, 0.0f, -1.0f } };
RampProfile g_targetCameraZoomRamp = { 0.2f, 0.0f, 0.5f, 1.0f };
RampProfile g_targetCameraZoomOutRamp = { 0.25f, 0.0f, 0.75f, 2.25f };
RampProfile g_targetCameraZoomDecayRamp = { 10.0f, 0.0f, 0.1f, 0.0f };
RampProfile g_targetCameraFixedZoomRamp = { 1.0f, 0.4f, 1.5f, 0.0f };
RampProfileHead g_targetCameraTurnDecayRamp = { 5.0f, 0.0f, 0.5f };
f32 g_targetCameraAimStickSpeed = 24.0f;

// Sets the camera the controller works for.
void SetCameraControllerOwner(CameraController* self, Camera* owner)
{
    self->owner = owner;
}

// Whether the controller is the one that moves its camera.
s32 IsTopCameraController(CameraController* self)
{
    return self->owner->controllers[0].controller == self;
}

// Sets the idle controller's value, which has no effect.
void SetIdleCameraControllerValue(IdleCameraController* self, s32 value)
{
    self->unusedValue = value;
}

// Leaves the camera where it is.
void UpdateIdleCameraController(CameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
}

// The point the target camera looks from: the anchor object, else g_targetCameraAnchorHeight above the active
// controllable's place, else the camera's own place.
Vec4 GetTargetCameraAnchorPoint(TargetCameraController* self)
{
    Vec4 r;
    if (self->anchorObject) {
        ConvertPositionToWorld(self->anchorObject, &r);
    } else if (GetActiveControllable()) {
        r = GetActiveControllable()->worldPos;
        r.z += g_targetCameraAnchorHeight;
    } else {
        r = g_camera->position;
    }
    return r;
}

// The camera's own place: a little behind the anchor point, along the view, and less so in the Binocucom.
Vec4 GetTargetCameraEyePoint(TargetCameraController* self)
{
    Vec4 r;
    Mat3 m;
    Vec4* offset =
        (g_player && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) ? &g_binocucomEyeOffset : &g_targetCameraEyeOffset;
    BuildYawPitchMatrix(self->yaw, self->pitch, &m);
    Vec4 target = GetTargetCameraAnchorPoint(self);
    Vu0::V(r) = Vu0::Add(Vu0::Vec::Of(target), Vu0::Rotate(m, Vu0::Vec::Of(*offset)));
    return r;
}

// Starts the loops heard through the Binocucom; the zoom's stays paused until the zoom moves.
void StartTargetCameraSounds(TargetCameraController* self)
{
    StartSoundEffect(SOUND_EFFECT_BINOCUCOM_ZOOM, &self->zoomSound, NULL, NULL, SOUND_DEFAULT_FAR_RANGE,
                     SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
    if (self->zoomSound) {
        PauseIopVoice(self->zoomSound->voice);
    }
    StartSoundEffect(SOUND_EFFECT_BINOCUCOM_AMBIENT, &self->ambientSound, NULL, NULL, SOUND_DEFAULT_FAR_RANGE,
                     SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
    self->zoomSoundPaused = 1;
}

// Puts the camera in a mode (TargetCameraMode) until PopTargetCameraMode, unless too many are waiting.
void PushTargetCameraMode(TargetCameraController* self, s32 mode)
{
    if (self->modeCount < ARRAY_COUNT(self->modes)) {
        self->modes[self->modeCount++] = mode;
    }
}

// Goes back to the mode before. Returns the one that ended, -1 for none.
s32 PopTargetCameraMode(TargetCameraController* self)
{
    if (self->modeCount <= 0) {
        return -1;
    }
    return self->modes[--self->modeCount];
}

// The mode the camera is in, -1 for none.
s32 GetTargetCameraMode(TargetCameraController* self)
{
    if (self->modeCount <= 0) {
        return -1;
    }
    return self->modes[self->modeCount - 1];
}

// Sets up the target camera: free look, up to 10 times magnified, with no object to frame.
void InitTargetCameraController(TargetCameraController* self, Camera* owner)
{
    SetCameraControllerOwner(self, owner);
    self->modeCount = 0;
    self->maxMagnification = TARGET_CAMERA_MAX_MAGNIFICATION;
    PushTargetCameraMode(self, TARGET_CAMERA_MODE_FREE_LOOK);
    self->frameFraction = 0.5f;
    self->framedRadius = -1.0f;
    self->framedObject = NULL;
}

// Starts looking the way the camera looks now, but level, and not zoomed in.
void ActivateTargetCameraController(TargetCameraController* self, void* arg)
{
    Camera* cam = self->owner;
    ConvertVectorToAngles(&cam->forward, &self->yaw, &self->pitch);
    self->pitch = g_targetCameraStartPitch;
    self->yawSpeed = 0.0f;
    self->pitchSpeed = 0.0f;
    self->zoomFraction = 0.0f;
    self->zoomSpeed = 0.0f;
    self->fieldOfViewRange.hi = cam->fieldOfViewGoal;
    self->fieldOfViewRange.lo = self->fieldOfViewRange.hi / self->maxMagnification;
    Vec4 targetPoint = GetTargetCameraAnchorPoint(self);
    MoveCameraOrbitFocus(cam, &targetPoint);
    self->savedNearDistance = cam->nearDistance;
    SetCameraNearDistance(cam, TARGET_CAMERA_NEAR_DISTANCE);
}

// How far v is on the way from the range's lo to its hi, 0 when the two are equal.
static inline f32 RangeFraction(const ValueRange& range, f32 v)
{
    if (range.lo == range.hi) {
        return 0.0f;
    }
    return (v - range.lo) / (range.hi - range.lo);
}

// The point a fraction t of the way from the range's lo to its hi.
static inline f32 RangeLerp(const ValueRange& range, f32 t)
{
    return Lerp(t, range.lo, range.hi);
}

// Moves the zoom at its speed.
static inline void StepTargetCameraZoom(TargetCameraController* self, f32 dt)
{
    self->zoomFraction = ClampBetween(self->zoomFraction + self->zoomSpeed * dt, 0.0f, 1.0f);
}

// Eases the zoom to another one, and notes the speed it moved at.
static inline void EaseTargetCameraZoom(TargetCameraController* self, f32 zoom, f32 dt)
{
    f32 fraction = ClampBetween(ApproachValueWithRamp(self->zoomFraction, zoom, dt,
                                                      &g_targetCameraFixedZoomRamp.ramp, NULL), 0.0f, 1.0f);
    f32 previous = self->zoomFraction;
    self->zoomFraction = fraction;
    self->zoomSpeed = (fraction - previous) / dt;
}

// Returns the least field of view, up to the camera's own, that holds the object at this size both where it is
// and where it will be in 0.1 seconds.
static inline f32 FindFieldOfViewHolding(TargetCameraController* self, PlacedObject* framed, f32 size)
{
    Vec4 pos;
    Vec4 span;
    Vec4 mid;
    Vec4 toMid;
    Vec4 inView;
    ComputeObjectFrameAhead(framed, NULL, 0.1f, &pos, NULL, NULL, NULL);
    Vu0::V(span) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(framed->worldPos));
    Vu0::V(mid) = Vu0::Add(Vu0::Vec::Of(framed->worldPos), Vu0::MulX(Vu0::Vec::Of(span), Vu0::Vec::Scalar(0.5f)));
    f32 reach = size + Vu0::ToFpuFloat(Vu0::Length(Vu0::Vec::Of(span))) * 0.5f;
    Vu0::V(toMid) = Vu0::Sub(Vu0::Vec::Of(mid), Vu0::Vec::Of(g_camera->position));
    Vu0::V(toMid) = Vu0::RotateTransposed(g_camera->rotationMatrix, Vu0::Vec::Of(toMid));
    inView.x = -toMid.y;
    inView.y = toMid.z;
    inView.z = toMid.x;
    if (inView.z > 0.0001f) {
        f32 across = 2.0f * Arctangent((fabsf(inView.x) + reach) / (inView.z * g_camera->aspectRatio));
        f32 up = 2.0f * Arctangent((fabsf(inView.y) + reach) / inView.z);
        return MinF(self->fieldOfViewRange.hi, MaxF(up, across));
    }
    return self->fieldOfViewRange.hi;
}

// Returns the ramp to move the zoom by: g_targetCameraZoomOutRamp when it must zoom out, else g_targetCameraZoomRamp
// made up to four times faster the further there is to go. The faster ramp is built in *scaled.
static inline RampProfile* ChooseZoomRamp(TargetCameraController* self, f32 zoom, s32 mustZoomOut, RampProfile* scaled)
{
    if (!mustZoomOut) {
        f32 gap = fabsf(zoom - self->zoomFraction);
        ValueRange speedUp = { 1.0f, 4.0f };
        f32 rampScale = RangeLerp(speedUp, gap);
        *scaled = g_targetCameraZoomRamp;
        scaled->maxAccel *= rampScale;
        scaled->ramp.maxSpeed *= rampScale;
        scaled->ramp.endSpeed *= rampScale;
        return scaled;
    }
    return &g_targetCameraZoomOutRamp;
}

// Plays the zoom's sound while the zoom moves: the faster, the louder and higher.
static inline void UpdateTargetCameraZoomSound(TargetCameraController* self)
{
    if (self->zoomSound) {
        if (self->zoomSpeed != 0.0f) {
            if (self->zoomSoundPaused != 0) {
                ResumeIopVoice(self->zoomSound->voice);
                self->zoomSoundPaused = 0;
            }
            SetSoundPitch(self->zoomSound, ClampBetween(fabsf(self->zoomSpeed), -1.0f, 1.0f));
            SetSoundVolume(self->zoomSound, ClampBetween(fabsf(self->zoomSpeed) * 0.5f + 0.5f, 0.0f, 1.0f));
        } else if (self->zoomSoundPaused == 0) {
            PauseIopVoice(self->zoomSound->voice);
            self->zoomSoundPaused = 1;
        }
    }
}

// Turns the view by the sticks, which push it against a drag.
static inline void TurnTargetCamera(TargetCameraController* self, s32 mode, f32 stickX, f32 stickY, f32 dt)
{
    // The sticks are Sly's own while he is not looking through the Binocucom
    if (g_player && g_player == GetActiveControllable() && g_player->subState != PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
        stickY = 0.0f;
        stickX = 0.0f;
    }
    // Zoomed in, the view turns more slowly
    f32 fieldOfView = g_camera->fieldOfView;
    f32 speedCap = fieldOfView * 1.3f;
    f32 scale = (1.0f - fieldOfView) * 0.5f + fieldOfView;
    if (mode == TARGET_CAMERA_MODE_FREE_LOOK) {
        scale = 1.0f;
    }
    // Letting go of the stick, or pushing the other way, stops the turn at once
    f32 yawPush = -stickX * stickX * stickX * (scale * 10.0f);
    if (yawPush * self->yawSpeed <= 0.0f) {
        self->yawSpeed = 0.0f;
    }
    f32 pitchPush = stickY * stickY * stickY * (scale * 10.0f);
    if ((mode == TARGET_CAMERA_MODE_FREE_LOOK && (g_saveData->flags & GAME_FLAG_INVERT_LOOK) == 0)
        || (mode == TARGET_CAMERA_MODE_KEEP_IN_VIEW && (g_saveData->flags & GAME_FLAG_INVERT_TURRET) == 0)) {
        pitchPush = -pitchPush;
    }
    if (pitchPush * self->pitchSpeed <= 0.0f) {
        self->pitchSpeed = 0.0f;
    }
    self->yawSpeed = ApproachValueWithRamp(self->yawSpeed, 0.0f, dt, &g_targetCameraTurnDecayRamp, NULL);
    self->pitchSpeed = ApproachValueWithRamp(self->pitchSpeed, 0.0f, dt, &g_targetCameraTurnDecayRamp, NULL);
    self->yawSpeed = ClampToMagnitude(self->yawSpeed + yawPush * dt, speedCap * 0.9f);
    self->pitchSpeed = ClampToMagnitude(self->pitchSpeed + pitchPush * dt, speedCap * 0.8f);
    self->yaw = WrapAngle(self->yaw + self->yawSpeed * dt);
    self->pitch = ClampBetween(self->pitch + self->pitchSpeed * dt, g_targetCameraPitchMin, g_targetCameraPitchMax);
}

// Reads the left stick as a push of the aim across the screen, up and down swapped by the pause menu's option.
static inline void ReadAimPush(PadRecord* pad, Vec4* push)
{
    push->x = pad->leftStick.x;
    if (g_saveData->flags & GAME_FLAG_INVERT_TURRET) {
        push->y = pad->leftStick.y;
    } else {
        push->y = -pad->leftStick.y;
    }
    push->z = 0.0f;
}

// Turns the view to a direction, as far as the turret's ranges go.
static inline void TurnWithinTurretRange(TargetCameraController* self, Turret* turret, const Vec4& direction)
{
    f32 yaw;
    f32 pitch;
    ConvertVectorToAngles(&direction, &yaw, &pitch);
    f32 yawOffset = ClampToRange(&turret->yawRange, WrapAngle(yaw - turret->baseYaw));
    f32 pitchOffset = ClampToRange(&turret->pitchRange, WrapAngle(pitch - turret->basePitch));
    self->yaw = WrapAngle(turret->baseYaw + yawOffset);
    self->pitch = WrapAngle(turret->basePitch + pitchOffset);
}

// Turns the view's heading to an object and finds the eye's place: behind the anchor point, on the line to the object.
static inline void LookPastAnchorAt(TargetCameraController* self, PlacedObject* object, const Vec4& anchorPoint, Vec4* eye)
{
    Vec4 toObject;
    Vu0::V(toObject) = Vu0::Normalize(Vu0::Sub(Vu0::Vec::Of(object->worldPos), Vu0::Vec::Of(anchorPoint)));
    self->yaw = ArctangentOfRatio(toObject.y, toObject.x);
    Vu0::Vec back = Vu0::Vec::Scalar(-Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(g_binocucomEyeOffset))));
    Vu0::V(*eye) = Vu0::Add(Vu0::Vec::Of(anchorPoint), Vu0::MulX(Vu0::Vec::Of(toObject), back));
}

// Returns the portrait window of whoever speaks, or null while nobody does.
static inline PortraitWindow* FindSpeakingPortrait()
{
    if (g_leftPortrait.speaking == PORTRAIT_SPEAKING) {
        return &g_leftPortrait;
    }
    if (g_rightPortrait.speaking == PORTRAIT_SPEAKING) {
        return &g_rightPortrait;
    }
    return NULL;
}

// Per-frame update of the target camera: zooms, then turns the view, each as its mode says.
void UpdateTargetCameraController(TargetCameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
    Vec4 target = GetTargetCameraAnchorPoint(self);
    Vec4 eye;
    Camera* cam = self->owner;
    f32 screenOffsetY = g_targetCameraScreenOffsetY;
    // How the camera follows its orbit: the springs go from the default ones to the mode's as blend goes to 1
    s32 orbitFlags;
    f32 blend;
    f32 orbitStiffness;
    f32 orbitDamping;

    if (dt == 0.0f) {
        return;
    }
    s32 mode = GetTargetCameraMode(self);
    switch (mode) {
    case TARGET_CAMERA_MODE_FREE_LOOK:
        self->zoomSpeed = g_targetCameraZoomStickCurve.Eval(self->zoomFraction) * pad->rightStick.y * fabsf(pad->rightStick.y);
        StepTargetCameraZoom(self, dt);
        break;
    // Ease toward the zoom that frames the object, or let the zoom come to rest once it is close enough
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW:
    case TARGET_CAMERA_MODE_AIM: {
        PlacedObject* framed = self->framedObject;
        s32 mustZoomOut = 0; // the object would leave the view at this zoom
        f32 zoom;
        if (framed) {
            f32 size = (self->framedRadius > 0.0f) ? self->framedRadius : framed->boundRadius;
            f32 dist = Vu0::Distance(g_camera->position, framed->worldPos);
            // The field of view that shows the object at the wanted size, and the least one that also holds
            // where it will be in 0.1 seconds
            f32 wanted = 2.0f * Arctangent(size / (self->frameFraction * dist));
            wanted = MaxF(self->fieldOfViewRange.lo, wanted);
            f32 least = FindFieldOfViewHolding(self, framed, size);
            zoom = ClampBetween(1.0f - RangeFraction(self->fieldOfViewRange, MaxF(wanted, least)), 0.0f, 1.0f);
            if (wanted < least && zoom < self->zoomFraction) {
                mustZoomOut = 1;
            }
        } else {
            zoom = 0.0f;
        }
        // A turret that has a target in its sight never zooms out
        if ((g_binocucomScreen.reticlePalette != RETICLE_PALETTE_YELLOW
             && (mustZoomOut || (zoom < self->zoomFraction
                                 && (self->zoomSpeed < 0.0f || self->zoomFraction - zoom > ZOOM_OUT_THRESHOLD))))
            || (self->zoomFraction < zoom && (self->zoomSpeed > 0.0f || zoom - self->zoomFraction > ZOOM_IN_THRESHOLD))) {
            RampProfile scaled;
            RampProfile* ramp = ChooseZoomRamp(self, zoom, mustZoomOut, &scaled);
            self->zoomFraction = ApproachValueLimitingAcceleration(self->zoomFraction, self->zoomSpeed, zoom, dt, ramp,
                                                               &self->zoomSpeed);
        } else {
            self->zoomSpeed = ApproachValueWithRamp(self->zoomSpeed, 0.0f, dt, &g_targetCameraZoomDecayRamp.ramp, NULL);
            StepTargetCameraZoom(self, dt);
        }
        break;
    }
    case TARGET_CAMERA_MODE_LOOK_AT:
        EaseTargetCameraZoom(self, g_binocucomScreen.targetZoom, dt);
        break;
    case TARGET_CAMERA_MODE_CLOSE_UP:
        break;
    }
    UpdateTargetCameraZoomSound(self);

    f32 zoomedFieldOfView = RangeLerp(self->fieldOfViewRange, 1.0f - self->zoomFraction);
    if (AreFloatsNearlyEqual(cam->fieldOfView, zoomedFieldOfView, FIELD_OF_VIEW_EPSILON) == 0) {
        SnapCameraFieldOfView(cam, zoomedFieldOfView);
    }

    switch (mode) {
    case TARGET_CAMERA_MODE_FREE_LOOK:
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW:
        TurnTargetCamera(self, mode, ClampToMagnitude(pad->leftStick.x + pad->rightStick.x, 1.0f),
                         ClampToMagnitude(pad->leftStick.y, 1.0f), dt);
        eye = GetTargetCameraEyePoint(self);
        blend = ClampBetween((g_gameClock.time - cam->controllerSwitchTime) * 2.0f, 0.0f, 1.0f);
        if (g_player && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            orbitFlags = 0;
            orbitDamping = 0.0f;
            orbitStiffness = 0.0f;
        } else {
            orbitDamping = STICK_ORBIT_DAMPING;
            orbitStiffness = STICK_ORBIT_STIFFNESS;
            orbitFlags = CAMERA_ORBIT_EASED;
        }
        break;
    // Aim at the framed object, or at the point ahead moved across the screen by the left stick
    case TARGET_CAMERA_MODE_AIM: {
        screenOffsetY = 0.0f;
        Vec4 anchorPoint;
        anchorPoint = GetTargetCameraAnchorPoint(self);
        Turret* turret = (Turret*)GetActiveControllable();
        Mat3 basis;
        Vec4 aim;
        if (turret->looksAtFramedObject != 0) {
            Vu0::V(aim) = Vu0::Sub(Vu0::Vec::Of(self->framedObject->worldPos), Vu0::Vec::Of(anchorPoint));
        } else {
            Vec4 screen;
            Vec4 moved;
            Vec4 ahead;
            Vec4 world;
            Vec4 push;
            Vu0::Q(ahead) = Vu0::Add(Vu0::Q(anchorPoint),
                                     Vu0::RotateVecRows(cam->rotationMatrix,
                                                        Vu0::MulX(Vu0::Q(g_unitXVector), Vu0::Scalar(100.0f))));
            ProjectPointToCamera(g_camera, &ahead, &screen);
            ReadAimPush(pad, &push);
            Vu0::V(moved) = Vu0::MulAddX(Vu0::Vec::Of(screen), Vu0::Vec::Of(push),
                                         Vu0::Vec::Scalar(g_targetCameraAimStickSpeed * dt));
            UnprojectCameraPoint(g_camera, &moved, &world);
            Vu0::V(aim) = Vu0::Sub(Vu0::Vec::Of(world), Vu0::Vec::Of(anchorPoint));
        }
        BuildBasisFromX(&aim, &basis);
        TurnWithinTurretRange(self, turret, basis.r[0]);
        eye = GetTargetCameraEyePoint(self);
        orbitFlags = CAMERA_ORBIT_EASED;
        orbitStiffness = ORBIT_STIFFNESS;
        orbitDamping = ORBIT_DAMPING;
        blend = 0.0f;
        break;
    }
    // Look past the anchor at whatever the conversation is about
    case TARGET_CAMERA_MODE_LOOK_AT: {
        PlacedObject* subject = g_binocucomScreen.subject;
        if (subject) {
            LookPastAnchorAt(self, subject, target, &eye);
        } else {
            eye = GetTargetCameraEyePoint(self);
        }
        blend = 0.5f;
        orbitDamping = ORBIT_DAMPING;
        orbitStiffness = ORBIT_STIFFNESS;
        orbitFlags = CAMERA_ORBIT_EASED;
        break;
    }
    // Stand before whoever speaks, or before the subject of the line, facing it from its front or from the
    // anchor, so that it is at the speaker's place on the screen
    case TARGET_CAMERA_MODE_CLOSE_UP: {
        PortraitWindow* portrait = FindSpeakingPortrait();
        PlacedObject* subject = g_binocucomScreen.subject;
        if (!subject && portrait) {
            subject = portrait->speakerBody;
        }
        if (!portrait || !portrait->speaker || !subject) {
            return;
        }
        Vec4 pos = subject->worldPos;
        f32 screenY = portrait->speaker->closeUpScreenY * 2.0f - 1.0f;
        f32 screenX = portrait->speaker->closeUpScreenX * 2.0f - 1.0f;
        f32 reach = portrait->speaker->portraitDistance * (2.0f / 9.0f);
        Vec4 direction;
        if (self->anchorObject) {
            ConvertPositionToWorld(self->anchorObject, &target);
            Vu0::V(direction) = Vu0::Normalize(Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(pos)));
        } else {
            Vu0::Vec forward = Vu0::Vec::Of(subject->worldRot.r[0]);
            Vu0::Vec aside = Vu0::Vec::Scalar(screenX);
            Vu0::V(direction) = Vu0::Normalize(Vu0::MulAddX(forward, Vu0::Vec::Of(subject->worldRot.r[1]), aside));
        }
        Vu0::V(target) = Vu0::Add(Vu0::Add(Vu0::Vec::Of(pos), Vu0::MulX(Vu0::Vec::Of(direction),
                                                                        Vu0::Vec::Scalar(reach * 2.0f))),
                                  Vu0::Vec::Of(portrait->speaker->closeUpOffset));
        f32 heading;
        f32 tilt;
        f32 length;
        ConvertOffsetToSpherical(&target, &pos, &heading, &tilt, &length);
        f32 fieldOfView = cam->fieldOfView;
        f32 yaw = heading + PI + screenX * fieldOfView * cam->aspectRatio * 0.5f;
        f32 pitch = -tilt - screenY * fieldOfView * 0.5f;
        Vec4 offset;
        ComputeDirectionFromAngles(&offset, heading, tilt, length);
        Vu0::V(cam->position) = Vu0::Add(Vu0::Vec::Of(pos), Vu0::Vec::Of(offset));
        Mat3 yawMatrix;
        Mat3 pitchMatrix;
        Mat3 rollMatrix;
        BuildAxisAngleMatrix(&g_unitZVector, yaw, &yawMatrix);
        BuildAxisAngleMatrix(&g_unitYVector, -pitch, &pitchMatrix);
        BuildAxisAngleMatrix(&g_unitXVector, portrait->speaker->closeUpRoll, &rollMatrix);
        cam->rotationMatrix = MulRotation(MulRotation(yawMatrix, pitchMatrix), rollMatrix);
        UpdateCameraMatrices(cam);
        cam->orbitFocus = pos;
        return;
    }
    }
    UpdateOrbitCameraPlacement(cam, orbitFlags, &eye, &target, 0, Lerp(blend, ORBIT_STIFFNESS, orbitStiffness),
                               Lerp(blend, ORBIT_DAMPING, orbitDamping), Lerp(blend, 1.0f, 0.25f), 0.0f, screenOffsetY, dt);
}

// Stops looking, and restores the camera's own field of view, and its near distance unless something else has
// changed it since.
void DeactivateTargetCameraController(TargetCameraController* self, void* arg)
{
    Vec4 target = GetTargetCameraAnchorPoint(self);
    Vec4 eye = GetTargetCameraEyePoint(self);
    Camera* cam = self->owner;
    EndPlayingSound(self->zoomSound, 0);
    EndPlayingSound(self->ambientSound, CAMERA_SOUND_AMBIENT_FADE);
    PlaceCameraLookingAt(cam, &eye, &target);
    if (AreFloatsNearlyEqual(cam->fieldOfView, self->fieldOfViewRange.hi, FIELD_OF_VIEW_EPSILON) == 0) {
        SnapCameraFieldOfView(cam, self->fieldOfViewRange.hi);
    }
    self->anchorObject = NULL;
    if (cam->nearDistance == TARGET_CAMERA_NEAR_DISTANCE) {
        SetCameraNearDistance(cam, self->savedNearDistance);
    }
}

// Sets up the mounted camera, looking straight ahead.
void InitMountedCameraController(MountedCameraController* self, Camera* owner)
{
    SetCameraControllerOwner(self, owner);
    CopyMat3(&self->frame, &g_identityMatrix);
}

// Starts from the place the target had last frame.
void ActivateMountedCameraController(MountedCameraController* self, void* arg)
{
    Camera* cam = self->owner;
    MoveCameraOrbitFocus(cam, &cam->controllers[0].target->previousPos);
}

// Per-frame update of the mounted camera. Its springs stiffen in the first second, to ease it into place.
void UpdateMountedCameraController(MountedCameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
    Camera* cam = self->owner;
    PlacedObject* mount = cam->controllers[0].target;
    Mat3 basis;
    Vec4 offset;
    Vec4 lookPoint;
    Vec4 eye;
    MulRotationInto(&basis, mount->worldRot, self->frame);
    Vu0::V(lookPoint) = Vu0::MulAddX(Vu0::Vec::Of(mount->worldPos), Vu0::Vec::Of(basis.r[0]), Vu0::Vec::Scalar(10.0f));
    Vu0::V(offset) = Vu0::Rotate(mount->worldRot, Vu0::Vec::Of(self->mountOffset));
    Vu0::V(eye) = Vu0::Add(Vu0::Vec::Of(mount->worldPos), Vu0::Vec::Of(offset));
    Vu0::V(lookPoint) = Vu0::Add(Vu0::Vec::Of(lookPoint), Vu0::Vec::Of(offset));
    f32 blend = ClampBetween(g_gameClock.time - cam->controllerSwitchTime, 0.0f, 1.0f);
    f32 rest = 1.0f - blend;
    UpdateOrbitCameraPlacement(cam, CAMERA_ORBIT_EASED, &eye, &lookPoint, 0,
                               blend * MOUNTED_ORBIT_STIFFNESS + rest * ORBIT_STIFFNESS,
                               blend * MOUNTED_ORBIT_DAMPING + rest * ORBIT_DAMPING, blend * 0.25f + rest, 0.0f, 0.0f, dt);
}

// Takes the view of the shot that pushed it.
void ActivateShotCameraController(ShotCameraController* self, CameraShot* shot)
{
    self->shot = shot;
}

// Drops the shot.
void DeactivateShotCameraController(ShotCameraController* self, void* arg)
{
    self->shot = NULL;
}

// Per-frame update of the shot camera: it stands where the shot does and looks the way from the shot's anchor to its
// object or point, or without one along the shot's own direction.
void UpdateShotCameraController(ShotCameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
    Vec4 lookFrom;
    Mat3 basis;
    Vec4 lookVector;
    Vec4 lookDirection;
    CameraShot* shot = self->shot;
    Camera* cam = self->owner;
    TransformPointBetweenFrames(shot, NULL, &shot->anchor, &lookFrom);
    if (shot->lookObject) {
        Vu0::Q(lookVector) = Vu0::Sub(Vu0::Q(shot->lookObject->worldPos), Vu0::Q(lookFrom));
        BuildBasisFromX(&lookVector, &basis);
    } else if (shot->lookPoint) {
        ConvertPositionToWorld(shot->lookPoint, &lookVector);
        Vu0::Q(lookDirection) = Vu0::Sub(Vu0::Q(lookVector), Vu0::Q(lookFrom));
        BuildBasisFromX(&lookDirection, &basis);
    } else {
        BuildBasisFromXAndZHint(&shot->forwardHint, &shot->upHint, &basis);
        basis = MulRotation(shot->worldRot, basis);
    }
    SetCameraPlacement(cam, &shot->worldPos, &basis);
}
