// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// If the caption is open, pushes the camera controller of object 0x4FD. PAL: the caption's open
// flag is at 0x56C (US 0x25C).

void RestoreSelectionCaptionCamera(PalObjectScreenCaption* self)
{
    if (self->open != 0) {
        LookupObject* p = (LookupObject*)FindFirstObjectByIdMode4(g_currentWorld, 0x4FD, 0);
        if (p != 0) {
            PushObjectCameraController(p);
        }
    }
}
