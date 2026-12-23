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
        SetScreenElementScale(line, 0.5f);
#else
        line->font->sx = 0.8f;
        line->font->sy = 0.8f;
#endif
        SetScreenElementSlideInTime(line, 1.0f);
        SetScreenElementSlideOutTime(line, 1.0f);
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

// Shows the credits with lineCount lines at the margins (x, y).
void ShowOpeningCredits(OpeningCredits* self, s32 lineCount, f32 x, f32 y)
{
    self->place->marginX = x;
    self->place->marginY = y;
    self->lineCount = lineCount;
#ifdef VERSION_EU
    Font* font = self->lineCaptions[0].font;
#else
    Font* font = self->font;
#endif
    SetScreenElementSize(self, self->w, (f32)font->height * font->sy * (f32)lineCount);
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
#ifdef VERSION_EU
    Font* font = self->lineCaptions[0].font;
#else
    Font* font = self->font;
#endif
    SetScreenElementSize(self, width, (f32)font->height * font->sy * (f32)self->lineCount);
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
