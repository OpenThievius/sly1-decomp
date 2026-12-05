// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the fields sit later (open 0x56C, reticlePalette 0x5AC, sequence 0x5B0, markersOn 0x5B4, savedMarkersOn
// 0x5B8); toggles the menu state and its callbacks.
struct TextPointObject;

void ResumeStreamVoice(void);
void PauseStreamVoice(void);
s32 GetUsableVaultRewards(void);
void ReleaseBinocucomMarkers(PalBinocucomScreen* self, s32 state, s32 flag);
void ResetTextPointToHalf(TextPointObject* self);

void SetBinocucomScreenOpen(PalBinocucomScreen* self, s32 open)
{
    EpisodeRewardMask blueprints;
    void* textPoints[MAX_TEXT_POINTS];
    s32 count;
    if ((open != 0) != (self->open == 0)) return;
    if (self->sequence != 0 && ((StepSequence*)self->sequence)->state == SEQUENCE_STATE_RUNNING) {
        if (open != 0) ResumeStreamVoice();
        else PauseStreamVoice();
    }
    self->open = open;
    self->reticlePalette = 0;
    if (open != 0) {
        self->vt->setMode((ScreenElement*)self, 2);
        GetEpisodeBlueprintsReward((u32*)&blueprints);
        if (GetUsableVaultRewards() & blueprints.mask) {
            if (GetUsableVaultRewards() & g_binocucomMarkerRewardMasks[self->savedMarkersOn]) {
                ReleaseBinocucomMarkers(self, self->savedMarkersOn, 1);
            }
        }
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_WORLD, CLASS_TEXT_POINT_OBJECT, 0, MAX_TEXT_POINTS, textPoints);
            count = ClampBelow::Of(count, MAX_TEXT_POINTS);
            for (s32 i = 0; i < count; i++) {
                ResetTextPointToHalf((TextPointObject*)textPoints[i]);
            }
        }
    } else {
        self->vt->setMode((ScreenElement*)self, 0);
        self->savedMarkersOn = self->markersOn;
        ReleaseBinocucomMarkers(self, 0, 1);
    }
}
