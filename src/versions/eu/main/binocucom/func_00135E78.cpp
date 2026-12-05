// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the markers' fields are 0x28C later (markersOn at 0x5B4, markerCount at 0x5E0, effectView at 0x5E8).
void ReleaseBinocucomMarkers(PalBinocucomScreen* self, s32 state, s32 flag)
{
    if (state == self->markersOn) return;
    s32 i = 0;
    s32* arrows = self->arrowWanted;
    if (self->markerCount > 0) {
        BinocucomMarkerEffect* e = self->effectView.slots;
        do {
            if (flag != 0) {
                RemoveEffect((Effect*)e->effect);
                FillMemory(self->arrowGlow, 0, 16);
            } else {
                SetEffectPhase((Effect*)e->effect, 2);
            }
            i++;
            e++;
        } while (i < self->markerCount);
    }
    self->markerCount = 0;
    self->lastMarkerTime = 0;
    FillMemory(arrows, 0, 16);
    self->markersOn = state;
}
