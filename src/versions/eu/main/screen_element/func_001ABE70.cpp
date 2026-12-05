// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitGauge (US InitGauge) with its fields moved: the font, the grid from the episode,
// the bar and letter places and the cell count. D_eu_002636F0 is PAL's g_saveData and
// D_eu_0027DB00 .. D_eu_0027DB0C are PAL's gauge bar constants.
extern GameProgress* D_eu_002636F0;
extern f32 D_eu_0027DB00;
extern f32 D_eu_0027DB04;
extern f32 D_eu_0027DB08;
extern f32 D_eu_0027DB0C;

void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);

// Starts the gauge's count from its episode's segments and returns the number of cells.
static inline s32 StartGaugeCount(PalGaugeBar* gauge)
{
    s32 cells = gauge->segmentCount * gauge->cellsPerSegment;
    gauge->segmentsLeft = gauge->segmentCount;
    gauge->cellsLeft = gauge->cellsPerSegment;
    return cells;
}

// Sets up the gauge element (its init slot): font 4 at scale 1, the number of segments and cells
// per segment by the current episode (the bar starts full in episodes 2 and 3, else rises to
// full), the bar's place from the gauge constants, and the element's size and the letter's place
// from the font: the icon above, then the letter centred below it.
void InitGauge(PalGaugeBar* self)
{
    s32 count = GAUGE_FONT;  // the font id, later the cell count
    SetupScreenElementText(self);
    self->font = GetFontById(count);
    self->scale = 1.0f;
    self->fillTarget = 1.0f;
    self->fill = 0.0f;
    switch (D_eu_002636F0->episodeIndex) {
    case 1:
        self->segmentCount = 4;
        self->cellsPerSegment = 1;
        break;
    case 4:
        self->segmentCount = 5;
        self->cellsPerSegment = 10;
        break;
    case 2:
        self->segmentCount = 3;
        self->cellsPerSegment = 1;
        self->fill = 1.0f;
        break;
    case 3:
        self->segmentCount = 4;
        self->cellsPerSegment = 1;
        self->fill = 1.0f;
        break;
    case 5:
        self->segmentCount = 4;
        self->cellsPerSegment = 5;
        break;
    default:
        return;
    }
    f32 scale = self->scale;
    self->barX = D_eu_0027DB00 * scale;
    self->barY = D_eu_0027DB04 * scale;
    self->barW = D_eu_0027DB08 * scale;
    self->barH = D_eu_0027DB0C * scale;
    PushFontScale(self->font, scale, scale);
    f32 lineHeight = (f32)self->font->height * self->font->sy;
    f32 iconWidth = self->font->Width(GAUGE_GLYPH_ICON);
    f32 letterHeight = (f32)self->font->height * self->font->sy;
    SetScreenElementSize(self, lineHeight, (iconWidth + letterHeight) + 5.0f);
    PopFontScale(self->font);
    self->changedAt = 0;
    count = StartGaugeCount(self);
    self->letterX = lineHeight * 0.5f;
    self->letterY = (iconWidth + 5.0f) + letterHeight * 0.5f;
    self->cellCount = count;
}
