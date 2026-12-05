// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL's own definition: announces the pending warp entry through the copied-text caption (its fields 0x310
// later than US's, PalCopiedTextCaption) and restores the entry's pose.

void AnnouncePendingWarpEntry(WarpPage* self)
{
    if (g_pendingWarpEntry == -1) return;
    SetScreenElementHoldTime(&g_letterboxElement, ((g_saveData->episodeIndex << 8) | g_saveData->levelIndex) == 4 ? 0.5f : 2.0f);
    g_letterboxElement.vt->setMode(&g_letterboxElement, 2);
    PalCopiedTextCaption* e = (PalCopiedTextCaption*)&g_copiedTextCaption;
    e->pending = 0;
    e->vt->setMode((ScreenElement*)e, 0);
    SetElementTextFromEntry((ScreenElement*)e, g_saveData->episodeIndex, g_saveData->levelIndex);
    e->announce = 1;
    SetScreenElementHoldTime((ScreenElement*)e, 0.0f);
    e->vt->setMode((ScreenElement*)e, 2);
    Animation* sl = self->entries[g_pendingWarpEntry].animation;
    if (sl != 0) {
        f32 f = 0.0f;
        if (g_pendingWarpEntryAtEnd == 0) f = sl->length;
        ReplaceAnimationPlayer(sl, self, 0, (AnimationPlayer**)&self->entryPlayer, f, 0.0f);
    }
    if (self->closeAnimation != 0) {
        for (s32 i = 0; i < self->closeAnimation->startCount; i++) {
            AnimEvent* en = &self->closeAnimation->startList[i];
            if (en->kind == 10) {
                BaseObject* n = FindFirstObjectById(self->world, 0x104, en->firstArg.i, self);
                if (n != 0) n->desc->addToParent(n);
            }
        }
    }
    g_pendingWarpEntry = -1;
}
