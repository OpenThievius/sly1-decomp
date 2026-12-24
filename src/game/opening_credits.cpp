// SPDX-License-Identifier: CC0-1.0
// The opening credits (g_openingCredits): the lines of text the opening scene in Paris posts over
// its picture.
#include "common.h"
#include "opening_credits.h"
#include "screen_element.h"
#include "element_stack.h"
#include "font.h"
#include "functions/world.h"
#include "functions/class_descriptors.h"
#include "functions/element_stack.h"
#include "functions/game_clock.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "scalar_math.h"

// The shortest time a line holds: one frame.
#ifdef VERSION_EU
#define OPENING_CREDITS_MIN_HOLD (1.0f / 50.0f)
#else
#define OPENING_CREDITS_MIN_HOLD (1.0f / 60.0f)
#endif

// The scale of the lines' text.
#ifdef VERSION_EU
#define OPENING_CREDITS_TEXT_SCALE 0.5f
#else
#define OPENING_CREDITS_TEXT_SCALE 0.8f
#endif
// The seconds a line takes to slide in, and to slide out.
#define OPENING_CREDITS_SLIDE_TIME 1.0f

// Initializes the element and its four lines, each a framed caption.
void InitOpeningCredits(OpeningCredits* self, s32 index)
{
    InitScreenElement(self, SCREEN_ELEMENT_OPENING_CREDITS);
    for (u32 i = 0; i < OPENING_CREDITS_LINE_COUNT; i++) {
        FramedCaption* line = &self->lineCaptions[i];
        line->vt = &g_framedCaptionMethods;
        line->vt->init(line, SCREEN_ELEMENT_BUTTON_HINT);
    }
}

// Sets up the four lines: no frame, smaller than the default text, a second to slide in and out.
void SetupOpeningCredits(OpeningCredits* self)
{
    SetupScreenElementText(self);
    for (u32 i = 0; i < OPENING_CREDITS_LINE_COUNT; i++) {
        FramedCaption* line = &self->lineCaptions[i];
        line->vt->setUp(line);
        line->frame = NULL;
#ifdef VERSION_EU
        SetScreenElementScale(line, OPENING_CREDITS_TEXT_SCALE);
#else
        line->font->sx = OPENING_CREDITS_TEXT_SCALE;
        line->font->sy = OPENING_CREDITS_TEXT_SCALE;
#endif
        SetScreenElementSlideInTime(line, OPENING_CREDITS_SLIDE_TIME);
        SetScreenElementSlideOutTime(line, OPENING_CREDITS_SLIDE_TIME);
        SetScreenElementHoldTime(line, 0.0f);
    }
}

// Runs the credits and their lines on another clock: that of the animation that posts them.
void SetOpeningCreditsClock(OpeningCredits* self, f32* clock)
{
    SetScreenElementClock(self, clock);
    for (u32 i = 0; i < OPENING_CREDITS_LINE_COUNT; i++) {
        FramedCaption* line = &self->lineCaptions[i];
        line->vt->setClock(line, clock);
    }
}

// Updates the slide of the credits and of each line in use.
void UpdateOpeningCredits(OpeningCredits* self)
{
    UpdateScreenElementSlide(self);
    for (s32 i = 0; i < self->lineCount; i++) {
        FramedCaption* line = &self->lineCaptions[i];
        line->vt->updateSlide(line);
    }
}

// Draws the lines stacked downward from the credits' place, faded with the game's speed as it slows
// to a pause; nothing while a menu is up.
void DrawOpeningCredits(OpeningCredits* self)
{
    if (g_elementStack.count == 1) {
        f32 lineTop = self->y;
        for (s32 i = 0; i < self->lineCount; i++) {
            FramedCaption* line = &self->lineCaptions[i];
            f32 blend = line->blend;
            line->x = self->x;
            line->y = lineTop;
            line->blend = blend * g_timeScale;
            line->vt->draw(line);
            line->blend = blend;
            lineTop += line->h;
        }
    }
}

// Sizes the credits to a width and to the height of their lines.
static inline void SizeOpeningCredits(OpeningCredits* self, f32 width)
{
#ifdef VERSION_EU
    // Bug: the lines are drawn at half this font's size, so the credits are sized too tall for them.
    Font* font = self->lineCaptions[0].font;
#else
    // Bug: the lines are drawn with a smaller font than this, so the credits are sized too tall for them.
    Font* font = self->font;
#endif
    SetScreenElementSize(self, width, GetFontLineHeight(font) * (f32)self->lineCount);
}

// Shows the credits with lineCount lines at the margins (x, y).
void ShowOpeningCredits(OpeningCredits* self, s32 lineCount, f32 x, f32 y)
{
    self->place->marginX = x;
    self->place->marginY = y;
    self->lineCount = lineCount;
    SizeOpeningCredits(self, self->w);
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_SHOWN);
}

// Hides the credits at once.
void HideOpeningCredits(OpeningCredits* self)
{
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
}

// Sets the text of a line (in US its underscores stand for spaces; in PAL it is a text id) and, with
// a time to show it for, shows it: the time counts the slides in and out, and with none the line
// only holds its width. The credits are as wide as their widest line.
void PostOpeningCreditsLine(OpeningCredits* self, s32 index, char* text, f32 showTime)
{
    FramedCaption* line = &self->lineCaptions[index];
#ifdef VERSION_EU
    line->vt->setText(line, GetTextTableEntry((s32)text));
#else
    for (char* cursor = text; *cursor != 0; cursor++) {
        if (*cursor == '_') {
            *cursor = ' ';
        }
    }
    line->vt->setText(line, text);
#endif
    f32 width = 0.0f;
    for (s32 i = 0; i < self->lineCount; i++) {
        width = MaxF(self->lineCaptions[i].w, width);
    }
    SizeOpeningCredits(self, width);
    if (showTime != 0.0f) {
        // The line holds for what its slides leave of the time.
        line = &self->lineCaptions[index];
        showTime -= line->vt->slideInTime(line) + line->vt->slideOutTime(line);
        if (showTime <= 0.0f) {
            showTime = OPENING_CREDITS_MIN_HOLD;
        }
        SetScreenElementHoldTime(line, showTime);
        line->vt->show(line);
    }
}
