// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Only in PAL: stores a character at the reader's cursor, a byte or a halfword by the reader's kind.
void StoreTextReaderChar(PalTextReader* self, u16 ch)
{
    switch (self->kind) {
    case 0:
        *self->cur = (u8)ch;
        break;
    case 1:
        *(u16*)self->cur = ch;
        break;
    }
}
