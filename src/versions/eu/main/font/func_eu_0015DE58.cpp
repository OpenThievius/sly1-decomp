// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// The length of the reader's text in characters, by its kind; 0 for other kinds.
extern "C" s32 GetStringLength(const char* s);
s32 GetWideStringLength(void* text);

s32 GetTextReaderLength(PalTextReader* self)
{
    switch (self->kind) {
    case 0:
        return GetStringLength((const char*)self->start);
    case 1:
        return GetWideStringLength(self->start);
    }
    return 0;
}
