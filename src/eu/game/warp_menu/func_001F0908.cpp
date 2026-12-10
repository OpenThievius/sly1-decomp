// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL's own definition: announces the pending warp entry through the copied-text caption (its fields 0x310
// later than US's, PalCopiedTextCaption) and restores the entry's pose.

void AnnouncePendingWarpEntry(WarpPage* self)
{
    if (g_pendingWarpEntry == -1) return;
    // The letterbox (shorter in the hideout, level 4 of episode 0) and the level's title caption.
    SetScreenElementHoldTime(&g_letterboxElement, ((g_saveData->episodeIndex << 8) | g_saveData->levelIndex) == 4 ? 0.5f : 2.0f);
    g_letterboxElement.vt->setMode(&g_letterboxElement, 2);
    PalCopiedTextCaption* caption = (PalCopiedTextCaption*)&g_copiedTextCaption;
    caption->pending = 0;
    caption->vt->setMode((ScreenElement*)caption, 0);
    SetElementTextFromEntry((ScreenElement*)caption, g_saveData->episodeIndex, g_saveData->levelIndex);
    caption->announce = 1;
    SetScreenElementHoldTime((ScreenElement*)caption, 0.0f);
    caption->vt->setMode((ScreenElement*)caption, 2);
    // Play the entry's animation, forward or back from its end, and wake what its close starts.
    Animation* animation = self->entries[g_pendingWarpEntry].animation;
    if (animation != 0) {
        f32 startTime = 0.0f;
        if (g_pendingWarpEntryAtEnd == 0) startTime = animation->length;
        ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, startTime, 0.0f);
    }
    if (self->closeAnimation != 0) {
        for (s32 i = 0; i < self->closeAnimation->startCount; i++) {
            AnimEvent* event = &self->closeAnimation->startList[i];
            if (event->kind == 10) {
                BaseObject* object = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self);
                if (object != 0) object->desc->addToParent(object);
            }
        }
    }
    g_pendingWarpEntry = -1;
}
