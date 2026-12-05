// SPDX-License-Identifier: CC0-1.0
// Rebuilds the camera's projection from its zoom, aspect, clip distances and fog. PAL: the
// projection's vertical scale is 256 (US 224).
void UpdateCameraProjection(Camera* self)
{
    f32 one = 1.0f;
    f32 halfTan = Tangent(self->zoom * 0.5f);
    f32 inverseZoom = one / self->zoom;
    f32 aspect = self->aspectScale;
    self->projectionScaleY = halfTan;
    self->projectionScaleX = halfTan * aspect;
    self->rangeScale = (one >? self->distanceScale * inverseZoom);
    // The near plane's corner distance: the tangent to the frustum's corner times the distance.
    self->nearClearance = halfTan * Fpu::Sqrt(aspect * aspect + one) * self->nearDistance + one;
    BuildProjectionMatrix(&self->projection, GS_FIELD_WIDTH / (halfTan * aspect * CAMERA_PROJECTION_UNIT), PAL_GS_FIELD_HEIGHT / (halfTan * CAMERA_PROJECTION_UNIT), 0.0f, 0.0f, self->nearDistance, self->farDistance);
    ComputeCameraFogTerms(self, self->fogTerms, one);
    UpdateCameraMatrices(self);
}
