// SPDX-License-Identifier: CC0-1.0
// Initialises the camera object (InitCamera in camera.cpp). PAL: the aspect scale is 1.36574075f
// (0x3FAED098) where US has 1.29870129f.
void InitCamera(Camera* self)
{
    InitObject(self);
    // Zoom and its easing.
    self->distanceScale = 1.0f;
    self->zoom = 1.0f;
    self->zoomGoal = 1.0f;
    self->zoomProfile = g_cameraDefaultRamp;
    // The view's shape, clip distances and fog.
    self->aspectScale = CAMERA_PAL_DEFAULT_ASPECT;
    self->nearDistance = CAMERA_DEFAULT_NEAR;
    self->farDistance = CAMERA_DEFAULT_FAR;
    self->fogNear = g_cameraDefaultFogNear;
    self->fogFar = g_cameraDefaultFogFar;
    self->fogStrength = g_cameraDefaultFogStrength;
    *(struct FogColorWord*)&self->fogColor = *(struct FogColorWord*)&g_cameraDefaultFogColor;
    self->rotationMatrix = g_identityMatrix;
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
