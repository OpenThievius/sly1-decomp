// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Moves the reader's cursor n characters (n bytes for kind 0, 2n for kind 1) and returns it; any
// other kind returns 1.
u8* AdvanceTextReader(PalTextReader* self, s32 n)
{
    u8* cursor = (u8*)1;
    switch (self->kind) {
    case 0:
        cursor = self->cur += n;
        break;
    case 1:
        cursor = self->cur += n * 2;
        break;
    }
    return cursor;
}
