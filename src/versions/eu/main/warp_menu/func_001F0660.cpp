// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: in g_mapScreenList the current page is at 0x570 and the pages at 0x574 (US 0x260, 0x264).

void StartWarpPage(WarpPage* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    if (g_saveData->episodeIndex) {
        PalWarpPageList* list = (PalWarpPageList*)&g_mapScreenList;
        ((PtrP*)&list->current)->v = self;
    }
    switch (self->id) {
    case 0x1C7: self->slot = 1; break;
    case 0x1C8: self->slot = 2; break;
    case 0x1C9: self->slot = 3; break;
    case 0x1C6: self->slot = 4; break;
    case 0x1CA: self->slot = 5; break;
    default: self->slot = g_saveData->episodeIndex; break;
    }
    ((PalWarpPageList*)&g_mapScreenList)->nodes[self->slot] = self;
}
