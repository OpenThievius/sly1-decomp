// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sprite is at 0x58C (US 0x27C).

// Class slot SetupText of the arcs: makes the arc's sprite, a cone volume (class 0x51) in mode 1
// with the shared cone volume color, angles and levels and the arcs' range, kept out of the world
// until the arc shows it.
void CreateArcSprite(PalHeldItemSparkle* self)
{
    SetupScreenElementText((ScreenElement*)self);
    self->sprite = (ConeVolume*)CreateTypedRecord(CLASS_CONE_VOLUME, g_currentWorld, 0, 0x201, -1);
    SetConeVolumeMode(self->sprite, 1);
    SetConeVolumeColor(self->sprite, (Quad16*)&g_coneVolumeColor);
    SetConeVolumeFirstAngle(self->sprite, g_coneVolumeFirstAngle);
    SetConeVolumeSecondLevel(self->sprite, g_coneVolumeSecondLevel);
    SetConeVolumeSecondAngle(self->sprite, g_coneVolumeSecondAngle);
    SetConeVolumeThirdLevel(self->sprite, g_coneVolumeThirdLevel);
    SetConeVolumeThirdAngle(self->sprite, g_coneVolumeThirdAngle);
    SetConeVolumeRange(self->sprite, (U64P*)g_arcSpriteRange);
    SetConeVolumeValue(self->sprite, 1);
    self->sprite->desc->removeFromParent(self->sprite);
}
