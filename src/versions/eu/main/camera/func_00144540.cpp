// SPDX-License-Identifier: CC0-1.0
// Rebuilds the camera's view-projection matrix, its inverse and its frustum side planes, with the
// swing after swingStartTime (UpdateCameraMatrices in camera.cpp). PAL: the projection's vertical
// scale is 256 (US 224).
void UpdateCameraMatrices(Camera* self)
{
    Vec4 pos;
    Vec4 dir;
    Mat3 rotation;
    f32 elapsed = g_gameTime - self->swingStartTime;
    if (g_cameraSwingDuration < elapsed) {
        BuildViewProjectionMatrix((f32*)self->position, (f32*)self->rotation, &self->projection, (Quad16*)&self->viewProjection);
    } else {
        // Swinging: offset the position, turn the view and skew the projection by the swing.
        f32 t = elapsed / g_cameraSwingDuration;
        f32 amount = g_unitRange.Limit(g_cameraSwingFalloffCurve[0] + t * (g_cameraSwingFalloffCurve[1] + t * g_cameraSwingFalloffCurve[2]));
        f32 swing = Sine(elapsed * g_cameraSwingRate) * amount;
        u128 turn = Vu0::Rotate(*(Mat3*)self->rotation, Vu0::Q(*(Vec4*)g_cameraSwingOffset));
        Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(*(Vec4*)self->position), turn, Vu0::Scalar(swing));
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(*(Vec4*)g_cameraSwingTurn), Vu0::Scalar(swing));
        BuildRotationFromVector(&dir, (Mat3*)&rotation);
        MulRotationRowsX(&rotation, *(Mat3*)self->rotation, rotation);
        Vec4 corner;
        Vec4 tilt;
        Mat4 proj;
        Vu0::Q(corner) = Vu0::MulAddX(Vu0::Q(g_unitScale), Vu0::Q(*(Vec4*)g_cameraSwingCornerShift), Vu0::Scalar(swing));
        Vu0::Q(tilt) = Vu0::MulX(Vu0::Q(*(Vec4*)g_cameraSwingTiltShift), Vu0::Scalar(swing));
        BuildProjectionMatrix(&proj, corner.x * 640.0f / (self->projectionScaleX * 4096.0f), corner.y * 256.0f / (self->projectionScaleY * 4096.0f), tilt.x, tilt.y, self->nearDistance, self->farDistance);
        BuildViewProjectionMatrix((f32*)&pos, (f32*)&rotation, &proj, (Quad16*)&self->viewProjection);
    }
    // The inverse, and the side planes transposed into four plane rows for the visibility test.
    InvertMatrix4x4((u8*)&self->viewProjection, (u8*)&self->inverseViewProjection);
    BuildFrustumSideNormals((Mat3*)self->rotation, self->frustum, self->projectionScaleX, self->projectionScaleY);
    {
        f32* e = (f32*)&self->frustum[3];
        f32* d = self->planes[0];
        f32* c = (f32*)&self->frustum[2];
        f32* b = (f32*)&self->frustum[1];
        f32* a = (f32*)&self->frustum[0];
        s32 n = 2;
        do {
            d[0] = *a++;
            d[1] = *b++;
            d[2] = *c++;
            d[3] = *e++;
            d += 4;
        } while (--n >= 0);
    }
}
