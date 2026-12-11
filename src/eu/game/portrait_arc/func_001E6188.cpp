// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the light is at 0x58C (US 0x27C).

// Class slot SetupText of the arcs: makes the arc's light, a cone volume (class 0x51) in mode 1
// with the shared cone volume color, angles and levels and the arcs' range, kept out of the world
// until the arc shows it.
void CreateArcLight(PalPortraitArc* self)
{
    SetupScreenElementText((ScreenElement*)self);
    self->light = (ConeVolume*)CreateTypedRecord(CLASS_CONE_VOLUME, g_currentWorld, 0, 0x201, -1);
    SetConeVolumeMode(self->light, 1);
    SetConeVolumeColor(self->light, (Quad16*)&g_coneVolumeColor);
    SetConeVolumeFirstAngle(self->light, g_coneVolumeFirstAngle);
    SetConeVolumeSecondLevel(self->light, g_coneVolumeSecondLevel);
    SetConeVolumeSecondAngle(self->light, g_coneVolumeSecondAngle);
    SetConeVolumeThirdLevel(self->light, g_coneVolumeThirdLevel);
    SetConeVolumeThirdAngle(self->light, g_coneVolumeThirdAngle);
    SetConeVolumeRange(self->light, (U64P*)g_arcLightRange);
    SetConeVolumeValue(self->light, 1);
    self->light->desc->removeFromParent(self->light);
}
