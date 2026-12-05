// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// The character i places from the reader's cursor: a byte for kind 0, a halfword for kind 1, 0
// otherwise.
s32 PeekTextReaderChar(PalTextReader* self, s32 i)
{
    switch (self->kind) {
    case 0:
        return self->cur[i];
    case 1:
        return ((u16*)self->cur)[i];
    }
    return 0;
}
