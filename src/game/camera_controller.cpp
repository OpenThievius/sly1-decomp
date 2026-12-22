// SPDX-License-Identifier: CC0-1.0
// The camera's controllers but the follow camera (camera_zone.cpp): idle, target, mounted and shot.
#include "common.h"
#include "placed_object.h"
#include "game_clock.h"
#include "player_state.h"
#include "controllable.h"
#include "camera.h"
#include "game_progress.h"
#include "screen_element.h"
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
#include "functions/climbable.h"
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
#include "functions/screen_element_set.h"
#include "playing_sound.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"

// The loops heard through the Binocucom.
#define CAMERA_SOUND_ZOOM 0x71
#define CAMERA_SOUND_AMBIENT 0x70
#define CAMERA_SOUND_FAR_RANGE 3000.0f
#define CAMERA_SOUND_NEAR_RANGE 300.0f
#define CAMERA_SOUND_AMBIENT_FADE 500

// The camera's near distance while the target camera runs: it stands closer than the others.
#define TARGET_CAMERA_NEAR_DISTANCE 49.0f
// Fields of view this close are the same.
#define FIELD_OF_VIEW_EPSILON 0.0001f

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

// Sets a value nothing reads.
void SetIdleCameraControllerValue(IdleCameraController* self, s32 value)
{
    self->unusedValue = value;
}

// Leaves the camera where it is.
void UpdateIdleCameraController(CameraController* self, CameraTargetPose* targetPose, PadRecord* pad, f32 dt)
{
}

// The point the target camera looks from: the anchor object, else the head of the active controllable,
// else the camera's own place.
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
    Vu0::Q(r) = Vu0::Add(Vu0::Q(target), Vu0::Rotate(m, Vu0::Q(*offset)));
    return r;
}

// Starts the loops heard through the Binocucom; the zoom's stays paused until the zoom moves.
void StartTargetCameraSounds(TargetCameraController* self)
{
    StartSoundEffect(CAMERA_SOUND_ZOOM, &self->zoomSound, NULL, NULL, CAMERA_SOUND_FAR_RANGE, CAMERA_SOUND_NEAR_RANGE, 1.0f,
                     0.0f, 0.0f, NULL, NULL);
    if (self->zoomSound) {
        PauseIopVoice(self->zoomSound->voice);
    }
    StartSoundEffect(CAMERA_SOUND_AMBIENT, &self->ambientSound, NULL, NULL, CAMERA_SOUND_FAR_RANGE, CAMERA_SOUND_NEAR_RANGE,
                     1.0f, 0.0f, 0.0f, NULL, NULL);
    self->zoomSoundPaused = 1;
}

// Puts the camera in a mode (TargetCameraMode) until PopTargetCameraMode, unless too many are waiting.
void PushTargetCameraMode(TargetCameraController* self, s32 mode)
{
    if ((u32)self->modeCount < TARGET_CAMERA_MODE_CAPACITY) {
        self->modes[self->modeCount++] = mode;
    }
}

// Goes back to the mode before and gives the one that ended, -1 for none.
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
    self->maxMagnification = 10.0f;
    PushTargetCameraMode(self, TARGET_CAMERA_MODE_FREE_LOOK);
    self->frameFraction = 0.5f;
    self->framedRadius = -1.0f;
    self->framedObject = NULL;
}

// Starts looking the way the camera looks now, but level, and not zoomed in.
void ActivateTargetCameraController(TargetCameraController* self, void* arg)
{
    Camera* cam = self->owner;
    VectorToAngles(&cam->forward, &self->yaw, &self->pitch);
    self->pitch = g_targetCameraStartPitch;
    self->yawSpeed = 0.0f;
    self->pitchSpeed = 0.0f;
    self->zoomFraction = 0.0f;
    self->zoomSpeed = 0.0f;
    self->fieldOfViewMax = cam->fieldOfViewGoal;
    self->fieldOfViewMin = self->fieldOfViewMax / self->maxMagnification;
    Vec4 targetPoint = GetTargetCameraAnchorPoint(self);
    MoveCameraOrbitFocus(cam, &targetPoint);
    self->savedNearDistance = cam->nearDistance;
    SetCameraNearDistance(cam, TARGET_CAMERA_NEAR_DISTANCE);
}

// How far v is on the way from r[0] to r[1], 0 when the two are equal.
static inline f32 RangeFraction(const f32* r, f32 v)
{
    if (r[0] == r[1]) {
        return 0.0f;
    }
    return (v - r[0]) / (r[1] - r[0]);
}

