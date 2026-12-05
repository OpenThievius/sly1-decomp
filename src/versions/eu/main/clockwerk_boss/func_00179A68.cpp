// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the aim reticle's aim at 0x580 (US 0x270; PAL's ScreenElement is 0x310 bytes longer).

void ControlJetpack(Jetpack* self, f32 dt, PadRecord* pad)
{
    Mat3 partAims[2];
    s32 i;
    Mat3 thirdPartAim;
    s32 key;
    f32 highX;
    f32 lowX;
    f32 highY;
    f32 lowY;

    // With a Lucky Charm, the hit clip ends early once it stops, or on Cross pressed while the
    // clip's window is open (pressArmed) and within g_jetpackButtonWindow of the press.
    if (self->mode == JETPACK_MODE_CHARM_HIT && HasLuckyCharm() != 0) {
        AnimationPlayer* clipPlayer = self->modeAnimPlayer;
        if (clipPlayer == 0 || clipPlayer->speed == 0.0f) {
            self->desc05()->finishHit(self);
        } else {
            if (pad->flags & PAD_BUTTON_CROSS) {
                ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_jetpackButtonWindow[0]) {
                self->desc05()->finishHit(self);
            }
        }
    }
    // Square sends the state walker between its two pairs of keys: 0x44F-0x450 to 0x451, and
    // 0x451-0x452 back to 0x44F.
    if (pad->buttons & PAD_BUTTON_SQUARE) {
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
        Vec4 targetInAim;
        Vec4 reticlePos;
        TransformPointBetweenFrames(0, (PlacedObject*)self->aimFrame, &self->aimTargetObject->worldPos, &targetInAim);
        f32 targetX = (targetInAim.y - g_jetpackAimMapY[0]) / g_jetpackAimMapY[1];
        f32 targetY = (targetInAim.z - g_jetpackAimMapZ[0]) / g_jetpackAimMapZ[1];
        ApproachValueWithRamp(self->aimX, targetX + g_jetpackAimMargin[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &highX);
        ApproachValueWithRamp(self->aimX, targetX + g_jetpackAimMargin[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &lowX);
        ApproachValueWithRamp(self->aimY, targetY + g_jetpackAimMargin[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &highY);
        ApproachValueWithRamp(self->aimY, targetY + g_jetpackAimMargin[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &lowY);
        f32 stickY = pad->stickY;
        if (g_saveData->optionFlags & GAME_OPTION_INVERT_JET_PACK) {
            stickY = -stickY;
        }
        f32 goalX;
        f32 goalY;
        if (self->mode == JETPACK_MODE_FLY) {
            goalX = lowX + (pad->stickX + 1.0f) * ((highX - lowX) * 0.5f);
            goalY = lowY + (stickY + 1.0f) * ((highY - lowY) * 0.5f);
        } else {
            goalX = (lowX + highX) * 0.5f;
            goalY = (lowY + highY) * 0.5f;
        }
        self->aimRateX = ApproachValueWithRamp(self->aimRateX, goalX, dt, (RampProfile*)g_jetpackAimSpeedRamp, 0);
        self->aimRateY = ApproachValueWithRamp(self->aimRateY, goalY, dt, (RampProfile*)g_jetpackAimSpeedRamp, 0);
        self->aimX = ClampBetween(self->aimX + dt * self->aimRateX, targetX + g_jetpackAimMargin[0], targetX + g_jetpackAimMargin[1]);
        f32 clampedY = ClampBetween(self->aimY + dt * self->aimRateY, targetY + g_jetpackAimMargin[0], targetY + g_jetpackAimMargin[1]);
        self->aimY = clampedY;
        f32 currentX = self->aimX;
        Vu0::Q(reticlePos) = Vu0::FromFloats(targetInAim.x, g_jetpackAimMapY[0] + currentX * (g_jetpackAimMapY[1] + currentX * g_jetpackAimMapY[2]),
                                      g_jetpackAimMapZ[0] + clampedY * (g_jetpackAimMapZ[1] + clampedY * g_jetpackAimMapZ[2]));
        TransformPointBetweenFrames((PlacedObject*)self->aimFrame, 0, &reticlePos, &reticlePos);
        TransformPointBetweenFrames(0, (PlacedObject*)self->aimFrame, &reticlePos, &((PlacedObject*)self->aimMarker)->rot.r[2]);
        ProjectPointToCamera(g_camera, &reticlePos, ((PalAimReticleElement*)&g_spinningSpriteElement)->aim);
        for (i = 0; i < 2; i++) {
            Vec4 toReticle;
            *(Vu0::Vec*)&toReticle = Vu0::Sub(Vu0::Vec::Of(reticlePos), Vu0::Vec::Of(self->turnedParts[i]->worldPos));
            BuildBasisFromXAndZHint(&toReticle, &g_unitZVector, &partAims[i]);
            TransformRotationBetweenFrames(0, (PlacedObject*)self->turnedParts[i]->parent, &partAims[i], &partAims[i]);
        }
        // The steering offsets: from the stick while flying, eased upward through the hit or
        // fall clip otherwise.
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &highX);
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &lowX);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &highY);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &lowY);
        RampProfile3 steerRamp = *(RampProfile3*)g_jetpackSteerRamp;
        if (self->mode == JETPACK_MODE_FLY) {
            goalX = lowX + (pad->stickX + 1.0f) * ((highX - lowX) * 0.5f);
            goalY = lowY + (stickY + 1.0f) * ((highY - lowY) * 0.5f);
        } else {
            f32 progress = (g_gameTime - self->modeStartTime) / self->modeAnimPlayer->anim->length;
            f32 progressScale = g_jetpackSteerProgressCoefficients[0] + progress * (g_jetpackSteerProgressCoefficients[1] + progress * g_jetpackSteerProgressCoefficients[2]);
            goalX = (lowX + highX) * 0.5f;
            goalY = highY;
            progressScale = ClampBetween(progressScale, g_unitRange.lo, g_unitRange.hi);
            steerRamp.maxSpeed *= progressScale;
            steerRamp.endSpeed *= progressScale;
        }
        self->steerRateX = ApproachValueWithRamp(self->steerRateX, goalX, dt, (RampProfile*)&steerRamp, 0);
        self->steerRateY = ApproachValueWithRamp(self->steerRateY, goalY, dt, (RampProfile*)&steerRamp, 0);
        self->steerX = ClampBetween(self->steerX + dt * self->steerRateX, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);
        self->steerY = ClampBetween(self->steerY + dt * self->steerRateY, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);

        Mat3 pitch;
        Mat3 yaw;
        Mat3 face;
        Vec4 toward;
        Vec4 aimInAnchor;
        Mat3 tilt;
        Vec4 axis;
        // The jetpack's target rotation: facing the aim frame, tilted into its motion, and
        // pitched and yawed by the stick; the third part aims at the reticle.
        TransformPointBetweenFrames(0, (PlacedObject*)self->anchorFrame, &((PlacedObject*)self->aimFrame)->worldPos, &aimInAnchor);
        f32 pitchStick = pad->stickX;
        if (aimInAnchor.x < 0.0f) {
            pitchStick = -pitchStick;
        }
        BuildAxisAngleMatrix(&g_unitXVector, g_jetpackPitchCoefficients[0] + pitchStick * (g_jetpackPitchCoefficients[1] + pitchStick * g_jetpackPitchCoefficients[2]), &pitch);
        f32 yawStick = pad->stickY;
        BuildAxisAngleMatrix(&g_unitYVector, g_jetpackYawCoefficients[0] + yawStick * (g_jetpackYawCoefficients[1] + yawStick * g_jetpackYawCoefficients[2]), &yaw);
        *(Vu0::Vec*)&toward = Vu0::Sub(Vu0::Vec::Of(((PlacedObject*)self->aimFrame)->worldPos), Vu0::Vec::Of(self->worldPos));
        BuildBasisFromXAndZHint(&toward, &g_unitZVector, &face);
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
        Vu0::Q(toward) = Vu0::Sub(Vu0::Vec::Of(reticlePos), Vu0::Vec::Of(self->thirdTurnedPart->worldPos)).q;
        BuildBasisFromXAndZHint(&toward, &g_unitZVector, &thirdPartAim);
        TransformRotationBetweenFrames(0, (PlacedObject*)self->thirdTurnedPart->linkRecord->followed, &thirdPartAim, &thirdPartAim);
        break;
    }
    // Other modes: face the heading, parts at rest.
    default:
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->targetRot);
        for (i = 0; i < 2; i++) {
            partAims[i] = self->turnedParts[i]->initialRot;
        }
        thirdPartAim = g_identityMatrix;
        break;
    }
    // Ease the parts toward their aims.
    Mat3 eased;
    for (i = 0; i < 2; i++) {
        ApproachRotationWithRamp(&self->turnedParts[i]->rot, &partAims[i], (RampProfile*)g_jetpackPartRotationRamp, dt, &eased, 0);
        self->turnedParts[i]->desc02()->setRotation(self->turnedParts[i], &eased);
    }
    if (self->thirdTurnedPart->orientationAttachment == 0) {
        MulRotationRowsIndexed(&thirdPartAim, thirdPartAim, self->thirdTurnedPart->initialRot);
        ApproachRotationWithRamp(&self->thirdTurnedPart->rot, &thirdPartAim, (RampProfile*)g_jetpackAimRotationRamp, dt, &eased, 0);
        self->thirdTurnedPart->desc02()->setRotation(self->thirdTurnedPart, &eased);
    }
    HandleStepSequenceSkipButtons(self, pad);
    ClearRootTries(self);
}
