// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// PAL: rewinds the reader, reads up to n characters (codes applied) and ends the text there with a
// PAL-only store that writes a byte or a halfword by the reader's kind.
s32 ReadTextCharAnyWidth(PalTextReader* self);
void StoreTextReaderChar(PalTextReader* self, u16 ch);
void RewindTextReader(PalTextReader* self);
void SeekTextReader(PalTextReader* self, s32 n)
{
    RewindTextReader(self);
    while (ReadTextCharAnyWidth(self) != 0) {
        if (n == 0) {
            break;
        }
        n--;
    }
    StoreTextReaderChar(self, 0);
}
