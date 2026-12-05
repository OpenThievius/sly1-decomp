// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the sprite is at 0x58C (US 0x27C).

// Creates the arc's sprite: a cone volume object (class 0x51) in mode 1 with the global cone volume
// colour, angles and levels and the arc's own range.
void CreateArcSprite(PalHeldItemSparkle* self)
{
    SetupScreenElementText((ScreenElement*)self);
    self->sprite = CreateTypedRecord(0x51, g_currentWorld, 0, 0x201, -1);
    SetConeVolumeMode((ConeVolume*)self->sprite, 1);
    SetConeVolumeColor((ConeVolume*)self->sprite, (Quad16*)g_coneVolumeColor);
    SetConeVolumeFirstAngle((ConeVolume*)self->sprite, g_coneVolumeFirstAngle);
    SetConeVolumeSecondLevel((ConeVolume*)self->sprite, g_coneVolumeSecondLevel);
    SetConeVolumeSecondAngle((ConeVolume*)self->sprite, g_coneVolumeSecondAngle);
    SetConeVolumeThirdLevel((ConeVolume*)self->sprite, g_coneVolumeThirdLevel);
    SetConeVolumeThirdAngle((ConeVolume*)self->sprite, g_coneVolumeThirdAngle);
    SetConeVolumeRange((ConeVolume*)self->sprite, (U64P*)g_arcSpriteRange);
    SetConeVolumeValue((ConeVolume*)self->sprite, 1);
    ((ConeSprite*)self->sprite)->vtbl[7](self->sprite);
}
