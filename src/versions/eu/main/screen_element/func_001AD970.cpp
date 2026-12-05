// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's SetElementModeFollowingFade: the mode change follows the screen fade (D_eu_0027F700,
// PAL's g_screenFade; D_eu_0027F270, g_worldLoadFlags; D_eu_00276448, g_activeStepSequence), and
// on a fade in announces the level through the copied caption (D_eu_00273978) with the entry of
// PAL's g_saveData (D_eu_002636F0); the cycling glyph element is D_eu_0027CFE8.
extern s32 D_eu_0027F700[];
extern s32 D_eu_0027F270;
extern GameProgress* D_eu_002636F0;
extern s32 D_eu_00276448;
extern PalCopiedTextCaption D_eu_00273978;
extern PalCyclingGlyphElement D_eu_0027CFE8;
void SetElementWideTextFromEntry(PalScreenElement* self, s32 episode, s32 level);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeFollowingFade(PalScreenElement* self, s32 mode)
{
    if (self->mode != mode) {
        // While the screen fades out, it keeps its mode (D_eu_0027F700[1] is g_screenFade.mode)
        if (D_eu_0027F700[1] == SCREEN_FADE_MODE_FADING_OUT) {
            if (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT || mode == SCREEN_ELEMENT_MODE_HIDDEN) {
                mode = self->mode;
            }
        }
        // While it fades in, the bars come up only for a new level, announcing the level's name
        if (D_eu_0027F700[1] == SCREEN_FADE_MODE_FADING_IN) {
            if ((u32)(mode - SCREEN_ELEMENT_MODE_SLIDING_IN) < 2) {     // sliding in or shown
                mode = SCREEN_ELEMENT_MODE_HIDDEN;
                if ((D_eu_0027F270 & WORLD_LOAD_FLAG_SAME_LEVEL) == 0) {
                    mode = SCREEN_ELEMENT_MODE_SHOWN;
                    if (D_eu_002636F0->episodeIndex != 0 && D_eu_00276448 == 0) {
                        PalCopiedTextCaption* caption = &D_eu_00273978;
                        caption->pending = 0;
                        caption->vt->setMode((ScreenElement*)caption, SCREEN_ELEMENT_MODE_HIDDEN);
                        SetElementWideTextFromEntry(caption, D_eu_002636F0->episodeIndex, D_eu_002636F0->levelIndex);
                        caption->announce = 1;
                        SetScreenElementHoldTime(caption, 0.0f);
                        caption->vt->setMode((ScreenElement*)caption, SCREEN_ELEMENT_MODE_SHOWN);
                    }
                }
            }
        }
        // Going away takes the announcement and the cycling glyph with it
        if (self->mode != mode && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            if (D_eu_00273978.announce != 0) {
                D_eu_00273978.vt->setMode((ScreenElement*)&D_eu_00273978, SCREEN_ELEMENT_MODE_HIDDEN);
            }
            if (D_eu_0027CFE8.flag != 0) {
                D_eu_0027CFE8.vt->setMode((ScreenElement*)&D_eu_0027CFE8, SCREEN_ELEMENT_MODE_HIDDEN);
            }
        }
    }
    SetScreenElementMode(self, mode);
}
