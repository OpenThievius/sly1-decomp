// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the markers' fields are 0x28C later (markersOn at 0x5B4, markerCount at 0x5E0, the markers at 0x5E4).
void ReleaseBinocucomMarkers(PalBinocucomScreen* self, s32 markersOn, s32 removeNow)
{
    if (markersOn == self->markersOn) return;
    for (s32 i = 0; i < self->markerCount; i++) {
        if (removeNow != 0) {
            RemoveEffect((Effect*)self->markers[i].effect);
            FillMemory(self->arrowGlow, 0, sizeof(self->arrowGlow));
        } else {
            SetEffectPhase((Effect*)self->markers[i].effect, EFFECT_PHASE_FADE_OUT);
        }
    }
    self->markerCount = 0;
    self->lastMarkerTime = 0.0f;
    FillMemory(self->arrowWanted, 0, sizeof(self->arrowWanted));
    self->markersOn = markersOn;
}
