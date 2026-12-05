// SPDX-License-Identifier: CC0-1.0
// PAL: the g_spinningSpriteElement aim at 0x580 (US 0x270; PAL's ScreenElement is 0x310 bytes longer).

void ControlJetpack(Jetpack* self, f32 dt, PadRecord* pad)
{
    Mat3 mats[2];
    s32 i;
    Mat3 aim;
    s32 key;
    f32 hiX;
    f32 loX;
    f32 hiY;
    f32 loY;

    if (self->mode == JETPACK_MODE_CHARM_HIT && HasLuckyCharm() != 0) {
        AnimationPlayer* src = self->modeAnimPlayer;
        if (src == 0 || src->speed == 0.0f) {
            self->desc05()->finishHit(self);
        } else {
            if (pad->flags & 0x40) {
                ClearPadPressedBits(pad, 0x40);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_jetpackButtonWindow[0]) {
                self->desc05()->finishHit(self);
            }
        }
    }
    if (pad->buttons & 0x80) {
        GetStateWalkerCurrentKey((StateWalker*)self->stateWalker, &key);
        if (key >= 0x44F) {
            if (key < 0x451) {
                key = 0x451;
            } else if (key < 0x453) {
                key = 0x44F;
            }
        }
        SetStateWalkerTarget((StateWalker*)self->stateWalker, key);
    }
    switch (self->mode) {
    case JETPACK_MODE_FLY:
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL: {
        // Move the reticle within a window about the aim target: the stick sets where it
        // heads while flying, the window's centre otherwise.
        Vec4 at;
        Vec4 pos;
        TransformPointBetweenFrames(0, (PlacedObject*)self->aimFrame, &self->aimTargetObject->worldPos, &at);
        f32 mapX = (at.y - g_jetpackAimMapY[0]) / g_jetpackAimMapY[1];
        f32 mapY = (at.z - g_jetpackAimMapZ[0]) / g_jetpackAimMapZ[1];
        ApproachValueWithRamp(self->aimX, mapX + g_jetpackAimMargin[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiX);
        ApproachValueWithRamp(self->aimX, mapX + g_jetpackAimMargin[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loX);
        ApproachValueWithRamp(self->aimY, mapY + g_jetpackAimMargin[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiY);
        ApproachValueWithRamp(self->aimY, mapY + g_jetpackAimMargin[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loY);
        f32 stickY = pad->stickY;
        if (g_saveData->optionFlags & 0x800) {
            stickY = -stickY;
        }
        f32 tx;
        f32 ty;
        if (self->mode == JETPACK_MODE_FLY) {
            tx = loX + (pad->stickX + 1.0f) * ((hiX - loX) * 0.5f);
            ty = loY + (stickY + 1.0f) * ((hiY - loY) * 0.5f);
        } else {
            tx = (loX + hiX) * 0.5f;
            ty = (loY + hiY) * 0.5f;
        }
        self->aimRateX = ApproachValueWithRamp(self->aimRateX, tx, dt, (RampProfile*)g_jetpackAimSpeedRamp, 0);
        self->aimRateY = ApproachValueWithRamp(self->aimRateY, ty, dt, (RampProfile*)g_jetpackAimSpeedRamp, 0);
        self->aimX = ClampBetween(self->aimX + dt * self->aimRateX, mapX + g_jetpackAimMargin[0], mapX + g_jetpackAimMargin[1]);
        f32 clampedY = ClampBetween(self->aimY + dt * self->aimRateY, mapY + g_jetpackAimMargin[0], mapY + g_jetpackAimMargin[1]);
        self->aimY = clampedY;
        f32 currentX = self->aimX;
        Vu0::Q(pos) = Vu0::FromFloats(at.x, g_jetpackAimMapY[0] + currentX * (g_jetpackAimMapY[1] + currentX * g_jetpackAimMapY[2]),
                                      g_jetpackAimMapZ[0] + clampedY * (g_jetpackAimMapZ[1] + clampedY * g_jetpackAimMapZ[2]));
        TransformPointBetweenFrames((PlacedObject*)self->aimFrame, 0, &pos, &pos);
        TransformPointBetweenFrames(0, (PlacedObject*)self->aimFrame, &pos, (Vec4*)((u8*)self->aimMarker + 0xF0));
        ProjectPointToCamera(g_camera, &pos, (f32*)((u8*)&g_spinningSpriteElement + 0x580));
        for (i = 0; i < 2; i++) {
            Vec4 dir;
            *(Vu0::Vec*)&dir = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->turnedParts[i]->worldPos));
            BuildBasisFromXAndZHint(&dir, &g_unitZVector, &mats[i]);
            TransformRotationBetweenFrames(0, (PlacedObject*)self->turnedParts[i]->parent, &mats[i], &mats[i]);
        }
        // The steering offsets: from the stick while flying, eased upward through the hit or
        // fall clip otherwise.
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiX);
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loX);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiY);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loY);
        RampProfile3 prof = *(RampProfile3*)g_jetpackSteerRamp;
        if (self->mode == JETPACK_MODE_FLY) {
            tx = loX + (pad->stickX + 1.0f) * ((hiX - loX) * 0.5f);
            ty = loY + (stickY + 1.0f) * ((hiY - loY) * 0.5f);
        } else {
            f32 progress = (g_gameTime - self->modeStartTime) / self->modeAnimPlayer->anim->length;
            f32 progressScale = g_jetpackSteerProgressCoefficients[0] + progress * (g_jetpackSteerProgressCoefficients[1] + progress * g_jetpackSteerProgressCoefficients[2]);
            tx = (loX + hiX) * 0.5f;
            ty = hiY;
            progressScale = ClampBetween(progressScale, g_unitRange.lo, g_unitRange.hi);
            prof.maxSpeed *= progressScale;
            prof.endSpeed *= progressScale;
        }
        self->steerRateX = ApproachValueWithRamp(self->steerRateX, tx, dt, (RampProfile*)&prof, 0);
        self->steerRateY = ApproachValueWithRamp(self->steerRateY, ty, dt, (RampProfile*)&prof, 0);
        self->steerX = ClampBetween(self->steerX + dt * self->steerRateX, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);
        self->steerY = ClampBetween(self->steerY + dt * self->steerRateY, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);

        Mat3 pitch;
        Mat3 yaw;
        Mat3 face;
        Vec4 to;
        Vec4 rel;
        Mat3 tilt;
        Vec4 axis;
        // The jetpack's target rotation: facing the aim frame, tilted into its motion, and
        // pitched and yawed by the stick; the third part aims at the reticle.
        TransformPointBetweenFrames(0, (PlacedObject*)self->anchorFrame, &((PlacedObject*)self->aimFrame)->worldPos, &rel);
        f32 sx = pad->stickX;
        if (rel.x < 0.0f) {
            sx = -sx;
        }
        BuildAxisAngleMatrix(&g_unitXVector, g_jetpackPitchCoefficients[0] + sx * (g_jetpackPitchCoefficients[1] + sx * g_jetpackPitchCoefficients[2]), &pitch);
        f32 sy = pad->stickY;
        BuildAxisAngleMatrix(&g_unitYVector, g_jetpackYawCoefficients[0] + sy * (g_jetpackYawCoefficients[1] + sy * g_jetpackYawCoefficients[2]), &yaw);
        *(Vu0::Vec*)&to = Vu0::Sub(Vu0::Vec::Of(((PlacedObject*)self->aimFrame)->worldPos), Vu0::Vec::Of(self->worldPos));
        BuildBasisFromXAndZHint(&to, &g_unitZVector, &face);
        f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))));
        f32 angle = ClampBetween(g_jetpackTiltCoefficients[0] + speed * (g_jetpackTiltCoefficients[1] + speed * g_jetpackTiltCoefficients[2]), g_jetpackTiltLimits[0], g_jetpackTiltLimits[1]);
        Vu0::Vec side;
        side.q = Vu0::FromFloats(-self->velocity.y, self->velocity.x, 0.0f);
        *(Vu0::Vec*)&axis = side;
        *(Vu0::Vec*)&axis = Vu0::NormalizeOr(Vu0::Vec::Of(axis), Vu0::Vec::Of(g_unitXVector));
        BuildAxisAngleMatrix(&axis, angle, &tilt);
        Mat3 combined;
        Mat3 tiltFaceYaw;
        Mat3 tiltFace;
        RotationProductInto(&tiltFace, tilt, face);
        RotationProductInto(&tiltFaceYaw, tiltFace, yaw);
        RotationProductInto(&combined, tiltFaceYaw, pitch);
        self->targetRot = combined;
        Vu0::Q(to) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->thirdTurnedPart->worldPos)).q;
        BuildBasisFromXAndZHint(&to, &g_unitZVector, &aim);
        TransformRotationBetweenFrames(0, (PlacedObject*)self->thirdTurnedPart->linkRecord->followed, &aim, &aim);
        break;
    }
    // Other modes: face the heading, parts at rest.
    default:
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->targetRot);
        for (i = 0; i < 2; i++) {
            mats[i] = self->turnedParts[i]->initialRot;
        }
        aim = g_identityMatrix;
        break;
    }
    // Ease the parts toward their aims.
    Mat3 rot;
    for (i = 0; i < 2; i++) {
        ApproachRotationWithRamp(&self->turnedParts[i]->rot, &mats[i], (RampProfile*)g_jetpackPartRotationRamp, dt, &rot, 0);
        self->turnedParts[i]->desc02()->setRotation(self->turnedParts[i], &rot);
    }
    if (self->thirdTurnedPart->orientationAttachment == 0) {
        MulRotationRowsIndexed(&aim, aim, self->thirdTurnedPart->initialRot);
        ApproachRotationWithRamp(&self->thirdTurnedPart->rot, &aim, (RampProfile*)g_jetpackAimRotationRamp, dt, &rot, 0);
        self->thirdTurnedPart->desc02()->setRotation(self->thirdTurnedPart, &rot);
    }
    HandleStepSequenceSkipButtons(self, pad);
    ClearRootTries(self);
}
