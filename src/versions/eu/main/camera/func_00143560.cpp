// SPDX-License-Identifier: CC0-1.0
// Rebuilds the camera's projection from its zoom, aspect, clip distances and fog. PAL: the
// projection's vertical scale is 256 (US 224).
void UpdateCameraProjection(Camera* self)
{
    f32 minRangeScale = 1.0f;
    f32 halfTan = Tangent(self->zoom * 0.5f);
    f32 inverseZoom = 1.0f / self->zoom;
    f32 aspect = self->aspectScale;
    self->projectionScaleY = halfTan;
    self->projectionScaleX = halfTan * aspect;
    self->rangeScale = (minRangeScale >? self->distanceScale * inverseZoom);
    // The near plane's corner distance: the tangent to the frustum's corner times the distance.
    self->nearClearance = halfTan * Fpu::Sqrt(aspect * aspect + 1.0f) * self->nearDistance + 1.0f;
    BuildProjectionMatrix(&self->projection, GS_FIELD_WIDTH / (halfTan * aspect * CAMERA_PROJECTION_UNIT), PAL_GS_FIELD_HEIGHT / (halfTan * CAMERA_PROJECTION_UNIT), 0.0f, 0.0f, self->nearDistance, self->farDistance);
    ComputeCameraFogTerms(self, self->fogTerms, 1.0f);
    UpdateCameraMatrices(self);
}
