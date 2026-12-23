// SPDX-License-Identifier: CC0-1.0
// The camera shots (camera_shot.h): places in a level the camera looks at something from.
#include "common.h"
#include "camera.h"
#include "camera_shot.h"
#include "class_id.h"
#include "object_finder.h"
#include "functions/camera.h"
#include "functions/object_finder.h"
#include "functions/camera_shot.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"

void InitCameraShot(CameraShot* self)
{
    InitPlacedObject(self);
    self->lookTargetId = OBJECT_ID_NONE;
}

void StartCameraShot(CameraShot* self)
{
    StartPlacedObject(self);
    if (self->lookTargetId != OBJECT_ID_NONE) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                self->lookTargetId, self);
        if (found) {
            if (found->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                self->lookObject = (PlacedObject*)found;
            } else if (IsObjectOfKind(found, CLASS_POINT_OBJECT)) {
                self->lookPoint = found;
            }
        }
    }
}

void StartCameraShotView(CameraShot* self)
{
    if (!self->cameraPushed) {
        PushCameraController(g_camera, CAMERA_PRIORITY_SHOT, &g_camera->shotController, NULL, self);
        self->cameraPushed = 1;
    }
}

void StopCameraShotView(CameraShot* self)
{
    if (self->cameraPushed) {
        RemoveCameraControllers(g_camera, CAMERA_MATCH_PRIORITY | CAMERA_MATCH_CONTROLLER | CAMERA_MATCH_ARGUMENT,
                                CAMERA_PRIORITY_SHOT, &g_camera->shotController, NULL, self);
        self->cameraPushed = 0;
    }
}
