// SPDX-License-Identifier: CC0-1.0
// Rebuilds the camera's projection from its zoom, aspect, clip distances and fog. PAL: the
// projection's vertical scale is 256 (US 224).
void UpdateCameraProjection(Camera* self)
{
    f32 one = 1.0f;
    f32 t = Tangent(self->zoom * 0.5f);
    f32 inv = one / self->zoom;
    f32 w = self->aspectScale;
    self->projectionScaleY = t;
    self->projectionScaleX = t * w;
    f32 d = w * w + one;
    self->rangeScale = (one >? self->distanceScale * inv);
    f32 q = t * Fpu::Sqrt(d);
    self->nearClearance = q * self->nearDistance + one;
    BuildProjectionMatrix(&self->projection, 640.0f / (t * w * 4096.0f), 256.0f / (t * 4096.0f), 0.0f, 0.0f, self->nearDistance, self->farDistance);
    ComputeCameraFogTerms(self, self->fogTerms, one);
    UpdateCameraMatrices(self);
}
