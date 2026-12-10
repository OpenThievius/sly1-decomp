// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL has no sound-slot setup nor the virtual call, and its fields sit at 0x518, 0x570 and 0x574.

void InitWarpMenu(PalWarpPageList* self)
{
    SetupScreenElementText((ScreenElement*)self);
    SetScreenElementHoldTime((ScreenElement*)self, 0.0f);
    SetScreenElementScale((ScreenElement*)self, 0.6f);
    self->color = 0xDF7F7F7F;
    self->current = 0;
    FillMemory(&self->nodes, 0, sizeof(self->nodes));
}
