// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// Puts back the hideout view (RestoreHideoutCamera in selection_menus.cpp). PAL: the caption's open
// flag is at 0x56C (US 0x25C).

void RestoreHideoutCamera(PalObjectScreenCaption* self)
{
    if (self->open != 0) {
        LookupObject* cameraObject = (LookupObject*)FindFirstObjectByIdMode4(g_currentWorld, HIDEOUT_CAMERA_OBJECT_ID, 0);
        if (cameraObject != 0) {
            PushObjectCameraController(cameraObject);
        }
    }
}
