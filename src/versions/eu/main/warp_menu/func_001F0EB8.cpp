// SPDX-License-Identifier: CC0-1.0
// PAL passes 0.975 where US passes 1.0.
void ApplyWarpPageTransform(WarpPage* obj, Camera* cam, void* xf)
{
    ScaledTransform transform;
    Camera* camera = g_camera;
    f32 savedZoom = camera->zoom;
    f32 savedZoomGoal = camera->zoomGoal;
    SnapCameraZoom(camera, 0.975f);
    BuildPlacedObjectTransform(obj, (Quad16*)xf, &transform);
    BuildMatrixFromRotationAndTranslation((const Vec4*)cam->position, &cam->rotationMatrix, (Mat4A*)&transform);
    ApplyPlacedObjectTransform(obj, cam, &transform);
    SnapCameraZoom(g_camera, savedZoom);
    g_camera->zoomGoal = savedZoomGoal;
}
