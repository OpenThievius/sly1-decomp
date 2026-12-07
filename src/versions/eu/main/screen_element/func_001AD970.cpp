// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementModeFollowingFade: the mode change follows the screen fade, and on a fade in
// announces the level through the copied caption with the entry of g_saveData; the copied caption
// and the cycling glyph element are read in PAL's layout.
void SetElementWideTextFromEntry(PalScreenElement* self, s32 episode, s32 level);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeFollowingFade(PalScreenElement* self, s32 mode)
{
    if (self->mode != mode) {
        // While the screen fades out, it keeps its mode
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT) {
            if (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT || mode == SCREEN_ELEMENT_MODE_HIDDEN) {
                mode = self->mode;
            }
        }
        // While it fades in, the bars come up only for a new level, announcing the level's name
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_IN) {
            if ((u32)(mode - SCREEN_ELEMENT_MODE_SLIDING_IN) < 2) {     // sliding in or shown
                mode = SCREEN_ELEMENT_MODE_HIDDEN;
                if ((g_worldLoadFlags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0) {
                    mode = SCREEN_ELEMENT_MODE_SHOWN;
                    if (g_saveData->episodeIndex != 0 && g_activeStepSequence == 0) {
                        PalCopiedTextCaption* caption = (PalCopiedTextCaption*)&g_copiedTextCaption;
                        caption->pending = 0;
                        caption->vt->setMode((ScreenElement*)caption, SCREEN_ELEMENT_MODE_HIDDEN);
                        SetElementWideTextFromEntry(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
                        caption->announce = 1;
                        SetScreenElementHoldTime(caption, 0.0f);
                        caption->vt->setMode((ScreenElement*)caption, SCREEN_ELEMENT_MODE_SHOWN);
                    }
                }
            }
        }
        // Going away takes the announcement and the cycling glyph with it
        if (self->mode != mode && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            PalCopiedTextCaption* announcement = (PalCopiedTextCaption*)&g_copiedTextCaption;
            if (announcement->announce != 0) {
                announcement->vt->setMode((ScreenElement*)announcement, SCREEN_ELEMENT_MODE_HIDDEN);
            }
            PalCyclingGlyphElement* cyclingGlyph = (PalCyclingGlyphElement*)&g_cyclingGlyphElement;
            if (cyclingGlyph->flag != 0) {
                cyclingGlyph->vt->setMode((ScreenElement*)cyclingGlyph, SCREEN_ELEMENT_MODE_HIDDEN);
            }
        }
    }
    SetScreenElementMode(self, mode);
}
