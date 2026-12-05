// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields 0x310 further on, the text goes to a local buffer handed to SubstituteScreenElementGlyphs
void SubstituteScreenElementGlyphs(PalScreenElement* self, u8* s);

// Builds the text of a counter caption from its kind (index) and the shown value: the value with
// its limit and a one-letter glyph suffix or prefix, a row of icons for kind 13, a percent for
// 36, and empty text where the kind does not apply; then substitutes glyph escapes.
void FormatCounterCaption(PalCounterCaption* self)
{
    char buf[0x200];
    switch (self->index) {
    // Lives
    case 3:
        FormatToStringBounded(buf, 0x200, "%c%d", 0x4C, self->shown);
        break;
    // Clue bottles found of the level's, the glyph changing once all are found
    case 4:
        if (*self->limit != 0) {
            FormatToStringBounded(buf, 0x200, "%d/%d%c", self->shown, *self->limit,
                          self->shown < *self->limit ? 0x3F : 0x21);
        } else {
            buf[0] = 0;
        }
        break;
    // Treasure keys of the episode, in episodes 1 to 4
    case 5:
        if ((u32)(g_saveData->episodeIndex - 1) < 4) {
            FormatToStringBounded(buf, 0x200, "%d%c", self->shown, 0x4B);
        } else {
            buf[0] = 0;
        }
        break;
    // Coins, where the world has them
    case 6:
        if (g_currentWorld->coinsEnabled != 0) {
            FormatToStringBounded(buf, 0x200, "%c%d", 0x43, self->shown);
        } else {
            buf[0] = 0;
        }
        break;
    case 7:
        FormatToStringBounded(buf, 0x200, "%d/%d%c", self->shown, *self->limit, 0x56);
        break;
    case 8:
        FormatToStringBounded(buf, 0x200, "%d/%d%c", self->shown, *self->limit, 0x4E);
        break;
    case 9:
        FormatToStringBounded(buf, 0x200, "%c%d/%d", 0x46, self->shown, *self->limit);
        break;
    case 10:
        FormatToStringBounded(buf, 0x200, "%c%d", 0x4E, self->shown);
        break;
    case 11:
        FormatToStringBounded(buf, 0x200, "%d/%d%c", self->shown, *self->limit, 0x56);
        break;
    case 28:
        FormatToStringBounded(buf, 0x200, "%d/%d%c", self->shown, g_pathFollowerTallyGoal, 0x56);
        break;
    case 29:
        FormatToStringBounded(buf, 0x200, "%c%d/%d", 0x4E, self->shown, g_pathFollowerTallyGoal);
        break;
    case 12:
        FormatToStringBounded(buf, 0x200, "%d/%d%c", self->shown, *self->limit, 0x64);
        break;
    // A row of five icons, filled up to the count
    case 13:
        FormatToStringBounded(buf, 0x200, "%c%c%c%c%c%c", 's',
                      self->shown >= 1 ? 'b' : 'm', self->shown >= 2 ? 'b' : 'm',
                      self->shown >= 3 ? 'b' : 'm', self->shown >= 4 ? 'b' : 'm',
                      self->shown >= 5 ? 'b' : 'm');
        break;
    case 14:
        FormatToStringBounded(buf, 0x200, "rstuv");
        break;
    case 15:
        FormatToStringBounded(buf, 0x200, "%c%d/5", 0x46, self->shown);
        break;
    // A percentage
    case 36:
        FormatToStringBounded(buf, 0x200, "%d%%", self->shown);
        break;
    }
    SubstituteScreenElementGlyphs(self, (u8*)buf);
}
