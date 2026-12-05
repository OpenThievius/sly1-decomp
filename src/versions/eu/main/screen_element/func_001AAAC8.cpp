// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: mode sits 784 (0x310) bytes further on than in US.
// Whether both elements are shown together: modes 1 or 2 with 1 or 2, or 3 with 3, or 2 with 3.
s32 AreScreenElementsTogether(PalScreenElement* a, PalScreenElement* b)
{
    s32 r = 0;
    s32 am = a->mode;
    if ((u32)(am - 1) < 2) { if ((u32)(b->mode - 1) < 2) goto yes; }
    if (am == 3) { if (b->mode == 3) goto yes; }
    if (b->mode == 3) { if (am == 2) goto yes; }
    goto done;
yes:
    r = 1;
done:
    return r;
}
