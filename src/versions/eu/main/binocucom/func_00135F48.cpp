// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: markersOn is at 0x5B4 (US 0x328).
extern const f32 D_00249CFC;  // the FLT_MAX US writes as a literal, at its PAL address

void ReleaseBinocucomMarkers(PalBinocucomScreen* self, s32 state, s32 flag);
void UpdateBinocucomMarkersOfKind(PalBinocucomScreen* self, s32 kind, void* readPosition, void* effectParams, s32 limit, s32 effectObject, f32 range);

void UpdateBinocucomMarkers(PalBinocucomScreen* self, PadRecord* pad)
{
    EpisodeRewardMask flag;
    GetEpisodeBlueprintsReward((u32*)&flag);
    if ((GetUsableVaultRewards() & flag.mask) == 0) {
        ReleaseBinocucomMarkers(self, 0, 1);
        return;
    }
    ReleaseBinocucomMarkers(self, 1, 0);
    if (self->markersOn == 1) {
        f32 k = D_00249CFC;
        World* world = g_currentWorld;
        UpdateBinocucomMarkersOfKind(self, 0x2E, func_00135E20 + 0x10, func_00135E40 + 8, 5, (s32)world->keyedObjects[23], k);
        UpdateBinocucomMarkersOfKind(self, 0x21, func_00135E20 + 0x10, func_00135E40 + 8, 5, (s32)(g_currentWorld)->keyedObjects[27], k);
    }
}
