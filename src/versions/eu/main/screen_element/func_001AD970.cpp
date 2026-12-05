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
void SetElementWideTextFromEntry(PalScreenElement* self, s32 level, s32 entry);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);
void SetScreenElementMode(PalScreenElement* self, s32 mode);

void SetElementModeFollowingFade(PalScreenElement* self, s32 st)
{
    if (self->mode != st) {
        // While the screen fades out, it keeps its mode
        if (D_eu_0027F700[1] == 1) {
            if (st == 3 || st == 0) {
                st = self->mode;
            }
        }
        // While it fades in, the bars come up only for a new level, announcing the level's name
        if (D_eu_0027F700[1] == 3) {
            if ((u32)(st - 1) < 2) {
                st = 0;
                if ((D_eu_0027F270 & 8) == 0) {
                    st = 2;
                    if (D_eu_002636F0->episodeIndex != 0 && D_eu_00276448 == 0) {
                        PalCopiedTextCaption* ui = &D_eu_00273978;
                        ui->pending = 0;
                        ui->vt->setMode((ScreenElement*)ui, 0);
                        SetElementWideTextFromEntry(ui, D_eu_002636F0->episodeIndex, D_eu_002636F0->levelIndex);
                        ui->announce = 1;
                        SetScreenElementHoldTime(ui, 0.0f);
                        ui->vt->setMode((ScreenElement*)ui, 2);
                    }
                }
            }
        }
        // Going away takes the announcement and the cycling glyph with it
        if (self->mode != st && st == 0) {
            if (D_eu_00273978.announce != 0) {
                D_eu_00273978.vt->setMode((ScreenElement*)&D_eu_00273978, 0);
            }
            if (D_eu_0027CFE8.flag != 0) {
                D_eu_0027CFE8.vt->setMode((ScreenElement*)&D_eu_0027CFE8, 0);
            }
        }
    }
    SetScreenElementMode(self, st);
}
