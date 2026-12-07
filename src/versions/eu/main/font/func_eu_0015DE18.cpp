// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// The reader's position in characters: the bytes read for kind 0, half of them for kind 1, and 0
// for other kinds.
s32 GetTextReaderOffset(PalTextReader* self)
{
    switch (self->kind) {
    case 0:
        return self->cur - self->start;
    case 1:
        return (self->cur - self->start) >> 1;
    }
    return 0;
}
