// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: bankState is at 0x5B4 (US 0x328).
extern const f32 D_00249CFC;  // the FLT_MAX US writes as a literal, at its PAL address

void ReleasePanelEntries(PalCaptionBox* self, s32 state, s32 flag);
void CollectPanelEntriesOfClass(PalCaptionBox* self, s32 kind, void* readPosition, void* effectParams, s32 limit, s32 effectObject, f32 range);

void RefreshPanelEntries(PalCaptionBox* self, PadRecord* pad)
{
    LevelBit flag;
    GetEpisodeBlueprintsReward((u32*)&flag);
    if ((GetUsableVaultRewards() & flag.v) == 0) {
        ReleasePanelEntries(self, 0, 1);
        return;
    }
    ReleasePanelEntries(self, 1, 0);
    if (self->bankState == 1) {
        f32 k = D_00249CFC;
        World* world = g_currentWorld;
        CollectPanelEntriesOfClass(self, 0x2E, func_00135E20 + 0x10, func_00135E40 + 8, 5, (s32)world->keyedObjects[23], k);
        CollectPanelEntriesOfClass(self, 0x21, func_00135E20 + 0x10, func_00135E40 + 8, 5, (s32)(g_currentWorld)->keyedObjects[27], k);
    }
}
