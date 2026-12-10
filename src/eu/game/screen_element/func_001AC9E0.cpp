// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Returns 1 when AreScreenElementsTogether gives non-zero or a text is pending (0x570), 0 otherwise.
s32 AreScreenElementsTogether(PalScreenElement* a, PalScreenElement* b);

s32 AreElementsTogetherOrPending(PalPointerTextCaption* self, PalScreenElement* other)
{
    s32 result = 0;
    if (AreScreenElementsTogether(self, other) != 0 || self->pending != 0) {
        result = 1;
    }
    return result;
}
