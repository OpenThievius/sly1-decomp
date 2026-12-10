// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields 0x310 further on, the text goes to a local buffer handed to SubstituteScreenElementGlyphs
void SubstituteScreenElementGlyphs(PalScreenElement* self, u8* s);

// Builds the text of a counter caption from its kind (index) and the shown value: the value with
// its limit and a one-letter glyph suffix or prefix, a row of icons for kind 13, a percent for
// 36, and empty text where the kind does not apply; then substitutes glyph escapes.
void FormatCounterCaption(PalCounterCaption* self)
{
    char text[0x200];
    switch (self->index) {
    case SCREEN_ELEMENT_LIVES:
        FormatToStringBounded(text, 0x200, "%c%d", COUNTER_GLYPH_LIFE, self->shown);
        break;
    // Clue bottles found of the level's, the icon changing once all are found
    case SCREEN_ELEMENT_CLUE_BOTTLES:
        if (*self->limit != 0) {
            FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, *self->limit,
                          self->shown < *self->limit ? COUNTER_GLYPH_CLUE_BOTTLE : COUNTER_GLYPH_ALL_CLUE_BOTTLES);
        } else {
            text[0] = 0;
        }
        break;
    // Treasure keys of the episode, in episodes 1 to 4
    case SCREEN_ELEMENT_KEYS:
        if ((u32)(g_saveData->episodeIndex - 1) < 4) {
            FormatToStringBounded(text, 0x200, "%d%c", self->shown, COUNTER_GLYPH_KEY);
        } else {
            text[0] = 0;
        }
        break;
    // Coins, where the world has them
    case SCREEN_ELEMENT_COINS:
        if (g_currentWorld->coinsEnabled != 0) {
            FormatToStringBounded(text, 0x200, "%c%d", COUNTER_GLYPH_COIN, self->shown);
        } else {
            text[0] = 0;
        }
        break;
    case SCREEN_ELEMENT_PAIR_CONTROLLER_COUNT:
        FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, *self->limit, 'V');
        break;
    case SCREEN_ELEMENT_MINIGAME_COUNT:
        FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, *self->limit, 'N');
        break;
    case SCREEN_ELEMENT_RACE_LAP:
        FormatToStringBounded(text, 0x200, "%c%d/%d", 'F', self->shown, *self->limit);
        break;
    case SCREEN_ELEMENT_NITRO_COUNT:
        FormatToStringBounded(text, 0x200, "%c%d", 'N', self->shown);
        break;
    case SCREEN_ELEMENT_RACE_PLACE:
        FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, *self->limit, 'V');
        break;
    // The two tallies count to the path followers' goal
    case SCREEN_ELEMENT_FIRST_TALLY:
        FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, g_pathFollowerTallyGoal, 'V');
        break;
    case SCREEN_ELEMENT_SECOND_TALLY:
        FormatToStringBounded(text, 0x200, "%c%d/%d", 'N', self->shown, g_pathFollowerTallyGoal);
        break;
    case SCREEN_ELEMENT_HIT_COUNT_A:
        FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, *self->limit, 'd');
        break;
    // A row of five pips after its icon, filled up to the count
    case SCREEN_ELEMENT_HIT_COUNT_B:
        FormatToStringBounded(text, 0x200, "%c%c%c%c%c%c", 's',
                      self->shown >= 1 ? 'b' : 'm', self->shown >= 2 ? 'b' : 'm',
                      self->shown >= 3 ? 'b' : 'm', self->shown >= 4 ? 'b' : 'm',
                      self->shown >= 5 ? 'b' : 'm');
        break;
    // [inference] never reached: index 14 is the gauge bar, not a counter caption
    case SCREEN_ELEMENT_GAUGE_BAR:
        FormatToStringBounded(text, 0x200, "rstuv");
        break;
    case SCREEN_ELEMENT_SWAMP_SKIFF_FUEL:
        FormatToStringBounded(text, 0x200, "%c%d/5", 'F', self->shown);
        break;
    case SCREEN_ELEMENT_COMPLETION_PERCENT:
        FormatToStringBounded(text, 0x200, "%d%%", self->shown);
        break;
    }
    SubstituteScreenElementGlyphs(self, (u8*)text);
}
