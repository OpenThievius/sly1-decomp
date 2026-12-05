// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the mode at 0x560 (US 0x250); fades the 0x105/0x495 group's items out or in when the mode goes to or from zero.
void SetScreenElementMode(PalScreenElement* self, s32 value);

void SetBinocucomScreenMode(PalBinocucomScreen* self, s32 value)
{
    if (value == self->mode) {
        return;
    }
    if (self->mode == 0) {
        AnimationPlayerGroup* g = (AnimationPlayerGroup*)FindFirstObjectById(g_currentWorld, 0x105, 0x495, 0);
        if (g != 0) {
            ListFrame it;
            ListWalkBegin::Of(&it, &g->players);
            AnimationPlayer* player;
            while ((player = ListWalkNextPlayer::Of(&it)) != 0) {
                SetAnimationPlayerSpeed(player, 0.0f);
            }
            g_activeListFrames = (ListFrame*)it.prev;
        }
    }
    if (value == 0) {
        AnimationPlayerGroup* g = (AnimationPlayerGroup*)FindFirstObjectById(g_currentWorld, 0x105, 0x495, 0);
        if (g != 0) {
            ListFrame it;
            ListWalkBegin::Of(&it, &g->players);
            AnimationPlayer* player;
            while ((player = ListWalkNextPlayer::Of(&it)) != 0) {
                SetAnimationPlayerSpeed(player, 1.0f);
            }
            g_activeListFrames = (ListFrame*)it.prev;
        }
    }
    SetScreenElementMode(self, value);
}
