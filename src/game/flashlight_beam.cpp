// SPDX-License-Identifier: CC0-1.0
// The flashlight beam (flashlight_beam.h): the volume its light fills, which grows and shrinks, and
// whether a point is in it.
#include "common.h"
#include "vu0.h"
#include "shapes.h"
#include "flashlight_beam.h"
#include "camera.h"
#include "functions/matrix.h"
#include "functions/volume_tree.h"
#include "functions/placed_object.h"
#include "functions/math_helpers.h"
#include "functions/flashlight_beam.h"
#include "functions/game_clock.h"
#include "functions/render_frame.h"

// Initializer of the flashlight beam: full size, growing or shrinking by 1 a second.
void InitFlashlightBeam(FlashlightBeam* self)
{
    InitPlacedObject(self);
    self->targetScale = 1.0f;
    self->currentScale = 1.0f;
    self->scaleRamp.Set(1.0f, 0.2f, 0.1f);
}

// The flashlight beam's load method, which reads the volume the beam lights.
void LoadFlashlightBeam(FlashlightBeam* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadVolumeTree(stream, &self->planeCount, &self->planes, &self->nodeCount, &self->nodes);
}

// The flashlight beam's update method: eases its scale toward the target.
void UpdateFlashlightBeam(FlashlightBeam* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    self->currentScale = ApproachValueWithRamp(self->currentScale, self->targetScale, g_gameClock.dt, &self->scaleRamp, NULL);
}

// The flashlight beam's draw method: draws it at its scale.
void DrawFlashlightBeam(FlashlightBeam* self, Camera* camera, FadedTransform* transform)
{
    Mat4A scale;
    BuildUniformScaleAboutPoint(NULL, &scale, self->currentScale);
    FadedTransform scaled;
    BuildPlacedObjectTransform(self, transform, &scaled);
    scaled.matrix = MultiplyMatrices(scaled.matrix, scale);
    DrawPlacedObject(self, camera, &scaled);
}

// Whether a point of the world is in the beam.
s32 IsPointInFlashlightBeam(FlashlightBeam* self, const Vec4* point)
{
    Vec4 localPoint;
    if (self->currentScale < 0.0001f) {
        return 0;
    }
    TransformPointBetweenFrames(NULL, self, point, &localPoint);
    Vu0::Q(localPoint) = Vu0::MulX(Vu0::Q(localPoint), Vu0::Scalar(1.0f / self->currentScale));
    return IsPointInsideFaceTree(self->nodes, &localPoint);
}