// The point a fraction t of the way from r[0] to r[1].
static inline f32 RangeLerp(const f32* r, f32 t)
{
    return (1.0f - t) * r[0] + t * r[1];
}

// v at unit length.
static inline Vu0::Vec Normalized(Vu0::Vec v)
{
    return Vu0::DivX(v, Vu0::Length(v));
}

// f as a vector to scale others by.
static inline Vu0::Vec ScalarHere(f32 f)
{
    Vec4 t;
    Vu0::Set(t, Vu0::FromFloat(f));
    return Vu0::Vec::Of(t);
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
    case TARGET_CAMERA_MODE_FREE_LOOK: {
        self->zoomSpeed = g_targetCameraZoomStickCurve.Eval(self->zoomFraction) * pad->secondStickY * fabsf(pad->secondStickY);
        self->zoomFraction = ClampBetween(self->zoomFraction + self->zoomSpeed * dt, 0.0f, 1.0f);
        break;
    }
    // Ease toward the zoom that frames the object, or let the zoom come to rest once it is close enough
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW:
    case TARGET_CAMERA_MODE_AIM: {
        PlacedObject* kept = self->framedObject;
        s32 mustZoomOut = 0; // the object would leave the view at this zoom
        f32 zoom;
        if (kept) {
            Vec4 pos;
            Vec4 span;
            Vec4 mid;
            Vec4 toMid;
            Vec4 inView;
            f32 size = (self->framedRadius > 0.0f) ? self->framedRadius : kept->boundRadius;
            f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(g_camera->position), Vu0::Vec::Of(kept->worldPos))));
            // The field of view that shows the object at the wanted size, and the least one that also holds
            // where it will be in 0.1 seconds
            f32 fov = 2.0f * Arctangent(size / (self->frameFraction * dist));
            fov = MaxF(self->fieldOfViewMin, fov);
            ComputeObjectFrameAtTime(kept, NULL, 0.1f, &pos, NULL, NULL, NULL);
            Vu0::Q(span) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(kept->worldPos)).q;
            Camera* gc = g_camera;
            Vu0::Q(mid) = Vu0::Add(Vu0::Vec::Of(kept->worldPos), Vu0::MulX(Vu0::Vec::Of(span), Vu0::Vec::Scalar(0.5f))).q;
            f32 reach = size + Vu0::ToFpuFloat(Vu0::Length(Vu0::Vec::Of(span))) * 0.5f;
            Vu0::Q(toMid) = Vu0::Sub(Vu0::Vec::Of(mid), Vu0::Vec::Of(gc->position)).q;
            Vu0::Q(toMid) = Vu0::RotateTransposed(gc->rotationMatrix, Vu0::Vec::Of(toMid)).q;
            inView.x = -toMid.y;
            inView.y = toMid.z;
            inView.z = toMid.x;
            f32 fit;
            if (inView.z > 0.0001f) {
                f32 across = 2.0f * Arctangent((fabsf(inView.x) + reach) / (inView.z * gc->aspectRatio));
                f32 up = 2.0f * Arctangent((fabsf(inView.y) + reach) / inView.z);
                fit = MinF(self->fieldOfViewMax, MaxF(up, across));
            } else {
                fit = self->fieldOfViewMax;
            }
            zoom = ClampBetween(1.0f - RangeFraction(&self->fieldOfViewMin, MaxF(fov, fit)), 0.0f, 1.0f);
            if (fov < fit && zoom < self->zoomFraction) {
                mustZoomOut = 1;
            }
        } else {
            zoom = 0.0f;
        }
        // A turret that has a target in its sight never zooms out
        if ((g_binocucomScreen.reticlePalette != RETICLE_PALETTE_YELLOW
             && (mustZoomOut || (zoom < self->zoomFraction && (self->zoomSpeed < 0.0f || self->zoomFraction - zoom > 0.025f))))
            || (self->zoomFraction < zoom && (self->zoomSpeed > 0.0f || zoom - self->zoomFraction > 0.035f))) {
            RampProfile* profile;
            RampProfile scaled;
            if (!mustZoomOut) {
                // Up to four times faster, the further it has to go
                f32 gap = fabsf(zoom - self->zoomFraction);
                f32 speedUp[2] = { 1.0f, 4.0f };
                f32 rampScale = RangeLerp(speedUp, gap);
                scaled = g_targetCameraZoomRamp;
                scaled.maxAccel *= rampScale;
                scaled.ramp.maxSpeed *= rampScale;
                scaled.ramp.endSpeed *= rampScale;
                profile = &scaled;
            } else {
                profile = &g_targetCameraZoomOutRamp;
            }
            self->zoomFraction = ApproachValueClampingVelocity(self->zoomFraction, self->zoomSpeed, zoom, dt, profile,
                                                               &self->zoomSpeed);
        } else {
            self->zoomSpeed = ApproachValueWithRamp(self->zoomSpeed, 0.0f, dt, &g_targetCameraZoomDecayRamp.ramp, NULL);
            self->zoomFraction = ClampBetween(self->zoomFraction + self->zoomSpeed * dt, 0.0f, 1.0f);
        }
        break;
    }
    case TARGET_CAMERA_MODE_LOOK_AT: {
        f32 fraction = ClampBetween(ApproachValueWithRamp(self->zoomFraction, g_binocucomScreen.targetZoom, dt,
                                                          &g_targetCameraFixedZoomRamp.ramp, NULL), 0.0f, 1.0f);
        f32 previous = self->zoomFraction;
        self->zoomFraction = fraction;
        self->zoomSpeed = (fraction - previous) / dt;
        break;
    }
    case TARGET_CAMERA_MODE_CLOSE_UP:
        break;
    }

    // The faster the zoom, the louder and higher its sound
    PlayingSound* sound = self->zoomSound;
    if (sound) {
        if (self->zoomSpeed != 0.0f) {
            if (self->zoomSoundPaused != 0) {
                ResumeIopVoice(sound->voice);
                self->zoomSoundPaused = 0;
            }
            SetSoundPitch(self->zoomSound, ClampBetween(fabsf(self->zoomSpeed), -1.0f, 1.0f));
            SetSoundVolume(self->zoomSound, ClampBetween(fabsf(self->zoomSpeed) * 0.5f + 0.5f, 0.0f, 1.0f));
        } else if (self->zoomSoundPaused == 0) {
            PauseIopVoice(sound->voice);
            self->zoomSoundPaused = 1;
        }
    }

    f32 zoom = RangeLerp(&self->fieldOfViewMin, 1.0f - self->zoomFraction);
    if (AreFloatsNearlyEqual(cam->fieldOfView, zoom, FIELD_OF_VIEW_EPSILON) == 0) {
        SnapCameraFieldOfView(cam, zoom);
    }

    switch (mode) {
    case TARGET_CAMERA_MODE_FREE_LOOK:
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW: {
        f32 stickX = ClampToMagnitude(pad->stickX + pad->secondStickX, 1.0f);
        f32 stickY = ClampToMagnitude(pad->stickY, 1.0f);
        // The sticks are Sly's own while he is not looking through the Binocucom
        if (g_player && g_player == GetActiveControllable() && g_player->subState != PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            stickY = 0.0f;
            stickX = 0.0f;
        }
        // Zoomed in, the view turns more slowly
        f32 viewZoom = g_camera->fieldOfView;
        f32 speedCap = viewZoom * 1.3f;
        f32 scale = (1.0f - viewZoom) * 0.5f + viewZoom;
        if (mode == TARGET_CAMERA_MODE_FREE_LOOK) {
            scale = 1.0f;
        }
        // Pushing the other way stops the turn first
        f32 yawPush = -stickX * stickX * stickX * (scale * 10.0f);
        if (yawPush * self->yawSpeed <= 0.0f) {
            self->yawSpeed = 0.0f;
        }
        f32 pitchPush = stickY * stickY * stickY * (scale * 10.0f);
        if ((mode == TARGET_CAMERA_MODE_FREE_LOOK && (g_saveData->optionFlags & GAME_OPTION_INVERT_LOOK) == 0)
            || (mode == TARGET_CAMERA_MODE_KEEP_IN_VIEW && (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) == 0)) {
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
        eye = GetTargetCameraEyePoint(self);
        f32 sinceSwitch = (g_gameClock.time - cam->controllerSwitchTime) * 2.0f;
        blend = ClampBetween(sinceSwitch, 0.0f, 1.0f);
        if (g_player && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            orbitFlags = 0;
            orbitDamping = 0.0f;
            orbitStiffness = 0.0f;
        } else {
            orbitDamping = -50.0f;
            orbitStiffness = 400.0f;
            orbitFlags = CAMERA_ORBIT_EASED;
        }
        break;
    }
    // Aim at the framed object, or at the point ahead moved across the screen by the left stick
    case TARGET_CAMERA_MODE_AIM: {
        screenOffsetY = 0.0f;
        Vec4 pt;
        pt = GetTargetCameraAnchorPoint(self);
        Turret* turret = (Turret*)GetActiveControllable();
        Mat3 basis;
        Vec4 dir;
        if (turret->looksAtFramedObject != 0) {
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(self->framedObject->worldPos), Vu0::Vec::Of(pt)).q;
        } else {
            Vec4 screen;
            Vec4 moved;
            Vec4 ahead;
            Vec4 world;
            Vec4 push;
            const u128* rows = (const u128*)&cam->forward;
            Vu0::Vec row0, row1, row2;
            row0.q = rows[0];
            row1.q = rows[1];
            row2.q = rows[2];
            Vu0::Q(ahead) = Vu0::Add(
                Vu0::Vec::Of(pt),
                Vu0::RotateRowsKeepW(row0, row1, row2, Vu0::MulX(Vu0::Vec::Of(g_unitXVector), Vu0::Vec::Scalar(100.0f)))).q;
            ProjectPointToCamera(g_camera, &ahead, &screen);
            push.x = pad->stickX;
            if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
                push.y = pad->stickY;
            } else {
                push.y = -pad->stickY;
            }
            push.z = 0.0f;
            Vu0::Q(moved) = Vu0::MulAddX(Vu0::Vec::Of(screen), Vu0::Vec::Of(push),
                                         Vu0::Vec::Scalar(g_targetCameraAimStickSpeed * dt)).q;
            UnprojectCameraPoint(g_camera, &moved.x, &world);
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(world), Vu0::Vec::Of(pt)).q;
        }
        BuildBasisFromX(&dir, &basis);
        f32 yaw;
        f32 pitch;
        VectorToAngles(&basis.r[0], &yaw, &pitch);
        orbitFlags = CAMERA_ORBIT_EASED;
        orbitStiffness = 20.0f;
        orbitDamping = -7.0f;
        blend = 0.0f;
        f32 yawOffset = ClampToRange(&turret->yawRange, WrapAngle(yaw - turret->baseYaw));
        f32 pitchOffset = ClampToRange(&turret->pitchRange, WrapAngle(pitch - turret->basePitch));
        self->yaw = WrapAngle(turret->baseYaw + yawOffset);
        self->pitch = WrapAngle(turret->basePitch + pitchOffset);
        eye = GetTargetCameraEyePoint(self);
        break;
    }
    // Look past the anchor at whatever the conversation is about
    case TARGET_CAMERA_MODE_LOOK_AT: {
        PlacedObject* obj = g_binocucomScreen.subject;
        if (obj) {
            Vec4 toObject;
            Vu0::Q(toObject) = Normalized(Vu0::Sub(Vu0::Vec::Of(obj->worldPos), Vu0::Vec::Of(target))).q;
            self->yaw = ArctangentOfRatio(toObject.y, toObject.x);
            Vu0::Q(eye) = Vu0::Add(
                Vu0::Vec::Of(target),
                Vu0::MulX(Vu0::Vec::Of(toObject),
                          Vu0::Vec::Scalar(-Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(g_binocucomEyeOffset)))))).q;
        } else {
            eye = GetTargetCameraEyePoint(self);
        }
        blend = 0.5f;
        orbitDamping = -7.0f;
        orbitStiffness = 20.0f;
        orbitFlags = CAMERA_ORBIT_EASED;
        break;
    }
    // Stand before whoever speaks, or before the subject of the line, facing it from its front or from the
    // anchor, so that it is at the speaker's place on the screen
    case TARGET_CAMERA_MODE_CLOSE_UP: {
        PortraitWindow* portrait;
        if (g_leftPortrait.speaking == PORTRAIT_SPEAKING) {
            portrait = &g_leftPortrait;
        } else if (g_rightPortrait.speaking == PORTRAIT_SPEAKING) {
            portrait = &g_rightPortrait;
        } else {
            portrait = NULL;
        }
        PlacedObject* obj = g_binocucomScreen.subject;
        if (!obj && portrait) {
            obj = portrait->speakerBody;
        }
        if (!portrait || !portrait->speaker || !obj) {
            return;
        }
        Vec4 pos = obj->worldPos;
        f32 screenY = portrait->speaker->closeUpScreenY * 2.0f - 1.0f;
        f32 screenX = portrait->speaker->closeUpScreenX * 2.0f - 1.0f;
        f32 reach = portrait->speaker->portraitDistance * (2.0f / 9.0f);
        Vec4 dir;
        if (self->anchorObject) {
            ConvertPositionToWorld(self->anchorObject, &target);
            Vu0::Q(dir) = Normalized(Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(pos))).q;
        } else {
            Vu0::Vec fwd = Vu0::Vec::Of(obj->worldRot.r[0]);
            Vu0::Vec k = Vu0::Vec::Scalar(screenX);
            Vu0::Q(dir) = Normalized(Vu0::MulAddX(fwd, Vu0::Vec::Of(obj->worldRot.r[1]), k)).q;
        }
        CaptionSpeaker* speaker = portrait->speaker;
        Vu0::Q(target) = Vu0::Add(Vu0::Add(Vu0::Vec::Of(pos), Vu0::MulX(Vu0::Vec::Of(dir), ScalarHere(reach * 2.0f))),
                                  Vu0::Vec::Of(speaker->closeUpOffset)).q;
        f32 heading;
        f32 tilt;
        f32 length;
        ConvertOffsetToSpherical(&target, &pos, &heading, &tilt, &length);
        f32 viewZoom = cam->fieldOfView;
        f32 yawAngle = heading + PI + screenX * viewZoom * cam->aspectRatio * 0.5f;
        f32 pitchAngle = -tilt - screenY * viewZoom * 0.5f;
        Vec4 off;
        ComputeDirectionFromAngles((Vec3*)&off, heading, tilt, length);
        Vu0::Q(cam->position) = Vu0::Add(Vu0::Vec::Of(pos), Vu0::Vec::Of(off)).q;
        Mat3 yawMatrix;
        Mat3 pitchMatrix;
        Mat3 rollMatrix;
        BuildAxisAngleMatrix(&g_unitZVector, yawAngle, &yawMatrix);
        BuildAxisAngleMatrix(&g_unitYVector, -pitchAngle, &pitchMatrix);
        BuildAxisAngleMatrix(&g_unitXVector, portrait->speaker->closeUpRoll, &rollMatrix);
        cam->rotationMatrix = MulRotation(MulRotation(yawMatrix, pitchMatrix), rollMatrix);
        UpdateCameraMatrices(cam);
        cam->orbitFocus = pos;
        return;
    }
    }
    UpdateOrbitCameraPlacement(cam, orbitFlags, &eye, &target, 0, Lerp(blend, 20.0f, orbitStiffness),
                               Lerp(blend, -7.0f, orbitDamping),
                  Lerp(blend, 1.0f, 0.25f), 0.0f, screenOffsetY, dt);
}

