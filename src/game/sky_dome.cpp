// SPDX-License-Identifier: CC0-1.0
// The sky dome (SkyDome), which stays around the camera.
#include "common.h"
#include "sky_dome.h"
#include "camera.h"
#include "placed_object.h"
#include "functions/placed_object.h"
#include "functions/sky_dome.h"
#include "functions/camera.h"

// Starts the sky dome with its group always on, wherever the camera is.
void StartSkyDome(SkyDome* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
}

// Keeps the sky dome around the camera, at its own height unless it follows the camera's.
void UpdateSkyDome(SkyDome* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    Vec4 position = g_camera->position;
    if (self->followHeight == 0) {
        position.z = self->worldPos.z;
    }
    self->descriptor()->setPosition(self, &position);
}
