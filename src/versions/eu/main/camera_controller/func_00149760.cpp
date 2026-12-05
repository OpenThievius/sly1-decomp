// SPDX-License-Identifier: CC0-1.0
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
    s32 flag;
    f32 blend;
    f32 far;
    f32 rise;

    if (dt == 0.0f) {
        return;
    }
    // The zoom, by the mode on top of the value stack.
    mode = PeekStackValue(self);
    switch (mode) {
    // Mode 0: the right stick's y zooms in and out.
    case 0: {
        f32 t = self->zoomFraction;
        f32 speed = (g_cameraStickSpeedCurve[0] + t * (g_cameraStickSpeedCurve[1] + t * g_cameraStickSpeedCurve[2])) * pad->secondStickY * __builtin_fabsf(pad->secondStickY);
        self->zoomSpeed = speed;
        self->zoomFraction = ClampFloat(t + speed * dt, 0.0f, 1.0f);
        break;
    }
    // Modes 1 and 2: the zoom that keeps the kept object (as it will be in 0.1 s) in view.
    case 1:
    case 2: {
        u8* obj = self->keptObject;
        s32 near = 0;
        f32 zoom;
        if (obj != 0) {
            Vec4 pos;
            Vec4 span;
            Vec4 mid;
            Vec4 d;
            Vec4 e;
            f32 size = (0.0f < self->sizeOverride) ? self->sizeOverride : *(f32*)(obj + 0x2A8);
            f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(g_camera->position), Vu0::Vec::Of(*(Vec4*)(obj + 0x140)))));
            f32 fov = 2.0f * Arctangent(size / (self->distanceFactor * dist));
            fov = self->zoomMin >? fov;
            ComputeObjectFrameAtTime((PlacedObject*)obj, 0, 0.1f, &pos, 0, 0, 0);
            Vu0::Q(span) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(*(Vec4*)(obj + 0x140))).q;
            Camera* gc = g_camera;
            Vu0::Q(mid) = Vu0::Add(Vu0::Vec::Of(*(Vec4*)(obj + 0x140)), Vu0::MulX(Vu0::Vec::Of(span), Vu0::Vec::Scalar(0.5f))).q;
            f32 reach = size + Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(span))) * 0.5f;
            Vu0::Q(d) = Vu0::Sub(Vu0::Vec::Of(mid), Vu0::Vec::Of(gc->position)).q;
            Vu0::Q(d) = Vu0::RotateTransposed(*(Mat3*)gc->rotation, Vu0::Vec::Of(d)).q;
            e.x = -d.y;
            e.y = d.z;
            e.z = d.x;
            f32 fit;
            if (0.0001f < e.z) {
                f32 a = 2.0f * Arctangent((__builtin_fabsf(e.x) + reach) / (e.z * gc->aspectScale));
                f32 b = 2.0f * Arctangent((__builtin_fabsf(e.y) + reach) / e.z);
                fit = self->zoomMax <? (b >? a);
            } else {
                fit = self->zoomMax;
            }
            zoom = ClampFloat(1.0f - RangeFraction(&self->zoomMin, fov >? fit), 0.0f, 1.0f);
            if (fov < fit && zoom < self->zoomFraction) {
                near = 1;
            }
        } else {
            zoom = 0.0f;
        }
        if ((D_00270518 != 1 && (near || (zoom < self->zoomFraction && (self->zoomSpeed < 0.0f || 0.025f < self->zoomFraction - zoom))))
            || (self->zoomFraction < zoom && (0.0f < self->zoomSpeed || 0.035f < zoom - self->zoomFraction))) {
            void* profile;
            RampProfile scaled;
            if (!near) {
                f32 gap = __builtin_fabsf(zoom - self->zoomFraction);
                f32 w[2] = { 1.0f, 4.0f };
                f32 s = (1.0f - gap) * w[0] + gap * w[1];
                scaled = *(RampProfile*)g_cameraZoomRampFar;
                scaled.maxAccel *= s;
                scaled.maxSpeed *= s;
                scaled.endSpeed *= s;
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
    case 3: {
        f32 v = ClampFloat(ApproachValueWithRamp(self->zoomFraction, D_002704F8, dt, (RampProfile*)g_cameraZoomFractionRamp, 0), 0.0f, 1.0f);
        f32 prev = self->zoomFraction;
        self->zoomFraction = v;
        self->zoomSpeed = (v - prev) / dt;
        break;
    }
    case 4:
        break;
    }

    // The zoom sound plays while the zoom moves, louder and higher the faster.
    CameraSound* sound = (CameraSound*)self->zoomSound;
    if (sound != 0) {
        if (self->zoomSpeed != 0.0f) {
            if (self->soundPaused != 0) {
                ResumeIopVoice(sound->voice);
                self->soundPaused = 0;
            }
            SetSoundRecordPitch((PlayingSound*)self->zoomSound, ClampFloat(__builtin_fabsf(self->zoomSpeed), -1.0f, 1.0f));
            SetSoundRecordVolume((PlayingSound*)self->zoomSound, ClampFloat(__builtin_fabsf(self->zoomSpeed) * 0.5f + 0.5f, 0.0f, 1.0f));
        } else if (self->soundPaused == 0) {
            PauseIopVoice(sound->voice);
            self->soundPaused = 1;
        }
    }

    // Apply the zoom to the camera, then place the view by the mode.
    f32 zoom = RangeLerp(&self->zoomMin, 1.0f - self->zoomFraction);
    if (AreFloatsNearlyEqual(cam->zoom, zoom, 0.0001f) == 0) {
        SnapCameraZoom(cam, zoom);
    }

    switch (mode) {
    // Modes 0 and 1: the sticks turn the view.
    case 0:
    case 1: {
        f32 x = ClampToMagnitude(pad->stickX + pad->secondStickX, 1.0f);
        f32 y = ClampToMagnitude(pad->stickY, 1.0f);
        if (g_player != 0 && g_player == GetActiveSwitchedCollider() && g_player->subState != PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            y = 0.0f;
            x = 0.0f;
        }
        f32 z = g_camera->zoom;
        f32 limit = z * 1.3f;
        f32 scale = (1.0f - z) * 0.5f + z;
        if (mode == 0) {
            scale = 1.0f;
        }
        f32 yaw = -x * x * x * (scale * 10.0f);
        if (yaw * self->yawSpeed <= 0.0f) {
            self->yawSpeed = 0.0f;
        }
        f32 pitch = y * y * y * (scale * 10.0f);
        if ((mode == 0 && (g_saveData->optionFlags & 0x200) == 0) || (mode == 1 && (g_saveData->optionFlags & 0x400) == 0)) {
            pitch = -pitch;
        }
        f32 zero = 0.0f;
        if (pitch * self->pitchSpeed <= zero) {
            self->pitchSpeed = zero;
        }
        self->yawSpeed = ApproachValueWithRamp(self->yawSpeed, zero, dt, (RampProfile*)g_cameraTurnSpeedDecayRamp, 0);
        self->pitchSpeed = ApproachValueWithRamp(self->pitchSpeed, zero, dt, (RampProfile*)g_cameraTurnSpeedDecayRamp, 0);
        self->yawSpeed = ClampToMagnitude(self->yawSpeed + yaw * dt, limit * 0.9f);
        self->pitchSpeed = ClampToMagnitude(self->pitchSpeed + pitch * dt, limit * 0.8f);
        self->yaw = WrapAngle(self->yaw + self->yawSpeed * dt);
        self->pitch = ClampFloat(self->pitch + self->pitchSpeed * dt, g_cameraPitchMin, g_cameraPitchMax);
        eye = GetTargetCameraControllerEyePoint(self);
        f32 since = (g_gameClock.time - cam->controllerSwitchTime) * 2.0f;
        blend = ClampFloat(since, 0.0f, 1.0f);
        if (g_player != 0 && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            flag = 0;
            rise = 0.0f;
            far = 0.0f;
        } else {
            rise = -50.0f;
            far = 400.0f;
            flag = 1;
        }
        break;
    }
    // Mode 2: aim from the active collider, held within its yaw and pitch ranges.
    case 2: {
        ease = 0.0f;
        Quad16 pt;
        pt = GetCameraControllerTargetPoint(self);
        u8* coll = (u8*)GetActiveSwitchedCollider();
        Mat3 basis;
        Vec4 dir;
        if (*(s32*)(coll + 0x634) != 0) {
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(*(Vec4*)(self->keptObject + 0x140)), Vu0::Vec::Of(pt)).q;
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
            if (g_saveData->optionFlags & 0x400) {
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
        flag = 1;
        far = 20.0f;
        rise = -7.0f;
        blend = 0.0f;
        f32 dy = ClampToRange((ValueRange*)(coll + 0x658), WrapAngle(yaw - *(f32*)(coll + 0x648)));
        f32 dp = ClampToRange((ValueRange*)(coll + 0x650), WrapAngle(pitch - *(f32*)(coll + 0x64C)));
        self->yaw = WrapAngle(*(f32*)(coll + 0x648) + dy);
        self->pitch = WrapAngle(*(f32*)(coll + 0x64C) + dp);
        eye = GetTargetCameraControllerEyePoint(self);
        break;
    }
    // Mode 3: look at the object D_002704F4 from the far side of the target.
    case 3: {
        u8* obj = (u8*)D_002704F4;
        if (obj != 0) {
            Vec4 n;
            Vu0::Q(n) = Normalized(Vu0::Sub(Vu0::Vec::Of(*(Vec4*)(obj + 0x140)), Vu0::Vec::Of(target))).q;
            self->yaw = ArctangentOfRatio(n.y, n.x);
            Vu0::Q(eye) = Vu0::Add(Vu0::Vec::Of(target), Vu0::MulX(Vu0::Vec::Of(n), Vu0::Vec::Scalar(-Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(g_cameraEyeOffsetSubState22)))))).q;
        } else {
            eye = GetTargetCameraControllerEyePoint(self);
        }
        blend = 0.5f;
        rise = -7.0f;
        far = 20.0f;
        flag = 1;
        break;
    }
    // Mode 4: a close-up of the speaker of a held item's arc.
    case 4: {
        PalHeldItemSparkle* s;
        if (((PalHeldItemSparkle*)&g_leftArcElement)->fade == 1) {
            s = (PalHeldItemSparkle*)&g_leftArcElement;
        } else {
            s = (((PalHeldItemSparkle*)&g_rightArcElement)->fade == 1) ? (PalHeldItemSparkle*)&g_rightArcElement : 0;
        }
        u8* obj = (u8*)D_002704F4;
        if (obj == 0 && s != 0) {
            obj = (u8*)s->special;
        }
        if (s == 0 || s->target == 0 || obj == 0) {
            return;
        }
        Quad16 pos = *(Quad16*)(obj + 0x140);
        f32 sy = ((IdLinkedObject*)s->target)->closeUpScreenY * 2.0f - 1.0f;
        f32 sx = ((IdLinkedObject*)s->target)->closeUpScreenX * 2.0f - 1.0f;
        f32 reach = ((IdLinkedObject*)s->target)->closeUpDistance * 0.22222222f;
        Vec4 dir;
        if (self->anchorObject != 0) {
            ConvertPositionToWorld((BaseObject*)self->anchorObject, (Vec4*)&target);
            Vu0::Q(dir) = Normalized(Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(pos))).q;
        } else {
            Vu0::Vec fwd = Vu0::Vec::Of(*(Vec4*)(obj + 0x110));
            Vu0::Vec k = Vu0::Vec::Scalar(sx);
            Vu0::Q(dir) = Normalized(Vu0::MulAddX(fwd, Vu0::Vec::Of(*(Vec4*)(obj + 0x120)), k)).q;
        }
        IdLinkedObject* speaker = (IdLinkedObject*)s->target;
        Vu0::Q(target) = Vu0::Add(Vu0::Add(Vu0::Vec::Of(pos), Vu0::MulX(Vu0::Vec::Of(dir), ScalarHere(reach * 2.0f))), Vu0::Vec::Of(speaker->closeUpOffset)).q;
        f32 heading;
        f32 tilt;
        f32 length;
        ConvertOffsetToSpherical((const Vec4*)&target, (const Vec4*)&pos, &heading, &tilt, &length);
        f32 z = cam->zoom;
        f32 a = heading + 3.1415927f + sx * z * cam->aspectScale * 0.5f;
        f32 b = -tilt - sy * z * 0.5f;
        Vec4 off;
        ComputeDirectionFromAngles((Vec3*)&off, heading, tilt, length);
        Vu0::Q(cam->position) = Vu0::Add(Vu0::Vec::Of(pos), Vu0::Vec::Of(off)).q;
        Mat3 mz;
        Mat3 my;
        Mat3 mx;
        BuildAxisAngleMatrix(&g_unitZVector, a, &mz);
        BuildAxisAngleMatrix(&g_unitYVector, -b, &my);
        BuildAxisAngleMatrix(&g_unitXVector, ((IdLinkedObject*)s->target)->closeUpRoll, &mx);
        Mat3 rot;
        Mat3 m;
        MulRotationThenCopy(&m, mz, my);
        MulRotationThenCopyVia((Mat3*)cam->rotation, rot, m, mx);
        UpdateCameraMatrices(cam);
        *(Quad16*)cam->lookFocus = pos;
        return;
    }
    }
    // Orbit the target from the eye point.
    UpdateOrbitCameraPlacement(cam, flag, (const Vec4*)&eye, (const Vec4*)&target, 0, Blend(blend, 20.0f, far), Blend(blend, -7.0f, rise),
                  Blend(blend, 1.0f, 0.25f), 0.0f, ease, dt);
}