// Stops looking and gives the camera its own field of view back, and its near distance unless something else
// has changed it since.
void DeactivateTargetCameraController(TargetCameraController* self, void* arg)
{
    Vec4 target = GetTargetCameraAnchorPoint(self);
    Vec4 eye = GetTargetCameraEyePoint(self);
    Camera* cam = self->owner;
    EndPlayingSound(self->zoomSound, 0);
    EndPlayingSound(self->ambientSound, CAMERA_SOUND_AMBIENT_FADE);
    PlaceCameraLookingAt(cam, &eye, &target);
    if (AreFloatsNearlyEqual(cam->fieldOfView, self->fieldOfViewMax, FIELD_OF_VIEW_EPSILON) == 0) {
        SnapCameraFieldOfView(cam, self->fieldOfViewMax);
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
    Mat3& frame = self->frame;
    frame = g_identityMatrix;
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
    Vu0::Q(lookPoint) = Vu0::MulAddX(Vu0::Vec::Of(mount->worldPos), Vu0::Vec::Of(basis.r[0]), Vu0::Vec::Scalar(10.0f)).q;
    Vu0::Q(offset) = Vu0::Rotate(mount->worldRot, Vu0::Q(self->mountOffset));
    Vu0::Q(eye) = Vu0::Add(Vu0::Q(mount->worldPos), Vu0::Q(offset));
    Vu0::Q(lookPoint) = Vu0::Add(Vu0::Q(lookPoint), Vu0::Q(offset));
    f32 blend = ClampBetween(g_gameClock.time - cam->controllerSwitchTime, 0.0f, 1.0f);
    f32 rest = 1.0f - blend;
    UpdateOrbitCameraPlacement(cam, CAMERA_ORBIT_EASED, &eye, &lookPoint, 0, blend * 100.0f + rest * 20.0f,
                               blend * -15.0f + rest * -7.0f, blend * 0.25f + rest, 0.0f, 0.0f, dt);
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

// Per-frame update of the shot camera: it stands where the shot does and looks at the shot's object or point,
// or without one the way the shot is turned.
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
