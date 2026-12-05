// SPDX-License-Identifier: CC0-1.0
// PAL passes 0.975 where US passes 1.0.
void ApplyWarpPageTransform(void* obj, u8* cam, void* xf)
{
    u8 transform[0x50];
    Camera* p = g_camera;
    f32 keep1 = p->zoom;
    f32 keep2 = p->zoomGoal;
    SnapCameraZoom(p, 0.975f);
    BuildPlacedObjectTransform((PlacedObject*)obj, (Quad16*)xf, (ScaledTransform*)transform);
    BuildMatrixFromRotationAndTranslation((const Vec4*)(cam + 0x40), (const Mat3*)(cam + 0x80), (Mat4A*)transform);
    ApplyPlacedObjectTransform((PlacedObject*)obj, (Camera*)cam, (ScaledTransform*)transform);
    SnapCameraZoom(g_camera, keep1);
    g_camera->zoomGoal = keep2;
}
