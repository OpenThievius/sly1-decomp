// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: markersOn is at 0x5B4 (US 0x328).
extern const f32 D_00249CFC;  // the largest float, which US writes as a literal, at its PAL address

void ReleaseBinocucomMarkers(PalBinocucomScreen* self, s32 markersOn, s32 removeNow);
void UpdateBinocucomMarkersOfKind(PalBinocucomScreen* self, s32 kind, MarkerPositionReader readPosition, MarkerPointsReader readPoints, s32 limit, BaseObject* markerObject, f32 range);

void UpdateBinocucomMarkers(PalBinocucomScreen* self, PadRecord* pad)
{
    EpisodeRewardMask blueprints;
    GetEpisodeBlueprintsReward((u32*)&blueprints);
    if ((GetUsableVaultRewards() & blueprints.mask) == 0) {
        ReleaseBinocucomMarkers(self, 0, 1);
        return;
    }
    ReleaseBinocucomMarkers(self, 1, 0);
    if (self->markersOn == 1) {
        f32 anyDistance = D_00249CFC;
        World* world = g_currentWorld;
        UpdateBinocucomMarkersOfKind(self, CLASS_CLUE_BOTTLE, (MarkerPositionReader)ReadMarkerTargetPosition, (MarkerPointsReader)ReadMarkerEffectPoint,
                                     MARKERS_PER_KIND, world->keyedObjects[KEYED_CLUE_BOTTLE_MARKER], anyDistance);
        UpdateBinocucomMarkersOfKind(self, CLASS_PLAYER_FLAGGED_COLLIDER, (MarkerPositionReader)ReadMarkerTargetPosition, (MarkerPointsReader)ReadMarkerEffectPoint,
                                     MARKERS_PER_KIND, g_currentWorld->keyedObjects[KEYED_BREAKABLE_MARKER], anyDistance);
    }
}
