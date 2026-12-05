// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: in g_mapScreenList the current page is at 0x570 and the pages at 0x574 (US 0x260, 0x264).

void StartWarpPage(WarpPage* o)
{
    StartPlacedObject(o);
    o->flags = (o->flags & ~(3UL << 40)) | (1UL << 40);
    if (g_saveData->episodeIndex) {
        u8* t = (u8*)&g_mapScreenList;
        ((PtrP*)&((PalWarpPageList*)t)->current)->v = o;
    }
    switch (o->id) {
    case 0x1C7: o->slot = 1; break;
    case 0x1C8: o->slot = 2; break;
    case 0x1C9: o->slot = 3; break;
    case 0x1C6: o->slot = 4; break;
    case 0x1CA: o->slot = 5; break;
    default: o->slot = g_saveData->episodeIndex; break;
    }
    ((PalWarpPageList*)&g_mapScreenList)->nodes[o->slot] = o;
}
