// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitGauge (US func_001ABE70) with its fields moved: the font, the grid from the episode,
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
static inline s32 StartGaugeCount(PalGaugeBar* g)
{
    s32 cells = g->segmentCount * g->cellsPerSegment;
    g->segmentsLeft = g->segmentCount;
    g->cellsLeft = g->cellsPerSegment;
    return cells;
}

void InitGauge(PalGaugeBar* self)
{
    s32 n = 4;
    SetupScreenElementText(self);
    self->font = GetFontById(n);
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
    f32 t = self->scale;
    self->barX = D_eu_0027DB00 * t;
    self->barY = D_eu_0027DB04 * t;
    self->barW = D_eu_0027DB08 * t;
    self->barH = D_eu_0027DB0C * t;
    PushFontScale(self->font, t, t);
    f32 h = (f32)self->font->height * self->font->sy;
    f32 w = self->font->Width(0x7A);
    f32 h2 = (f32)self->font->height * self->font->sy;
    SetScreenElementSize(self, h, (w + h2) + 5.0f);
    PopFontScale(self->font);
    self->changedAt = 0;
    n = StartGaugeCount(self);
    self->letterX = h * 0.5f;
    self->letterY = (w + 5.0f) + h2 * 0.5f;
    self->cellCount = n;
}
