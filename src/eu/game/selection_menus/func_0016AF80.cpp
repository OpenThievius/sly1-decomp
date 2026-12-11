// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Updates the two captions for the current choice (ShowHideoutCaptions in
// selection_menus.cpp). PAL: the names come from the text table (GetTextTableEntry ids 0x16,
// 0x18, 0x17), and the empty label and the done episode go through PAL-only
// SetScreenElementByteText and SetEpisodeSummaryWideText. The caption's announce flag is at +0x974
// (CopiedTextCaption).
const char* GetTextTableEntry(s32 id);
void SetScreenElementByteText(ScreenElement* self, const char* s);
void SetEpisodeSummaryWideText(ScreenElement* self, s32 episode);

void ShowHideoutCaptions(Hideout* self)
{
    s32 canStart = 0;
    StateWalker* walker = self->walkers[0].walker;

    // The name caption, once the walker has arrived.
    if (walker->currentEntry != walker->index) {
        SetScreenElementByteText(&g_copiedTextCaption, "");
    } else if (self->choice == CHOICE_MOVIES) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, GetTextTableEntry(0x16));
    } else {
        s32 flags = g_saveData->episodes[self->choice].flags;
        if (flags & EPISODE_FLAG_VISITED) {
            SetEpisodeSummaryWideText(&g_copiedTextCaption, self->choice);
        } else if (self->choice == self->walkerChoice) {
            g_copiedTextCaption.vt->setText(&g_copiedTextCaption, GetTextTableEntry(0x18));
        } else {
            canStart = 1;
            SetScreenElementByteText(&g_copiedTextCaption, "");
        }
    }

    SetScreenElementHoldTime((&g_copiedTextCaption), 0.0f);
    ((CopiedTextCaption*)&g_copiedTextCaption)->announce = 0;
    g_copiedTextCaption.vt->show(&g_copiedTextCaption);

    // The start prompt, for an episode that can be started.
    if (canStart != 0) {
        g_hideoutCaption.vt->setText(&g_hideoutCaption, GetTextTableEntry(0x17));
        g_hideoutCaption.vt->show(&g_hideoutCaption);
    } else {
        g_hideoutCaption.vt->hide(&g_hideoutCaption);
    }
}
