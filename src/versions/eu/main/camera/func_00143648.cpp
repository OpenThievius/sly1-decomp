// SPDX-License-Identifier: CC0-1.0
// PAL: the constant stored at +0x1E0 is 1.36574075f (0x3FAED098) where US has 1.29870129f.
void InitCamera(Camera* self)
{
    InitObject(self);
    f32 one = 1.0f;
    self->distanceScale = one;
    self->zoom = one;
    self->zoomGoal = one;
    *(struct ParamBlock16*)&self->zoomProfile = *(struct ParamBlock16*)g_cameraDefaultRamp;
    f32 k = 1.36574075f;
    f32 x = g_cameraDefaultFogNear;
    f32 y = g_cameraDefaultFogFar;
    f32 z = g_cameraDefaultFogStrength;
    f32 h = 100.0f;
    f32 t = 20000.0f;
    self->aspectScale = k;
    self->nearDistance = h;
    self->farDistance = t;
    self->fogNear = x;
    self->fogFar = y;
    self->fogStrength = z;
    *(struct FogColorWord*)&self->fogColor = *(struct FogColorWord*)&g_cameraDefaultFogColor;
    *(struct FrameRow*)&self->rot80.r[0] = *(struct FrameRow*)&g_identityMatrix.r[0];
    *(struct FrameRow*)&self->rot80.r[1] = *(struct FrameRow*)&g_identityMatrix.r[1];
    *(struct FrameRow*)&self->rot80.r[2] = *(struct FrameRow*)&g_identityMatrix.r[2];
    UpdateCameraProjection(self);
    self->ctl454.vt = (const CameraControllerVt*)g_cameraControllerMethods;
    SetCameraControllerOwner(&self->ctl454, self);
    self->ctl460.vt = (const CameraControllerVt*)g_targetCameraControllerMethods;
    InitTargetCameraController(&self->ctl460, self);
    self->ctl4C0.vt = (const CameraControllerVt*)g_frameCameraControllerMethods;
    InitFrameCameraController(&self->ctl4C0, self);
    self->ctl510.vt = (const CameraControllerVt*)g_valueCameraControllerMethods;
    SetCameraControllerOwner(&self->ctl510, self);
    self->ctl520.vt = (const CameraControllerVt*)g_onOffCameraControllerMethods;
    SetCameraControllerOwner(&self->ctl520, self);
    ResetCamera(self, 1);
}
