// SPDX-License-Identifier: CC0-1.0
// Initialises the camera object (InitCamera in camera.cpp). PAL: the aspect scale is 1.36574075f
// (0x3FAED098) where US has 1.29870129f.
void InitCamera(Camera* self)
{
    InitObject(self);
    // Zoom and its easing.
    f32 one = 1.0f;
    self->distanceScale = one;
    self->zoom = one;
    self->zoomGoal = one;
    *(struct ParamBlock16*)&self->zoomProfile = *(struct ParamBlock16*)g_cameraDefaultRamp;
    // The view's shape, clip distances and fog.
    f32 aspect = CAMERA_PAL_DEFAULT_ASPECT;
    f32 fogNear = g_cameraDefaultFogNear;
    f32 fogFar = g_cameraDefaultFogFar;
    f32 fogStrength = g_cameraDefaultFogStrength;
    f32 nearDistance = CAMERA_DEFAULT_NEAR;
    f32 farDistance = CAMERA_DEFAULT_FAR;
    self->aspectScale = aspect;
    self->nearDistance = nearDistance;
    self->farDistance = farDistance;
    self->fogNear = fogNear;
    self->fogFar = fogFar;
    self->fogStrength = fogStrength;
    *(struct FogColorWord*)&self->fogColor = *(struct FogColorWord*)&g_cameraDefaultFogColor;
    *(struct FrameRow*)&self->rotationMatrix.r[0] = *(struct FrameRow*)&g_identityMatrix.r[0];
    *(struct FrameRow*)&self->rotationMatrix.r[1] = *(struct FrameRow*)&g_identityMatrix.r[1];
    *(struct FrameRow*)&self->rotationMatrix.r[2] = *(struct FrameRow*)&g_identityMatrix.r[2];
    UpdateCameraProjection(self);
    // The five controllers the camera owns.
    self->baseController.vt = (const CameraControllerVt*)g_cameraControllerMethods;
    SetCameraControllerOwner(&self->baseController, self);
    self->targetController.vt = (const CameraControllerVt*)g_targetCameraControllerMethods;
    InitTargetCameraController(&self->targetController, self);
    self->frameController.vt = (const CameraControllerVt*)g_frameCameraControllerMethods;
    InitFrameCameraController(&self->frameController, self);
    self->valueController.vt = (const CameraControllerVt*)g_valueCameraControllerMethods;
    SetCameraControllerOwner(&self->valueController, self);
    self->onOffController.vt = (const CameraControllerVt*)g_onOffCameraControllerMethods;
    SetCameraControllerOwner(&self->onOffController, self);
    ResetCamera(self, 1);
}
