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

void SetBinocucomScreenOpen(PalBinocucomScreen* self, s32 on)
{
    EpisodeRewardMask in;
    void* arr[0x100];
    s32 n;
    if ((on != 0) != (self->open == 0)) return;
    if (self->sequence != 0 && ((StepSequence*)self->sequence)->state == 3) {
        if (on != 0) ResumeStreamVoice();
        else PauseStreamVoice();
    }
    self->open = on;
    self->reticlePalette = 0;
    if (on != 0) {
        self->vt->setMode((ScreenElement*)self, 2);
        GetEpisodeBlueprintsReward((u32*)&in);
        if (GetUsableVaultRewards() & in.mask) {
            if (GetUsableVaultRewards() & g_binocucomMarkerRewardMasks[self->savedMarkersOn]) ReleaseBinocucomMarkers(self, self->savedMarkersOn, 1);
        }
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            n = GatherObjectsById(g_currentWorld, 0x205, 0x82, 0, 0x100, arr);
            n = ClampBelow::Of(n, 0x100);
            if (n > 0) {
                void** p = arr;
                s32 i = n;
                do { i--; ResetTextPointToHalf((TextPointObject*)*p); p++; } while (i != 0);
            }
        }
    } else {
        self->vt->setMode((ScreenElement*)self, 0);
        self->savedMarkersOn = self->markersOn;
        ReleaseBinocucomMarkers(self, 0, 1);
    }
}
