// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// PAL: rewinds the reader, reads up to count characters (codes applied) and ends the text there
// with a PAL-only store that writes a byte or a halfword by the reader's kind.
s32 ReadTextCharAnyWidth(PalTextReader* self);
void StoreTextReaderChar(PalTextReader* self, u16 ch);
void RewindTextReader(PalTextReader* self);
void SeekTextReader(PalTextReader* self, s32 count)
{
    RewindTextReader(self);
    while (ReadTextCharAnyWidth(self) != 0) {
        if (count == 0) {
            break;
        }
        count--;
    }
    StoreTextReaderChar(self, 0);
}
