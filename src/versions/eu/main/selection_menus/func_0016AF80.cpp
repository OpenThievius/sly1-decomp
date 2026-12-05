// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the names come from a text table (func_eu_001DDAB0 ids 0x16, 0x18, 0x17), and the empty label and the flagged case go through PAL-only func_eu_001AB238 (with PAL's own empty string D_eu_0024CC20) and func_eu_001ADF10. The caption's announce flag is at +0x974 (PalCopiedTextCaption).
const char* GetTextTableEntry(s32 id);
void SetScreenElementByteText(void* self, const char* s);
void SetEpisodeSummaryWideText(void* self);
extern char D_eu_0024CC20[];

void ShowCurrentObjectCaptions(CurrentPlacedObject* self)
{
    s32 canStart = 0;
    StateWalker* walker = self->walkers[0].walker;

    if (walker->currentEntry != walker->index) {
        SetScreenElementByteText((&g_copiedTextCaption), D_eu_0024CC20);
    } else if (self->choice == 0) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, GetTextTableEntry(0x16));
    } else {
        s32 flags = g_saveData->episodes[self->choice].flags;
        if (flags & 1) {
            SetEpisodeSummaryWideText((&g_copiedTextCaption));
        } else if (self->choice == self->walkerChoice) {
            g_copiedTextCaption.vt->setText(&g_copiedTextCaption, GetTextTableEntry(0x18));
        } else {
            canStart = 1;
            SetScreenElementByteText((&g_copiedTextCaption), D_eu_0024CC20);
        }
    }

    SetScreenElementHoldTime((&g_copiedTextCaption), 0.0f);
    ((PalCopiedTextCaption*)&g_copiedTextCaption)->announce = 0;
    g_copiedTextCaption.vt->show(&g_copiedTextCaption);

    if (canStart != 0) {
        g_selectionCaption.vt->setText(&g_selectionCaption, GetTextTableEntry(0x17));
        g_selectionCaption.vt->show(&g_selectionCaption);
    } else {
        g_selectionCaption.vt->hide(&g_selectionCaption);
    }
}
