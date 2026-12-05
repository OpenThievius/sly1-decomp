// SPDX-License-Identifier: CC0-1.0
#include "math_constants.h"
#include "pal_screen_element.h"
// Per-frame update of the target camera controller (UpdateTargetCameraController in
// camera_controller.cpp). PAL: the two arcs' fields are 0x310 later (their screen element is
// longer), fade at 0x570, the target at 0x580 and the special object at 0x588 (US 0x260, 0x270,
// 0x278).

void UpdateTargetCameraController(TargetCameraController* self, CameraPlacement* placement, PadRecord* pad, f32 dt)
{
    Quad16 target = GetCameraControllerTargetPoint(self);
    Quad16 eye;
    Camera* cam = self->owner;
    f32 ease = g_cameraPlacementEase;
    s32 mode;
    // What UpdateOrbitCameraPlacement gets: its flag, and the blend from the default spring
    // settings toward the mode's distance and height.
    s32 orbitFlag;
    f32 blend;
    f32 orbitDistance;
    f32 orbitHeight;

    if (dt == 0.0f) {
        return;
    }
    // The zoom, by the mode on top of the value stack.
    mode = PeekStackValue(self);
    switch (mode) {
    // The right stick's y zooms in and out, at a speed by a quadratic of the zoom fraction and the
    // stick's signed square.
    case TARGET_CAMERA_MODE_FREE_LOOK: {
        f32 fraction = self->zoomFraction;
        f32 speed = (g_cameraStickSpeedCurve[0] + fraction * (g_cameraStickSpeedCurve[1] + fraction * g_cameraStickSpeedCurve[2])) * pad->secondStickY * __builtin_fabsf(pad->secondStickY);
        self->zoomSpeed = speed;
        self->zoomFraction = ClampFloat(fraction + speed * dt, 0.0f, 1.0f);
        break;
    }
    // Modes 1 and 2: the zoom that keeps the kept object (as it will be in 0.1 s) in view; ease
    // toward it with a ramp that is faster the further off it is, or let the zoom's speed die away
    // when it is close enough.
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW:
    case TARGET_CAMERA_MODE_AIM: {
        PlacedObject* kept = (PlacedObject*)self->keptObject;
        s32 mustZoomOut = 0; // the object leaves the view at the present zoom
        f32 zoom;
        if (kept != 0) {
            Vec4 pos;
            Vec4 span;
            Vec4 mid;
            Vec4 toMid;
            Vec4 inView;
            f32 size = (0.0f < self->sizeOverride) ? self->sizeOverride : kept->boundRadius;
            f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(g_camera->position), Vu0::Vec::Of(kept->worldPos))));
            // The view angle the object's size asks for, and the one that holds its whole path
            // (now to 0.1 s on) in the camera's view.
            f32 fov = 2.0f * Arctangent(size / (self->distanceFactor * dist));
            fov = self->zoomMin >? fov;
            ComputeObjectFrameAtTime(kept, 0, 0.1f, &pos, 0, 0, 0);
            Vu0::Q(span) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(kept->worldPos)).q;
            Camera* gc = g_camera;
            Vu0::Q(mid) = Vu0::Add(Vu0::Vec::Of(kept->worldPos), Vu0::MulX(Vu0::Vec::Of(span), Vu0::Vec::Scalar(0.5f))).q;
            f32 reach = size + Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(span))) * 0.5f;
            // The middle in the camera's frame: x across the screen, y up it, z ahead.
            Vu0::Q(toMid) = Vu0::Sub(Vu0::Vec::Of(mid), Vu0::Vec::Of(gc->position)).q;
            Vu0::Q(toMid) = Vu0::RotateTransposed(*(Mat3*)gc->rotation, Vu0::Vec::Of(toMid)).q;
            inView.x = -toMid.y;
            inView.y = toMid.z;
            inView.z = toMid.x;
            f32 fit;
            if (0.0001f < inView.z) {
                f32 across = 2.0f * Arctangent((__builtin_fabsf(inView.x) + reach) / (inView.z * gc->aspectScale));
                f32 up = 2.0f * Arctangent((__builtin_fabsf(inView.y) + reach) / inView.z);
                fit = self->zoomMax <? (up >? across);
            } else {
                fit = self->zoomMax;
            }
            zoom = ClampFloat(1.0f - RangeFraction(&self->zoomMin, fov >? fit), 0.0f, 1.0f);
            if (fov < fit && zoom < self->zoomFraction) {
                mustZoomOut = 1;
            }
        } else {
            zoom = 0.0f;
        }
        if ((D_00270518 != 1 && (mustZoomOut || (zoom < self->zoomFraction && (self->zoomSpeed < 0.0f || 0.025f < self->zoomFraction - zoom))))
            || (self->zoomFraction < zoom && (0.0f < self->zoomSpeed || 0.035f < zoom - self->zoomFraction))) {
            void* profile;
            RampProfile scaled;
            if (!mustZoomOut) {
                // Up to four times faster the further off the zoom is.
                f32 gap = __builtin_fabsf(zoom - self->zoomFraction);
                f32 speedUp[2] = { 1.0f, 4.0f };
                f32 rampScale = (1.0f - gap) * speedUp[0] + gap * speedUp[1];
                scaled = *(RampProfile*)g_cameraZoomRampFar;
                scaled.maxAccel *= rampScale;
                scaled.maxSpeed *= rampScale;
                scaled.endSpeed *= rampScale;
                profile = &scaled;
            } else {
                profile = g_cameraZoomRampNear;
            }
            self->zoomFraction = ApproachValueClampingVelocity(self->zoomFraction, self->zoomSpeed, zoom, dt, profile, &self->zoomSpeed);
        } else {
            self->zoomSpeed = ApproachValueWithRamp(self->zoomSpeed, 0.0f, dt, (RampProfile*)g_cameraZoomSpeedDecayRamp, 0);
            self->zoomFraction = ClampFloat(self->zoomFraction + self->zoomSpeed * dt, 0.0f, 1.0f);
        }
        break;
    }
    // Mode 3: ease toward the fixed zoom fraction D_002704F8.
    case TARGET_CAMERA_MODE_LOOK_AT: {
        f32 fraction = ClampFloat(ApproachValueWithRamp(self->zoomFraction, D_002704F8, dt, (RampProfile*)g_cameraZoomFractionRamp, 0), 0.0f, 1.0f);
        f32 previous = self->zoomFraction;
        self->zoomFraction = fraction;
        self->zoomSpeed = (fraction - previous) / dt;
        break;
    }
    case TARGET_CAMERA_MODE_CLOSE_UP:
        break;
    }

    // The zoom sound plays while the zoom moves, louder and higher the faster.
    PlayingSound* sound = self->zoomSound;
    if (sound != 0) {
        if (self->zoomSpeed != 0.0f) {
            if (self->soundPaused != 0) {
                ResumeIopVoice(sound->voice);
                self->soundPaused = 0;
            }
            SetSoundRecordPitch(self->zoomSound, ClampFloat(__builtin_fabsf(self->zoomSpeed), -1.0f, 1.0f));
            SetSoundRecordVolume(self->zoomSound, ClampFloat(__builtin_fabsf(self->zoomSpeed) * 0.5f + 0.5f, 0.0f, 1.0f));
        } else if (self->soundPaused == 0) {
            PauseIopVoice(sound->voice);
            self->soundPaused = 1;
        }
    }

    // Apply the zoom to the camera, then place the view by the mode.
    f32 zoom = RangeLerp(&self->zoomMin, 1.0f - self->zoomFraction);
    if (AreFloatsNearlyEqual(cam->zoom, zoom, CAMERA_ZOOM_EPSILON) == 0) {
        SnapCameraZoom(cam, zoom);
    }

    switch (mode) {
    // Modes 0 and 1: the sticks turn the view (not while the player is in control outside the
    // Binocucom); the turn speeds ramp down, are capped by the zoom, and the pitch follows the
    // option's inversion.
    case TARGET_CAMERA_MODE_FREE_LOOK:
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW: {
        f32 stickX = ClampToMagnitude(pad->stickX + pad->secondStickX, 1.0f);
        f32 stickY = ClampToMagnitude(pad->stickY, 1.0f);
        if (g_player != 0 && g_player == GetActiveSwitchedCollider() && g_player->subState != PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            stickY = 0.0f;
            stickX = 0.0f;
        }
        // Zoomed in, the turn is slower (in mode 1) and its speed capped lower.
        f32 viewZoom = g_camera->zoom;
        f32 speedCap = viewZoom * 1.3f;
        f32 scale = (1.0f - viewZoom) * 0.5f + viewZoom;
        if (mode == TARGET_CAMERA_MODE_FREE_LOOK) {
            scale = 1.0f;
        }
        // The sticks' cubes push the turn speeds; pushing against a speed stops it first.
        f32 yawPush = -stickX * stickX * stickX * (scale * 10.0f);
        if (yawPush * self->yawSpeed <= 0.0f) {
            self->yawSpeed = 0.0f;
        }
        f32 pitchPush = stickY * stickY * stickY * (scale * 10.0f);
        if ((mode == TARGET_CAMERA_MODE_FREE_LOOK && (g_saveData->optionFlags & GAME_OPTION_INVERT_LOOK) == 0)
            || (mode == TARGET_CAMERA_MODE_KEEP_IN_VIEW && (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) == 0)) {
            pitchPush = -pitchPush;
        }
        f32 zero = 0.0f;
        if (pitchPush * self->pitchSpeed <= zero) {
            self->pitchSpeed = zero;
        }
        self->yawSpeed = ApproachValueWithRamp(self->yawSpeed, zero, dt, (RampProfile*)g_cameraTurnSpeedDecayRamp, 0);
        self->pitchSpeed = ApproachValueWithRamp(self->pitchSpeed, zero, dt, (RampProfile*)g_cameraTurnSpeedDecayRamp, 0);
        self->yawSpeed = ClampToMagnitude(self->yawSpeed + yawPush * dt, speedCap * 0.9f);
        self->pitchSpeed = ClampToMagnitude(self->pitchSpeed + pitchPush * dt, speedCap * 0.8f);
        self->yaw = WrapAngle(self->yaw + self->yawSpeed * dt);
        self->pitch = ClampFloat(self->pitch + self->pitchSpeed * dt, g_cameraPitchMin, g_cameraPitchMax);
        eye = GetTargetCameraControllerEyePoint(self);
        // Over half a second from the switch, from the default springs to the mode's.
        f32 sinceSwitch = (g_gameClock.time - cam->controllerSwitchTime) * 2.0f;
        blend = ClampFloat(sinceSwitch, 0.0f, 1.0f);
        if (g_player != 0 && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            orbitFlag = 0;
            orbitHeight = 0.0f;
            orbitDistance = 0.0f;
        } else {
            orbitHeight = -50.0f;
            orbitDistance = 400.0f;
            orbitFlag = 1;
        }
        break;
    }
    // Mode 2: aim from the active collider, at the kept object or at a point the stick moves on
    // screen, held within the collider's yaw and pitch ranges.
    case TARGET_CAMERA_MODE_AIM: {
        ease = 0.0f;
        Quad16 pt;
        pt = GetCameraControllerTargetPoint(self);
        PlayerLinkedCollider* coll = (PlayerLinkedCollider*)GetActiveSwitchedCollider();
        Mat3 basis;
        Vec4 dir;
        if (coll->lookFromKeptObject != 0) {
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(((PlacedObject*)self->keptObject)->worldPos), Vu0::Vec::Of(pt)).q;
        } else {
            Vec4 screen;
            Vec4 moved;
            Vec4 ahead;
            Vec4 world;
            Vec4 push;
            const u128* rows = (const u128*)cam->rotation;
            Vu0::Vec row0, row1, row2;
            row0.q = rows[0];
            row1.q = rows[1];
            row2.q = rows[2];
            Vu0::Q(ahead) = Vu0::Add(Vu0::Vec::Of(pt), Vu0::RotateRowsTied(row0, row1, row2, Vu0::MulX(Vu0::Vec::Of(g_unitXVector), Vu0::Vec::Scalar(100.0f)))).q;
            ProjectPointToCamera(g_camera, &ahead, (f32*)&screen);
            push.x = pad->stickX;
            if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
                push.y = pad->stickY;
            } else {
                push.y = -pad->stickY;
            }
            push.z = 0.0f;
            Vu0::Q(moved) = Vu0::MulAddX(Vu0::Vec::Of(screen), Vu0::Vec::Of(push), Vu0::Vec::Scalar(g_cameraAimPushSpeed * dt)).q;
            UnprojectCameraPoint(g_camera, (f32*)&moved, &world);
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(world), Vu0::Vec::Of(pt)).q;
        }
        BuildBasisFromX(&dir, &basis);
        f32 yaw;
        f32 pitch;
        VectorToAngles((Vec3*)&basis, &yaw, &pitch);
        orbitFlag = 1;
        orbitDistance = 20.0f;
        orbitHeight = -7.0f;
        blend = 0.0f;
        f32 dy = ClampToRange((ValueRange*)&coll->yawMin, WrapAngle(yaw - coll->baseYaw));
        f32 dp = ClampToRange((ValueRange*)&coll->pitchMin, WrapAngle(pitch - coll->basePitch));
        self->yaw = WrapAngle(coll->baseYaw + dy);
        self->pitch = WrapAngle(coll->basePitch + dp);
        eye = GetTargetCameraControllerEyePoint(self);
        break;
    }
    // Mode 3: look at the object D_002704F4 from the far side of the target.
    case TARGET_CAMERA_MODE_LOOK_AT: {
        PlacedObject* obj = (PlacedObject*)D_002704F4;
        if (obj != 0) {
            Vec4 toObject;
            Vu0::Q(toObject) = Normalized(Vu0::Sub(Vu0::Vec::Of(obj->worldPos), Vu0::Vec::Of(target))).q;
            self->yaw = ArctangentOfRatio(toObject.y, toObject.x);
            Vu0::Q(eye) = Vu0::Add(Vu0::Vec::Of(target), Vu0::MulX(Vu0::Vec::Of(toObject), Vu0::Vec::Scalar(-Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(g_cameraEyeOffsetSubState22)))))).q;
        } else {
            eye = GetTargetCameraControllerEyePoint(self);
        }
        blend = 0.5f;
        orbitHeight = -7.0f;
        orbitDistance = 20.0f;
        orbitFlag = 1;
        break;
    }
    // Mode 4: a close-up of the speaker of a held item's arc, placed directly from the speaker's
    // close-up settings.
    case TARGET_CAMERA_MODE_CLOSE_UP: {
        PalHeldItemSparkle* s;
        if (((PalHeldItemSparkle*)&g_leftArcElement)->fade == 1) {
            s = (PalHeldItemSparkle*)&g_leftArcElement;
        } else {
            s = (((PalHeldItemSparkle*)&g_rightArcElement)->fade == 1) ? (PalHeldItemSparkle*)&g_rightArcElement : 0;
        }
        PlacedObject* obj = (PlacedObject*)D_002704F4;
        if (obj == 0 && s != 0) {
            obj = (PlacedObject*)s->special;
        }
        if (s == 0 || s->target == 0 || obj == 0) {
            return;
        }
        Quad16 pos = *(Quad16*)&obj->worldPos;
        // the arc's target, a caption speaker: class 0x66 by its colour at 0x2D0 and walker at
        // 0x334 (pooled_object.cpp's CaptionSpeaker) [inference]
        f32 sy = ((IdLinkedObject*)s->target)->closeUpScreenY * 2.0f - 1.0f;
        f32 sx = ((IdLinkedObject*)s->target)->closeUpScreenX * 2.0f - 1.0f;
        f32 reach = ((IdLinkedObject*)s->target)->closeUpDistance * 0.22222222f;
        Vec4 dir;
        if (self->anchorObject != 0) {
            ConvertPositionToWorld((BaseObject*)self->anchorObject, (Vec4*)&target);
            Vu0::Q(dir) = Normalized(Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(pos))).q;
        } else {
            Vu0::Vec fwd = Vu0::Vec::Of(obj->worldRot.r[0]);
            Vu0::Vec k = Vu0::Vec::Scalar(sx);
            Vu0::Q(dir) = Normalized(Vu0::MulAddX(fwd, Vu0::Vec::Of(obj->worldRot.r[1]), k)).q;
        }
        IdLinkedObject* speaker = (IdLinkedObject*)s->target;
        Vu0::Q(target) = Vu0::Add(Vu0::Add(Vu0::Vec::Of(pos), Vu0::MulX(Vu0::Vec::Of(dir), ScalarHere(reach * 2.0f))), Vu0::Vec::Of(speaker->closeUpOffset)).q;
        f32 heading;
        f32 tilt;
        f32 length;
        ConvertOffsetToSpherical((const Vec4*)&target, (const Vec4*)&pos, &heading, &tilt, &length);
        // Face back at the speaker, turned so it sits at its close-up place on screen.
        f32 viewZoom = cam->zoom;
        f32 yawAngle = heading + PI + sx * viewZoom * cam->aspectScale * 0.5f;
        f32 pitchAngle = -tilt - sy * viewZoom * 0.5f;
        Vec4 off;
        ComputeDirectionFromAngles((Vec3*)&off, heading, tilt, length);
        Vu0::Q(cam->position) = Vu0::Add(Vu0::Vec::Of(pos), Vu0::Vec::Of(off)).q;
        Mat3 yawMatrix;
        Mat3 pitchMatrix;
        Mat3 rollMatrix;
        BuildAxisAngleMatrix(&g_unitZVector, yawAngle, &yawMatrix);
        BuildAxisAngleMatrix(&g_unitYVector, -pitchAngle, &pitchMatrix);
        BuildAxisAngleMatrix(&g_unitXVector, ((IdLinkedObject*)s->target)->closeUpRoll, &rollMatrix);
        Mat3 rot;
        Mat3 yawPitch;
        MulRotationThenCopy(&yawPitch, yawMatrix, pitchMatrix);
        MulRotationThenCopyVia((Mat3*)cam->rotation, rot, yawPitch, rollMatrix);
        UpdateCameraMatrices(cam);
        *(Quad16*)cam->lookFocus = pos;
        return;
    }
    }
    // Orbit the target from the eye point; the blend takes the spring settings from the defaults
    // to the mode's.
    UpdateOrbitCameraPlacement(cam, orbitFlag, (const Vec4*)&eye, (const Vec4*)&target, 0, Blend(blend, 20.0f, orbitDistance), Blend(blend, -7.0f, orbitHeight),
                  Blend(blend, 1.0f, 0.25f), 0.0f, ease, dt);
}
