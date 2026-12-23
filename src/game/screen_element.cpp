// SPDX-License-Identifier: CC0-1.0
// The methods of the screen elements (screen_element.h): the base's, which most tables share, then
// those of the counters, the timer, the boss gauge, the captions, the replay prompt, the letterbox,
// the title screen's logo and prompt, Mz. Ruby's beat glyphs and the saving icon.
#include "common.h"
#include "world_load_request.h"
#include "glyph_char.h"
#include "rounded_lerp.h"
#include "frame_style_box.h"
#include "controllable.h"
#include "world.h"
#include "screen_element.h"
#include "element_stack.h"
#include "font.h"
#include "shapes.h"
#include "game_clock.h"
#include "game_progress.h"
#include "text_reader.h"
#include "packet_writer.h"
#include "screen_fade.h"
#include "text_box_layout.h"
#include "menu_text.h"
#include "font_frame.h"
#include "texture_set.h"
#include "material.h"
#include "warp_page.h"
#include "ramp_profile.h"
#include "fpu.h"
#include "pad_record.h"
#include "gs_registers.h"
#include "player_state.h"
#include "char_class.h"
#include "functions/draw_requests.h"
#include "functions/memory_card.h"
#include "memory_card.h"
#include "functions/math_helpers.h"
#include "functions/material.h"
#include "functions/text_format.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/world.h"
#include "functions/camera_zone.h"
#include "functions/char_class_table.h"
#include "functions/cosine.h"
#include "functions/element_stack.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/pad_input.h"
#include "functions/vehicle.h"
#include "functions/player.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/screen_fade.h"
#include "functions/sine.h"
#include "functions/string_compare.h"
#include "screen_to_gs.h"
#include "scalar_math.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "libm.h"
#include "level_data_ids.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "pal_text.h"
#include "movie.h"
#endif

// The height of a screen line in layout units: 448 lines down US's 492.8, 512 down PAL's 468.6.
#ifdef VERSION_EU
#define SCREEN_LINE_HEIGHT 0.91525424f
#define SCREEN_LINES_PER_UNIT 1.0925926f    // 1 / SCREEN_LINE_HEIGHT
#else
#define SCREEN_LINE_HEIGHT 1.1f
#define SCREEN_LINES_PER_UNIT 0.9090909f    // 1 / SCREEN_LINE_HEIGHT
#endif
// The icons of the counters: Sly's head, the clue bottle, the vault that bursts open once every bottle
// is found, the treasure key and the episode's coin.
#define COUNTER_GLYPH_LIFE 'L'
#define COUNTER_GLYPH_CLUE_BOTTLE '?'
#define COUNTER_GLYPH_ALL_CLUE_BOTTLES '!'
#define COUNTER_GLYPH_KEY 'K'
#define COUNTER_GLYPH_COIN 'C'
// The icons a level brings for its own counters (FONT_ID_LEVEL_ICONS): levels use a letter for
// different pictures.
#define LEVEL_GLYPH_CHEST 'V'
#define LEVEL_GLYPH_MINIGAME 'N'        // a chicken or a torch's flame
#define LEVEL_GLYPH_LAP 'F'             // a checkered flag
#define LEVEL_GLYPH_NITRO 'N'
#define LEVEL_GLYPH_VAN 'V'
#define LEVEL_GLYPH_FIRE_SLUG 'N'
#define LEVEL_GLYPH_PIRANHA 'F'
#define LEVEL_GLYPH_SECURITY_CODE 'd'
#define LEVEL_GLYPH_BENTLEY 's'
#define LEVEL_GLYPH_HIT_LEFT 'b'
#define LEVEL_GLYPH_HIT_SPENT 'm'

// Draws a reader's text in a layout.
static inline void DrawReaderText(GameTextReader* reader, TextBoxLayout* layout)
{
#ifdef VERSION_EU
    DrawWrappedAlignedText(reader, layout, NULL, &g_gsPacketWriter);
#else
    DrawAlignedText(reader, layout, NULL, &g_gsPacketWriter);
#endif
}

// The string functions of an element's text.
#ifdef VERSION_EU
static inline s32 GetElementTextLength(const ElementChar* text)
{
    return GetWideStringLength(text);
}

static inline s32 CompareElementTexts(const ElementChar* a, const ElementChar* b)
{
    return CompareWideStrings(a, b);
}

static inline void CopyElementText(ElementChar* dst, const ElementChar* src)
{
    CopyWideString(dst, src);
}

static inline void SetElementText(ScreenElement* element, const ElementChar* text)
{
    SetScreenElementWideText(element, text);
}
#else
static inline s32 GetElementTextLength(const ElementChar* text)
{
    return GetStringLength(text);
}

static inline s32 CompareElementTexts(const ElementChar* a, const ElementChar* b)
{
    return CompareStrings(a, b);
}

static inline void CopyElementText(ElementChar* dst, const ElementChar* src)
{
    CopyString(dst, src);
}

static inline void SetElementText(ScreenElement* element, const ElementChar* text)
{
    SetScreenElementText(element, text);
}
#endif

// The buffer FormatCounterCaption builds a text in: the element's own, but for PAL's 16-bit one.
#ifdef VERSION_EU
#define COUNTER_TEXT_BUFFER text
#else
#define COUNTER_TEXT_BUFFER self->text
#endif

// Returns whether an element in this mode is sliding in or shown.
static inline s32 IsArrivingOrShown(s32 mode)
{
    return mode == SCREEN_ELEMENT_MODE_SLIDING_IN || mode == SCREEN_ELEMENT_MODE_SHOWN;
}

// How a beat glyph pops up: its size follows a parabola in the time from its peak, down to a floor.
struct PopCurve {
    f32 peak;
    union {
        s32 zeroFloor;      // 0, the floor's bits
        f32 floor;
    };
    f32 curvature;
};

// Returns x clamped between lo and hi.
static inline f32 ClampFloatSelect(f32 x, f32 lo, f32 hi)
{
    return x < lo ? lo : (hi < x ? hi : x);
}

// Blends each channel from a to b by t, rounded.
static inline void LerpColor(Rgba* out, Rgba* a, Rgba* b, f32 t)
{
    Rgba r;
    r.r = RoundedLerp(a->r, b->r, t);
    r.g = RoundedLerp(a->g, b->g, t);
    r.b = RoundedLerp(a->b, b->b, t);
    r.a = RoundedLerp(a->a, b->a, t);
    *out = r;
}

// Sets an element's defaults: the default font at scale 1, no tint and no text. The other elements'
// set-up methods begin with it.
void SetupScreenElementText(ScreenElement* self)
{
    self->font = g_defaultFont;
    self->color.word = TEXT_COLOR_NO_TINT;
    self->text[0] = 0;
    self->scale = 1.0f;
}

// Eases the slide out: 2p - p^2.
PaddedQuadratic g_slideEaseOutCoefficients = { { 0.0f, 2.0f, -1.0f } };

// Slides an element, each frame: the blend rises to 1 as it slides in and falls back to 0 as it
// slides out, which a shown element does once its hold time has passed. While its mode stays, the
// element moves along the eased blend between its hidden and shown places.
void UpdateScreenElementSlide(ScreenElement* self)
{
    f32 now = *self->clock;
    s32 mode = self->mode;
    switch (mode) {
    case SCREEN_ELEMENT_MODE_SHOWN: {
        f32 hold = self->vt->holdTime(self);
        if (hold != 0.0f && hold <= now - self->modeSince) {
            mode = SCREEN_ELEMENT_MODE_SLIDING_OUT;
        }
        break;
    }
    case SCREEN_ELEMENT_MODE_SLIDING_IN: {
        f32 length = self->vt->slideInTime(self);
        if (length != 0.0f) {
            self->blend = ClampBetween((now - self->modeSince + self->slideOffset) / length, 0.0f, 1.0f);
        }
        if (self->blend >= 1.0f) {
            mode = SCREEN_ELEMENT_MODE_SHOWN;
        }
        break;
    }
    case SCREEN_ELEMENT_MODE_SLIDING_OUT: {
        f32 length = self->vt->slideOutTime(self);
        if (length != 0.0f) {
            f32 gone = ClampFloatSelect((now - self->modeSince + self->slideOffset) / length, 0.0f, 1.0f);
            self->blend = 1.0f - gone;
        }
        if (self->blend <= 0.0f) {
            mode = SCREEN_ELEMENT_MODE_HIDDEN;
        }
        break;
    }
    }
    if (mode == self->mode) {
        f32 eased = g_slideEaseOutCoefficients.Eval(self->blend);
        self->x = self->hiddenX + eased * (self->shownX - self->hiddenX);
        self->y = self->hiddenY + eased * (self->shownY - self->hiddenY);
        PlaceAnchoredScreenElements(self);
    }
    self->vt->setMode(self, mode);
}

#ifndef VERSION_EU
// Sets the element's text (null for none) and sizes the element to it.
void SetScreenElementText(ScreenElement* self, const char* text)
{
    if (text && GetStringLength(text)) {
        CopyString(self->text, text);
    } else {
        self->text[0] = 0;
    }
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(self->text, self->font);
    f32 width, height;
    MeasureText(&reader, 0.0f, &width, &height);
    SetScreenElementSize(self, width, height);
    PopFontScale(self->font);
}
#else
// Sets the element's text from an 8-bit string (null for none).
void SetScreenElementByteText(ScreenElement* self, const char* text)
{
    if (text && GetStringLength(text) != 0) {
        CopyStringToWide(self->text, text);
    } else {
        self->text[0] = 0;
    }
    self->vt->setText(self, self->text);
}

// Sets the element's text (null for none), breaks it into lines and sizes the element to them.
void SetScreenElementWideText(ScreenElement* self, const u16* text)
{
    if (text && GetWideStringLength(text) != 0) {
        CopyWideString(self->text, text);
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->text, self->font);
        BreakTextIntoLines(&reader, &self->lines, 0.0f);
        SetScreenElementSize(self, self->lines.width, self->lines.height);
        PopFontScale(self->font);
    } else {
        self->text[0] = 0;
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}
#endif

// Writes a counter's text with the codes it needs to be drawn: an icon the counters' font lacks comes
// from the episode's or the level's icons ("&<font key><char>&."), and the total after a '/' is small
// and gold ("^05~b2a83d/5~.^.").
static inline void AddCounterTextCodes(ScreenElement* self, char* dst, GlyphChar* src)
{
    for (; *src != 0; src++) {
        if (!self->font->Has(*src)) {
            if (GetFontById(FONT_ID_EPISODE_ICONS)->Has(*src)) {
                dst += FormatToString(dst, "&%c%c&.", (GlyphChar)g_fontEscapeKeys[FONT_ID_EPISODE_ICONS], *src);
                continue;
            }
            if (GetFontById(FONT_ID_LEVEL_ICONS)->Has(*src)) {
                dst += FormatToString(dst, "&%c%c&.", (GlyphChar)g_fontEscapeKeys[FONT_ID_LEVEL_ICONS], *src);
                continue;
            }
        }
        if (*src == '/') {
            if ((g_charClassTable + 1)[src[1]] & CHAR_CLASS_DIGIT) {
                dst += FormatToString(dst, "^05~b2a83d/");
                src++;
                while (*src != 0 && ((g_charClassTable + 1)[*src] & CHAR_CLASS_DIGIT)) {
                    *dst++ = *src++;
                }
                dst += FormatToString(dst, "~.^.");
                src--;
            } else {
                *dst++ = *src;
            }
        } else {
            *dst++ = *src;
        }
    }
    *dst = 0;
}

// Rewrites a counter's text with the codes it needs to be drawn.
#ifdef VERSION_EU
void ApplyCounterTextCodes(ScreenElement* self, u8* src)
{
    char rewritten[SCREEN_ELEMENT_TEXT_CAPACITY];
    AddCounterTextCodes(self, rewritten, src);
    SetScreenElementByteText(self, rewritten);
}
#else
void ApplyCounterTextCodes(ScreenElement* self)
{
    char rewritten[SCREEN_ELEMENT_TEXT_CAPACITY];
    AddCounterTextCodes(self, rewritten, (GlyphChar*)self->text);
    CopyString(self->text, rewritten);
}
#endif

// Sets the size the element's text is measured and drawn at.
void SetScreenElementScale(ScreenElement* self, f32 scale)
{
    self->scale = scale;
}

// Draws a text element: its frame, if it has one, then its text. An element with no text draws nothing.
void DrawScreenElementText(ScreenElement* self)
{
    if (self->text[0] != 0) {
#ifdef VERSION_EU
        LayoutBuilder layout(self->x, self->y, self->w, self->h, self->color.word, &self->lines,
                             TEXT_ALIGN_START, TEXT_ALIGN_START);
#else
        LayoutBuilder layout(self->x, self->y, self->w, self->h, self->color.word, TEXT_ALIGN_START,
                             TEXT_ALIGN_START);
#endif
        if (self->frame) {
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
#ifdef VERSION_EU
        PalTextReader reader(self->text, self->font);
        DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#else
        DrawFontString(self->font, self->text, &layout, NULL, &g_gsPacketWriter);
#endif
        PopFontScale(self->font);
    }
}

// Returns the seconds the element takes to slide in.
f32 GetScreenElementSlideInTime(ScreenElement* self)
{
    return self->inTime;
}

// Returns the seconds the element stays before it slides out, 0 for always.
f32 GetScreenElementHoldTime(ScreenElement* self)
{
    return self->holdTime;
}

// Returns the seconds the element takes to slide out.
f32 GetScreenElementSlideOutTime(ScreenElement* self)
{
    return self->outTime;
}

void SetScreenElementSlideInTime(ScreenElement* self, f32 seconds)
{
    self->inTime = seconds;
}

void SetScreenElementHoldTime(ScreenElement* self, f32 seconds)
{
    self->holdTime = seconds;
}

void SetScreenElementSlideOutTime(ScreenElement* self, f32 seconds)
{
    self->outTime = seconds;
}

// Hides the element at once.
void ResetScreenElement(ScreenElement* self)
{
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
}

// Slides a hidden element in; a shown one starts its hold time again.
void ShowScreenElement(ScreenElement* self)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_IN);
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        self->modeSince = *self->clock;
        break;
    }
}

// Slides the element out, unless it is hidden or already going.
void HideScreenElement(ScreenElement* self)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
        break;
    }
}

// Changes an element's mode. A slide that reverses keeps how far it had come, as time already gone;
// hidden and shown put the element in its place at once. The elements anchored to it move when it
// leaves or reaches a resting mode.
void SetScreenElementMode(ScreenElement* self, s32 mode)
{
    if (self->mode == mode) {
        return;
    }
    s32 placeAgain = 0;
    switch (mode) {
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        if (mode == SCREEN_ELEMENT_MODE_SLIDING_IN) {
            self->slideOffset = self->blend * self->vt->slideInTime(self);
        } else {
            self->slideOffset = (1.0f - self->blend) * self->vt->slideOutTime(self);
        }
        if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN || self->mode == SCREEN_ELEMENT_MODE_SHOWN) {
            placeAgain = 1;
        }
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        placeAgain = 1;
        self->x = self->shownX;
        self->y = self->shownY;
        self->blend = 1.0f;
        self->slideOffset = 0.0f;
        break;
    case SCREEN_ELEMENT_MODE_HIDDEN:
        placeAgain = 1;
        self->x = self->hiddenX;
        self->y = self->hiddenY;
        self->blend = 0.0f;
        self->slideOffset = 0.0f;
        break;
    }
    self->mode = mode;
    self->modeSince = *self->clock;
    if (placeAgain) {
        PlaceScreenElement(self);
    }
}

// Returns whether two elements are on the screen together, for placing one against the other: both
// arriving or shown, both leaving, or the other leaving while this one is shown.
s32 AreScreenElementsTogether(ScreenElement* self, ScreenElement* other)
{
    s32 mode = self->mode;
    return (IsArrivingOrShown(mode) && IsArrivingOrShown(other->mode))
        || (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT)
        || (other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && mode == SCREEN_ELEMENT_MODE_SHOWN);
}

// Sets the element's size, a negative width or height leaving it as it is, and places it again.
void SetScreenElementSize(ScreenElement* self, f32 width, f32 height)
{
    if (width >= 0.0f) {
        self->w = width;
    }
    if (height >= 0.0f) {
        self->h = height;
    }
    PlaceScreenElement(self);
}

// Works out where an element shows and hides (ElementPlace), whenever its size or mode or the place
// of its anchor changes. The shown place is on a whole screen line, the hidden one past the edge it
// slides in from. A resting element moves to its place at once.
// Bug: a centered element is centered from the screen's corner, not from the free area's. No centered
// element has an anchor on the side that would show it.
void PlaceScreenElement(ScreenElement* self)
{
    ElementPlace* place = self->place;
    f32 left = 0.0f;
    f32 right = SCREEN_WIDTH;
    f32 bottom = SCREEN_HEIGHT;
    f32 top = 0.0f;

    // The free area
    if (place->anchor != SCREEN_ELEMENT_NONE) {
        ScreenElement* const* elements = g_screenElements;
        ElementPlace* places = g_elementPlaces;
        do {
            ScreenElement* anchor = elements[place->anchor];
            if (anchor->vt->isOnScreenWith(anchor, self)) {
                switch (place->relation) {
                case ELEMENT_RELATION_RIGHT_OF:
                    if (anchor->w != 0.0f) {
                        left = anchor->x + anchor->w;
                    }
                    break;
                case ELEMENT_RELATION_LEFT_OF:
                    if (anchor->w != 0.0f) {
                        right = anchor->x;
                    }
                    break;
                case ELEMENT_RELATION_BELOW:
                    if (anchor->h != 0.0f) {
                        top = anchor->y + anchor->h;
                    }
                    break;
                case ELEMENT_RELATION_ABOVE:
                    if (anchor->h != 0.0f) {
                        bottom = anchor->y;
                    }
                    break;
                }
                break;
            }
            place = &places[place->anchor];
        } while (place->anchor != SCREEN_ELEMENT_NONE);
    }
    // The shown place in it
    f32 marginX = self->place->marginX;
    if (marginX == 0.0f) {
        self->shownX = (right - left - self->w) * 0.5f;
    } else if (marginX > 0.0f) {
        self->shownX = left + marginX;
    } else {
        self->shownX = right + marginX - self->w;
    }
    f32 marginY = self->place->marginY;
    if (marginY == 0.0f) {
        self->shownY = (bottom - top - self->h) * 0.5f;
    } else if (marginY > 0.0f) {
        self->shownY = top + marginY;
    } else {
        self->shownY = bottom + marginY - self->h;
    }
    self->shownY = TruncateFloat(self->shownY * SCREEN_LINES_PER_UNIT) * SCREEN_LINE_HEIGHT;
    // The hidden place
    self->hiddenX = self->shownX;
    self->hiddenY = self->shownY;
    switch (self->place->slideEdge) {
    case SCREEN_EDGE_LEFT:
        self->hiddenX = -self->w;
        break;
    case SCREEN_EDGE_RIGHT:
        self->hiddenX = SCREEN_WIDTH;
        break;
    case SCREEN_EDGE_TOP:
        self->hiddenY = -self->h;
        break;
    case SCREEN_EDGE_BOTTOM:
        self->hiddenY = SCREEN_HEIGHT;
        break;
    }
    // A resting element moves there at once
    s32 mode = self->mode;
    if (mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        if (mode == SCREEN_ELEMENT_MODE_SHOWN) {
            self->x = self->shownX;
            self->y = self->shownY;
        }
    } else {
        self->x = self->hiddenX;
        self->y = self->hiddenY;
    }
    PlaceAnchoredScreenElements(self);
}

// Places again every element that is anchored to the one that moved.
void PlaceAnchoredScreenElements(ScreenElement* moved)
{
    ElementPlace* place = g_elementPlaces;

    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++, place++) {
        s32 anchor = place->anchor;
        if (anchor != SCREEN_ELEMENT_NONE && g_screenElements[anchor] == moved) {
            PlaceScreenElement(g_screenElements[i]);
        }
    }
}

// Chooses the clock the element's times are read from (null for the default one). Its mode starts
// again when the clock changes.
void SetScreenElementClock(ScreenElement* self, f32* clock)
{
    if (self->clock != clock) {
        if (!clock) {
            clock = &g_gameClock.elapsed;
        }
        self->modeSince = *clock;
    }
    self->clock = clock;
}

// Sets up a counter and points it at what it counts. The minigames' counters and the tallies show
// their own value until their owner points them elsewhere.
void InitCounterCaption(CounterCaption* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    self->shownCount = -1;
    self->rate = 6000.0f;
    switch (self->index) {
    case SCREEN_ELEMENT_LIVES:
        self->target = &g_saveData->lives;
        break;
    case SCREEN_ELEMENT_CLUE_BOTTLES:
        self->target = &g_currentLevel->clueBottlesFound;
        self->limit = &g_currentWorld->clueBottleCount;
        break;
    case SCREEN_ELEMENT_KEYS:
        self->target = &g_currentEpisode->keysFound;
        break;
    case SCREEN_ELEMENT_COINS:
        self->target = &g_saveData->coins;
        break;
    case SCREEN_ELEMENT_CHEST_COUNT:
    case SCREEN_ELEMENT_MINIGAME_COUNT:
    case SCREEN_ELEMENT_RACE_LAP:
    case SCREEN_ELEMENT_NITRO_COUNT:
    case SCREEN_ELEMENT_RACE_PLACE:
    case SCREEN_ELEMENT_HACKING_CODES:
    case SCREEN_ELEMENT_HACKING_HITS:
    case SCREEN_ELEMENT_BOSS_GAUGE:     // not reached: the gauge has methods of its own
    case SCREEN_ELEMENT_PIRANHA_COUNT:
    case SCREEN_ELEMENT_VAN_TALLY:
    case SCREEN_ELEMENT_FIRE_SLUG_TALLY:
    case SCREEN_ELEMENT_COMPLETION_PERCENT:
        self->target = &self->shownCount;
        break;
    }
}

// Updates a counter each frame: slides it, counts shownCount toward the target at its rate (the first
// value is shown at once), calls onDone when it arrives and rebuilds the text.
void UpdateCounterCaption(CounterCaption* self)
{
    UpdateScreenElementSlide(self);
    if (self->shownCount == *self->target) {
        return;
    }
    if (self->shownCount >= 0) {
        f32 counted = g_gameClock.dt * self->rate + self->fraction;
        s32 whole = (s32)counted;
        self->fraction = counted - (f32)whole;
        s32 goal = *self->target;
        if (goal < self->shownCount) {
            s32 down = self->shownCount - whole;
            self->shownCount = goal < down ? down : goal;
        } else {
            s32 up = self->shownCount + whole;
            self->shownCount = up < goal ? up : goal;
        }
    } else {
        self->shownCount = *self->target;
    }
    if (self->shownCount == *self->target && self->onDone) {
        self->onDone(self->doneArg);
        self->onDone = NULL;
        self->doneArg = NULL;
    }
    FormatCounterCaption(self);
    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        GameTextReader reader(self->text, self->font);
        f32 width = SumTextWidth(&reader);
        f32 height = (f32)self->font->height * self->font->sy;
        SetScreenElementSize(self, width, height);
        PopFontScale(self->font);
    } else {
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}

// Draws a counter; those over the pause menu fade with it.
void DrawCounterCaption(CounterCaption* self)
{
    LayoutBuilder layout;
    Rgba color;

    if (self->text[0] == 0) {
        return;
    }
    f32 fade = 1.0f;
    if (g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        fade = g_pauseMenuElement.fade;
    }
    color = self->color;
    color.a = (u8)(s32)(fade * 255.0f);
#ifdef VERSION_EU
    layout.Set(self->x, self->y, self->w, self->h, color.word, &self->lines, TEXT_ALIGN_START,
               TEXT_ALIGN_START);
#else
    layout.Set(self->x, self->y, self->w, self->h, color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
#endif
    PushFontScale(self->font, self->scale, self->scale);
    GameTextReader reader(self->text, self->font);
    DrawReaderText(&reader, &layout);
    PopFontScale(self->font);
}

// Builds a counter's text: the count beside its icon, with the total for those that have one ("3/5").
// The text of the keys, clue bottles and coins is empty in levels without them.
void FormatCounterCaption(CounterCaption* self)
{
#ifdef VERSION_EU
    char text[SCREEN_ELEMENT_TEXT_CAPACITY];
#endif
    switch (self->index) {
    case SCREEN_ELEMENT_LIVES:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%d", COUNTER_GLYPH_LIFE,
                              self->shownCount);
        break;
    case SCREEN_ELEMENT_CLUE_BOTTLES:
        if (*self->limit != 0) {
            FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d/%d%c", self->shownCount,
                                  *self->limit, self->shownCount < *self->limit ? COUNTER_GLYPH_CLUE_BOTTLE
                                                                           : COUNTER_GLYPH_ALL_CLUE_BOTTLES);
        } else {
            COUNTER_TEXT_BUFFER[0] = 0;
        }
        break;
    // Only the episodes with a hub have treasure keys
    case SCREEN_ELEMENT_KEYS:
        if (g_saveData->episodeIndex >= EPISODE_TIDE_OF_TERROR
            && g_saveData->episodeIndex <= EPISODE_FIRE_IN_THE_SKY) {
            FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d%c", self->shownCount,
                                  COUNTER_GLYPH_KEY);
        } else {
            COUNTER_TEXT_BUFFER[0] = 0;
        }
        break;
    case SCREEN_ELEMENT_COINS:
        if (g_currentWorld->coinsEnabled) {
            FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%d",
                                  COUNTER_GLYPH_COIN, self->shownCount);
        } else {
            COUNTER_TEXT_BUFFER[0] = 0;
        }
        break;
    case SCREEN_ELEMENT_CHEST_COUNT:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d/%d%c", self->shownCount,
                              *self->limit, LEVEL_GLYPH_CHEST);
        break;
    case SCREEN_ELEMENT_MINIGAME_COUNT:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d/%d%c", self->shownCount,
                              *self->limit, LEVEL_GLYPH_MINIGAME);
        break;
    case SCREEN_ELEMENT_RACE_LAP:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%d/%d", LEVEL_GLYPH_LAP,
                              self->shownCount, *self->limit);
        break;
    case SCREEN_ELEMENT_NITRO_COUNT:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%d", LEVEL_GLYPH_NITRO,
                              self->shownCount);
        break;
    case SCREEN_ELEMENT_RACE_PLACE:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d/%d%c", self->shownCount,
                              *self->limit, LEVEL_GLYPH_VAN);
        break;
    case SCREEN_ELEMENT_VAN_TALLY:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d/%d%c", self->shownCount,
                              g_vehicleTallyGoal, LEVEL_GLYPH_VAN);
        break;
    case SCREEN_ELEMENT_FIRE_SLUG_TALLY:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%d/%d",
                              LEVEL_GLYPH_FIRE_SLUG, self->shownCount, g_vehicleTallyGoal);
        break;
    case SCREEN_ELEMENT_HACKING_CODES:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d/%d%c", self->shownCount,
                              *self->limit, LEVEL_GLYPH_SECURITY_CODE);
        break;
    // Bentley and a row of five bars, lit for the hits he has left
    case SCREEN_ELEMENT_HACKING_HITS:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%c%c%c%c%c",
                              LEVEL_GLYPH_BENTLEY,
                              self->shownCount >= 1 ? LEVEL_GLYPH_HIT_LEFT : LEVEL_GLYPH_HIT_SPENT,
                              self->shownCount >= 2 ? LEVEL_GLYPH_HIT_LEFT : LEVEL_GLYPH_HIT_SPENT,
                              self->shownCount >= 3 ? LEVEL_GLYPH_HIT_LEFT : LEVEL_GLYPH_HIT_SPENT,
                              self->shownCount >= 4 ? LEVEL_GLYPH_HIT_LEFT : LEVEL_GLYPH_HIT_SPENT,
                              self->shownCount >= 5 ? LEVEL_GLYPH_HIT_LEFT : LEVEL_GLYPH_HIT_SPENT);
        break;
    // Not reached: the boss gauge has methods of its own
    case SCREEN_ELEMENT_BOSS_GAUGE:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "rstuv");
        break;
    case SCREEN_ELEMENT_PIRANHA_COUNT:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%c%d/5",
                              LEVEL_GLYPH_PIRANHA, self->shownCount);
        break;
    case SCREEN_ELEMENT_COMPLETION_PERCENT:
        FormatToStringBounded(COUNTER_TEXT_BUFFER, SCREEN_ELEMENT_TEXT_CAPACITY, "%d%%", self->shownCount);
        break;
    }
#ifdef VERSION_EU
    ApplyCounterTextCodes(self, (u8*)text);
#else
    ApplyCounterTextCodes(self);
#endif
}

// Returns how long a counter stays: 2.5 seconds while the game runs, or until it is hidden while the game
// is paused.
f32 GetCounterCaptionHoldTime(ScreenElement* self)
{
    return g_gameClock.running ? 2.5f : 0.0f;
}

// Sets up the timer: stopped, with no warning.
void InitTimerElement(TimerElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    self->lastSecond = -1;
    self->lastTenth = -1;
    self->warnAt = TIMER_NO_WARNING;
    self->hideWhenStopped = 1;
    SetTimerState(self, TIMER_STATE_STOPPED);
}

// Updates the timer each frame: slides it, steps it, and once it has stopped slides it out, a second
// later unless hideWhenStopped is set.
void UpdateTimerElement(TimerElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    if (self->state == TIMER_STATE_STOPPED) {
        s32 stoppedForASecond = g_gameTime - self->stateSince >= 1.0f;
        if (IsArrivingOrShown(self->mode) && (self->hideWhenStopped || stoppedForASecond)) {
            self->vt->hide(self);
        }
    } else {
        StepTimer(self, g_gameClock.dt);
    }
}

// The layout's color, then the stopwatch's string (DrawTimerElement).
union TimerDrawScratch {
    Rgba color;
    char icon[16];
};

// Draws the timer: its frame, the stopwatch and the time, in the warning color once it has warned.
void DrawTimerElement(TimerElement* self)
{
    TextBoxLayout layout;
    TimerDrawScratch scratch;
    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color.word;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        scratch.color.word = color;
        layout.Color(&scratch.color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
#ifdef VERSION_EU
        SetTextLayoutVerticalPlacement(&layout, TEXT_ALIGN_START);
#endif
        if (self->frame) {
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
        scratch.icon[0] = TIMER_GLYPH_CLOCK;
        scratch.icon[1] = 0;
        DrawFontString(self->font, scratch.icon, &layout, NULL, &g_gsPacketWriter);
        // The time follows the stopwatch
        layout.x = self->x + MeasureFontString(self->font, scratch.icon);
        layout.y = self->y;
        if (self->warned) {
            Rgba warnColor = self->warnColor;
            layout.color = warnColor;
        }
#ifdef VERSION_EU
        PalTextReader reader(&self->text[1], self->font);
        DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#else
        DrawFontString(self->font, &self->text[1], &layout, NULL, &g_gsPacketWriter);
#endif
        PopFontScale(self->font);
    }
}

// Shows the timer at startTime, set to count down a second per second with no limit, warning or
// callbacks. It waits for StartTimerCounting.
void ShowTimer(TimerElement* self, f32 startTime)
{
    self->onWarn = NULL;
    self->warned = 0;
    self->limit = 0.0f;
    self->onEnd = NULL;
    self->hideWhenStopped = 0;
    self->color.word = TEXT_COLOR_NO_TINT;
    self->rate = -1.0f;
    self->lastSecond = -1;
    self->lastTenth = -1;
    self->warnAt = TIMER_NO_WARNING;
    self->time = startTime;
    SetTimerState(self, TIMER_STATE_SHOWN);
    StepTimer(self, 0.0f);
    self->vt->show(self);
}

// Sets how fast the timer runs, in seconds per second; a negative rate counts down.
void SetTimerRate(TimerElement* self, f32 rate)
{
    self->rate = rate;
}

// Sets the time the timer ends at and what to call then.
void SetTimerLimit(TimerElement* self, f32 limit, TimerElementFn onEnd)
{
    self->limit = limit;
    self->onEnd = onEnd;
}

// Starts a timer that ShowTimer has shown.
void StartTimerCounting(TimerElement* self)
{
    SetTimerState(self, TIMER_STATE_COUNTING);
}

// Stops the timer and slides it out.
void StopTimer(TimerElement* self)
{
    self->hideWhenStopped = 1;
    SetTimerState(self, TIMER_STATE_STOPPED);
}

// Steps the timer: ticks once a second, or twice in the last ten seconds of a countdown, advances the
// time, warns once at warnAt and ends at the limit. Its text is rebuilt when a digit on show changes.
void StepTimer(TimerElement* self, f32 dt)
{
#ifdef VERSION_EU
    char text[16];
#endif
    f32 shownTime = fabsf(self->time);
    s32 oldSecond = (s32)shownTime;
    s32 oldTenths = (s32)(shownTime * 10.0f);
    s32 tenthOfSecond = (s32)((shownTime - (f32)oldSecond) * 10.0f);

    if (self->state == TIMER_STATE_COUNTING) {
        f32 rate = self->rate;
        if (rate != 0.0f) {
            if (rate < 0.0f && self->time >= 0.0f && self->time < 10.0f) {
                if (tenthOfSecond != self->lastTenth) {
                    if (tenthOfSecond == 9) {
                        PlaySoundEffect(SOUND_EFFECT_TIMER_COUNTDOWN_TICK);
                    } else if (tenthOfSecond == 4) {
                        PlaySoundEffect(SOUND_EFFECT_TIMER_COUNTDOWN_TOCK);
                    }
                }
            } else if (oldSecond != self->lastSecond) {
                PlaySoundEffect((oldSecond & 1) ? SOUND_EFFECT_TIMER_TICK_ODD : SOUND_EFFECT_TIMER_TICK_EVEN);
            }
        }
    }
    self->lastTenth = tenthOfSecond;
    self->lastSecond = oldSecond;

    // The time runs with the game, while the player has the pad
    if (g_gameClock.running && self->state == TIMER_STATE_COUNTING && (g_padRouting & PAD_ROUTING_PLAYER)) {
        s32 warn = 0;
        s32 end = 0;
        f32 rate = self->rate;
        self->time += dt * rate;
        if (rate < 0.0f) {
            if (self->warnAt != TIMER_NO_WARNING && self->time <= self->warnAt) {
                warn = 1;
            }
            if (self->time <= self->limit) {
                end = 1;
            }
        } else if (rate > 0.0f) {
            if (self->warnAt != TIMER_NO_WARNING && self->time >= self->warnAt) {
                warn = 1;
            }
            if (self->time >= self->limit) {
                end = 1;
            }
        }
        if (warn && !self->warned) {
            self->warned = 1;
            if (self->onWarn) {
                self->onWarn(self, TIMER_EVENT_WARNED);
            }
        }
        if (end) {
            self->time = self->limit;
            PlaySoundEffect(SOUND_EFFECT_TIMER_END);
            SetTimerState(self, TIMER_STATE_STOPPED);
            if (self->onEnd) {
                self->onEnd(self, TIMER_EVENT_EXPIRED);
            }
        }
        shownTime = fabsf(self->time);
    }

    // Below ten seconds "s.t", seconds and tenths, else "m:ss", which a timer just shown builds on its
    // first frame
    s32 show = 0;
    s32 withTenths = 0;
    s32 high;
    s32 low;
    s32 separator;
    s32 tenths;
    if (shownTime < 10.0f && (tenths = (s32)(shownTime * 10.0f)) != oldTenths) {
        high = tenths / 10;
        low = tenths % 10;
        separator = '.';
        withTenths = 1;
        show = 1;
    } else {
        s32 seconds = (s32)shownTime;
        if (seconds != oldSecond
            || (self->state == TIMER_STATE_SHOWN && g_gameClock.time - self->stateSince <= g_gameClock.dt)) {
            high = seconds / 60;
            low = seconds % 60;
            separator = ':';
            show = 1;
        }
    }
    if (show) {
#ifdef VERSION_EU
        FormatToStringBounded(text, sizeof(text), "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        SetScreenElementByteText(self, text);
#else
        FormatToStringBounded(self->text, sizeof(self->text), "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        PushFontScale(self->font, self->scale, self->scale);
        f32 width = MeasureFontString(self->font, self->text);
        SetScreenElementSize(self, width, (f32)self->font->height * self->font->sy);
        PopFontScale(self->font);
#endif
    }
}

// Changes the timer's state and notes when.
void SetTimerState(TimerElement* self, s32 state)
{
    if (self->state != state) {
        self->state = state;
        self->stateSince = g_gameTime;
    }
}

// The chest count stays until it is hidden.
f32 GetChestCountCaptionHoldTime(ScreenElement* self)
{
    return 0.0f;
}

// The minigames' count stays until it is hidden.
f32 GetMinigameCountCaptionHoldTime(ScreenElement* self)
{
    return 0.0f;
}

// The piranha count stays until it is hidden.
f32 GetPiranhaCountCaptionHoldTime(ScreenElement* self)
{
    return 0.0f;
}

f32 g_bossGaugeBarX = 18.0f;
f32 g_bossGaugeBarY = 8.0f;
f32 g_bossGaugeBarWidth = 26.0f;
f32 g_bossGaugeBarHeight = 340.0f;

// The gauge's pictures: the bar's outline, stored lying down, and the boss's faces, from knocked out
// with no segment left up.
#define BOSS_GAUGE_GLYPH_OUTLINE 'z'
#define BOSS_GAUGE_GLYPH_FIRST_FACE 'r'
// The space between the bar and the face.
#define BOSS_GAUGE_FACE_MARGIN 5.0f

// Fills the gauge and returns its number of cells.
static inline s32 FillBossGauge(BossGauge* gauge)
{
    s32 cells = gauge->segmentCount * gauge->cellsPerSegment;
    gauge->segmentsLeft = gauge->segmentCount;
    gauge->cellsLeft = gauge->cellsPerSegment;
    return cells;
}

// Sets up the gauge for the episode's boss: Muggshot's and Mz. Ruby's start full, the others' fill up
// from empty. The bar's outline is on top, the face centered below it.
void InitBossGauge(BossGauge* self)
{
    s32 count = FONT_ID_LEVEL_ICONS;    // the font's id, then the number of cells
    SetupScreenElementText(self);
    self->font = GetFontById(count);
    self->scale = 1.0f;
    self->fillTarget = 1.0f;
    self->fill = 0.0f;
    switch (g_saveData->episodeIndex) {
    case EPISODE_TIDE_OF_TERROR:
        self->segmentCount = 4;
        self->cellsPerSegment = 1;
        break;
    case EPISODE_FIRE_IN_THE_SKY:
        self->segmentCount = 5;
        self->cellsPerSegment = 10;
        break;
    case EPISODE_SUNSET_SNAKE_EYES:
        self->segmentCount = 3;
        self->cellsPerSegment = 1;
        self->fill = 1.0f;
        break;
    case EPISODE_VICIOUS_VOODOO:
        self->segmentCount = 4;
        self->cellsPerSegment = 1;
        self->fill = 1.0f;
        break;
    case EPISODE_COLD_HEART_OF_HATE:
        self->segmentCount = 4;
        self->cellsPerSegment = 5;
        break;
    default:
        return;
    }
    self->barX = g_bossGaugeBarX * self->scale;
    self->barY = g_bossGaugeBarY * self->scale;
    self->barW = g_bossGaugeBarWidth * self->scale;
    self->barH = g_bossGaugeBarHeight * self->scale;
    PushFontScale(self->font, self->scale, self->scale);
    f32 outlineWidth = (f32)self->font->height * self->font->sy;
    f32 outlineHeight = self->font->Width(BOSS_GAUGE_GLYPH_OUTLINE);
    f32 faceHeight = (f32)self->font->height * self->font->sy;
    SetScreenElementSize(self, outlineWidth, outlineHeight + faceHeight + BOSS_GAUGE_FACE_MARGIN);
    PopFontScale(self->font);
    self->changedAt = 0.0f;
    count = FillBossGauge(self);
    self->faceX = outlineWidth * 0.5f;
    self->faceY = outlineHeight + BOSS_GAUGE_FACE_MARGIN + faceHeight * 0.5f;
    self->cellCount = count;
}

// Takes a cell off the gauge, and with a segment's last cell the segment: the bar shrinks to the cells
// left.
void DecrementBossGauge(BossGauge* self)
{
    if (--self->cellsLeft <= 0) {
        if (--self->segmentsLeft <= 0) {
            self->cellsLeft = 0;
            self->segmentsLeft = 0;
        } else {
            self->cellsLeft = self->cellsPerSegment;
        }
    }
    s32 fullSegments = MaxInt(self->segmentsLeft - 1, 0);
    self->fillTarget = (f32)(fullSegments * self->cellsPerSegment + self->cellsLeft) / (f32)self->cellCount;
    self->changedAt = g_gameClock.time;
}

RampProfile g_bossGaugeFillRamp = { 0.5f, 0.25f, 0.2f, 0.0f };

// Draws the gauge: the bar, dark where it is spent and red where it is left, its outline, and the
// boss's face. For half a second after a hit the bar flashes, and a little longer the face shakes.
void DrawBossGauge(BossGauge* self)
{
    TextBoxLayout layout;
    f32 flash = 0.0f;       // 1 at the hit, falling to 0
    s32 shaking = 0;
    if (self->changedAt != 0.0f) {
        f32 sinceChange = g_gameClock.time - self->changedAt;
        if (sinceChange < 0.5f) {
            flash = 1.0f - 2.0f * sinceChange;
        }
        shaking = sinceChange < 0.75f;
    }
    u32 gray = TEXT_COLOR_NO_TINT;
    self->fill = ApproachValueWithRamp(self->fill, self->fillTarget, g_gameClock.dt,
                                       &g_bossGaugeFillRamp.ramp, NULL);
    f32 fillHeight = self->fill * self->barH;
    f32 emptyHeight = self->barH - fillHeight;
    f32 barWidth = self->barW;
    layout.Pos(self->x + self->barX, self->y + self->barY);
    layout.Size(barWidth, emptyHeight);
    {
        LayoutColorBuffer colorWord;
        colorWord.color.word = gray;
        layout.Color(&colorWord.color);
    }
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
#ifdef VERSION_EU
    SetTextLayoutVerticalPlacement(&layout, TEXT_ALIGN_START);
#endif
    {
        Rgba barColor;
        barColor.r = 0x20;
        barColor.g = 0x20;
        barColor.b = 0x20;
        barColor.a = 0xC0;
        WriteColoredSpritePacket(0x20, 0x20, 0x20, 0xC0, layout.x, layout.y, layout.x + layout.w,
                                 layout.y + layout.h, &g_gsPacketWriter);
        layout.x = self->x + self->barX;
        layout.y = self->y + self->barY + emptyHeight;
        layout.w = self->barW;
        layout.h = fillHeight;
        Rgba red;
        red.r = 0x60;
        red.g = 0;
        red.b = 0;
        red.a = 0xC0;
        Rgba white;
        white.r = 0xC0;
        white.g = 0xC0;
        white.b = 0xC0;
        white.a = 0xFF;
        LerpColor(&barColor, &red, &white, flash);
        WriteColoredSpritePacket(barColor.r, barColor.g, barColor.b, barColor.a, layout.x, layout.y,
                                 layout.x + layout.w, layout.y + layout.h, &g_gsPacketWriter);
    }
    PushFontScale(self->font, self->scale, self->scale);
    self->font->DrawTurned(self->x, self->y, BOSS_GAUGE_GLYPH_OUTLINE, layout.color.word, &g_gsPacketWriter);
    f32 dx = 0.0f;
    f32 dy = 0.0f;
    if (shaking) {
        dx = Sine(g_gameClock.elapsed * 40.0f) * 8.0f;
        dy = Cosine(g_gameClock.elapsed * 15.0f) * 4.0f;
    }
    layout.x = self->x + self->faceX + dx;
    layout.y = self->y + self->faceY + dy;
    layout.w = 0.0f;
    layout.h = 0.0f;
    layout.horizontalAlign = TEXT_ALIGN_CENTER;
    layout.verticalAlign = TEXT_ALIGN_CENTER;
    char face[2] = { self->segmentsLeft + BOSS_GAUGE_GLYPH_FIRST_FACE, 0 };
    DrawFontString(self->font, face, &layout, NULL, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// The font the captions' frames are cut from.
#define SCREEN_ELEMENT_FRAME_FONT FONT_ID_COUNTER

FrameStyle g_framedCaptionStyle = {NULL};

// Sets up the caption, its font a little larger than the default one.
void InitFramedCaption(FramedCaption* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(1.25f, 1.25f);
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_framedCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

#ifndef VERSION_EU
// Sets the caption's text (null for none) and sizes the caption to it, a caption without one having no
// height.
void SetFramedCaptionText(FramedCaption* self, const ElementChar* text)
{
    if (text && GetStringLength(text)) {
        CopyString(self->text, text);
    } else {
        self->text[0] = 0;
    }
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(self->text, self->font);
    f32 width, height;
    MeasureText(&reader, 0.0f, &width, &height);
    SetScreenElementSize(self, width, self->text[0] != 0 ? height : 0.0f);
    PopFontScale(self->font);
}
#endif

// Draws the caption's frame and text, both faded by its blend.
void DrawFramedCaption(FramedCaption* self)
{
    Rgba color;
    LayoutBuilder layout;

    if (self->text[0] != 0) {
        color = self->color;
        color.a = (u8)((f32)color.a * self->blend);
#ifdef VERSION_EU
        layout.Set(self->x, self->y, self->w, self->h, color.word, &self->lines, TEXT_ALIGN_START,
                   TEXT_ALIGN_START);
#else
        layout.Set(self->x, self->y, self->w, self->h, color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
#endif
        if (self->frame) {
            // The style is shared: its color is put back
            Rgba styleColor = self->frame->color;
            self->frame->color.a = (u8)((f32)self->frame->color.a * self->blend);
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = styleColor;
        }
        PushFontScale(self->font, self->scale, self->scale);
        GameTextReader reader(self->text, self->font);
        DrawReaderText(&reader, &layout);
        PopFontScale(self->font);
    }
}

FrameStyle g_slidingCaptionStyle = {NULL};

// Sets up the caption, translucent and its font a little smaller than the default one.
void InitSlidingCaption(SlidingCaption* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(0.9f, 0.9f);
    self->color.word = TEXT_COLOR_TRANSLUCENT;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_slidingCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

// Sets the caption's text: at once while it is hidden; otherwise a different text waits, by its
// pointer, and the caption slides out first.
void SetSlidingCaptionText(SlidingCaption* self, const ElementChar* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetElementText(self, text);
        break;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        if (CompareElementTexts(self->text, text) != 0) {
            self->pendingText = text;
            self->pending = 1;
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
        }
        break;
    }
}

// Sets a caption's waiting text.
template <class Caption>
static inline void TakePendingText(Caption* self)
{
    self->pending = 0;
    SetElementText(self, self->pendingText);
}

// Changes the caption's mode. A caption that has slid out with a text waiting slides in again with it.
void SetSlidingCaptionMode(SlidingCaption* self, s32 mode)
{
    if (self->pending && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        TakePendingText(self);
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    SetScreenElementMode(self, mode);
}

// Returns whether the caption and another element are on the screen together. A caption that is changing its
// text always counts.
s32 IsSlidingCaptionOnScreenWith(SlidingCaption* self, ScreenElement* other)
{
    return AreScreenElementsTogether(self, other) || self->pending;
}

// Shows the caption, unless it is changing its text: then it comes back by itself.
void ShowSlidingCaption(SlidingCaption* self)
{
    if (self->mode != SCREEN_ELEMENT_MODE_SLIDING_OUT || !self->pending) {
        ShowScreenElement(self);
    }
}

// Hides the caption; one that is changing its text only forgets the new one.
void HideSlidingCaption(SlidingCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->pending) {
        self->pending = 0;
    } else {
        HideScreenElement(self);
    }
}

// Draws the caption. While it slides, its letters come from its hidden place one after the other: letter
// i is in place at blend (i + 1) / length.
void DrawSlidingCaption(SlidingCaption* self)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_SHOWN:
        DrawScreenElementText(self);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    s32 length = GetElementTextLength(self->text);
    if (length == 0) {
        return;
    }
    f32 shownX = self->shownX;
    f32 hiddenX = self->hiddenX;
    f32 progress = ClampFloatSelect(self->blend / (1.0f / (f32)length), 0.0f, 1.0f);
    f32 rest = 1.0f - progress;
    // The frame starts with the first letter and stretches from the hidden place
    if (self->frame) {
        s32 gray = TEXT_COLOR_NO_TINT;
        MenuLayout layout(shownX * progress + hiddenX * rest, self->y,
                          shownX * self->blend + hiddenX * (1.0f - self->blend) + self->w, self->h, gray,
                          TEXT_ALIGN_START, TEXT_ALIGN_START);
        DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
    }
    // Each letter slides in a step after the one before it
    self->font->Begin(NULL, &g_gsPacketWriter);
    for (s32 i = 0; i < length; i++) {
        s32 ch = self->text[i];
        progress = ClampFloatSelect(self->blend / ((f32)(i + 1) / (f32)length), 0.0f, 1.0f);
        rest = 1.0f - progress;
        self->font->Draw(progress * shownX + rest * hiddenX, self->shownY, ch, self->color.word,
                         &g_gsPacketWriter);
        f32 advance = self->font->Width(ch);
        shownX += advance;
        hiddenX += advance;
    }
    self->font->End(NULL, &g_gsPacketWriter);
}

FrameStyle g_locationCaptionStyle = {NULL};

// Sets up the caption, without an announcement or a text waiting.
void InitLocationCaption(LocationCaption* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_DEFAULT)->Clone(1.0f, 1.0f);
    self->scale = 0.8f;
    self->outTime = 0.5f;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_locationCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

// Sets the caption's text: at once while it is hidden; otherwise a different text is copied to wait and
// the caption slides out first.
void SetLocationCaptionText(LocationCaption* self, const ElementChar* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetElementText(self, text);
        break;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        if (self->pending || CompareElementTexts(self->text, text) != 0) {
            self->pending = 1;
            if (text) {
                CopyElementText(self->pendingText, text);
            } else {
                self->pendingText[0] = 0;
            }
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
        }
        break;
    }
}

// Writes the icons of the goals a level has (LevelFlag bits: treasure key, vault, Master Thief Sprint),
// in color when it is done and as an outline otherwise. The best time left of a beaten sprint follows
// its hourglass, as tenths below a second, else as minutes:seconds.
void FormatLevelGoalIcons(char* text, const LevelProgress* progress, u32 goals)
{
    u32 done = progress->flags;
    *text = 0;
    if (goals & LEVEL_FLAG_KEY) {
        text += FormatToString(text, "&3%s&.", (done & LEVEL_FLAG_KEY) ? "k" : "l");
    }
    if (goals & LEVEL_FLAG_VAULT) {
        if (goals & LEVEL_FLAG_KEY) {
            *text++ = ' ';
        }
        text += FormatToString(text, "&3%s&.", (done & LEVEL_FLAG_VAULT) ? "v" : "w");
    }
    if (goals & LEVEL_FLAG_SPRINT) {
        if (goals & (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT)) {
            *text++ = ' ';
        }
        text += FormatToString(text, "&1%s", (done & LEVEL_FLAG_SPRINT) ? "h" : "i");
        if (done & LEVEL_FLAG_SPRINT) {
            f32 timeLeft = progress->sprintBestTimeLeft;
            if (timeLeft < 1.0f) {
                FormatToString(text, "^10~b2a83d0.%d~.^.", (s32)(timeLeft * 10.0f));
            } else {
                s32 seconds = (s32)timeLeft;
                s32 minutes = seconds / 60;
                seconds %= 60;
                FormatToString(text, "^10~b2a83d%d:%02d~.^.", minutes, seconds);
            }
        }
        AppendString(text, "&.");
    }
}

// Sets the element's text to a level's name and goals by the level's id, or to "<unknown>" for
// LEVEL_NONE.
void SetElementTextToLevelId(ScreenElement* self, s32 levelId)
{
    if (levelId != LEVEL_NONE) {
#ifdef VERSION_EU
        SetElementWideTextToLevel(self, LEVEL_EPISODE(levelId), LEVEL_INDEX(levelId));
#else
        SetElementTextToLevel(self, LEVEL_EPISODE(levelId), LEVEL_INDEX(levelId));
#endif
    } else {
#ifdef VERSION_EU
        SetScreenElementByteText(self, "<unknown>");
#else
        self->vt->setText(self, "<unknown>");
#endif
    }
}

#ifndef VERSION_EU
// Sets the element's text to a level's name followed by the icons of its goals.
void SetElementTextToLevel(ScreenElement* self, s32 episode, s32 level)
{
    char icons[64];
    char text[64];
    s32 levelId = LEVEL_ID(episode, level);

    FormatLevelGoalIcons(icons, &g_saveData->episodes[episode].levels[level], GetLevelGoals(levelId));
    if (GetStringLength(icons)) {
        FormatToString(text, "%s%s%s", GetLevelName(levelId), GetStringLength(icons) ? " " : "", icons);
    } else {
        CopyString(text, GetLevelName(levelId));
    }
    self->vt->setText(self, text);
}
#endif

#ifdef VERSION_EU
// Sets the element's text to a level's name followed by the icons of its goals.
void SetElementWideTextToLevel(ScreenElement* self, s32 episode, s32 level)
{
    u16 text[128];
    char icons[64];
    s32 levelId = LEVEL_ID(episode, level);
    LevelProgress* record = &g_saveData->episodes[episode].levels[level];
    u32 goals = GetLevelGoals(levelId);
    CopyWideString(text, GetLevelName(levelId));
    FormatLevelGoalIcons(icons, record, goals);
    if (GetStringLength(icons) != 0) {
        AppendStringToWide(text, " ");
        AppendStringToWide(text, icons);
    }
    self->vt->setText(self, text);
}
#endif

// The episodes' titles; PAL's are the ids of their first movies' titles.
#ifdef VERSION_EU
const char* g_episodeTitles[] = {
    (const char*)-1,
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_TIDE_OF_TERROR),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_SUNSET_SNAKE_EYES),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_VICIOUS_VOODOO),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_FIRE_IN_THE_SKY),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_COLD_HEART_OF_HATE)
};
#else
const char* g_episodeTitles[] = {
    "", "Tide of Terror", "Sunset Snake Eyes", "Vicious Voodoo", "Fire in the Sky", "The Cold Heart of Hate"
};
#endif

#ifndef VERSION_EU
// Sets the element's text to an episode's title and, for each goal its levels have, how many of how
// many are done: treasure keys, vaults and Master Thief Sprints.
void SetEpisodeSummaryText(ScreenElement* self, s32 episode)
{
    char text[SCREEN_ELEMENT_TEXT_CAPACITY];
    s32 keys, vaults, sprints;
    CountEpisodeGoals(episode, &keys, &vaults, &sprints);
    EpisodeProgress* record = &g_saveData->episodes[episode];
    CopyString(text, g_episodeTitles[episode]);
    char* end = text + GetStringLength(text);
    if (keys) {
        end += FormatToString(end, " &1%d^10~b2a83d/%d~.^.&.&3k&.", record->keysFound, keys);
    }
    if (vaults) {
        end += FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.&.&3v&.", keys ? " " : "", record->vaultsOpened,
                              vaults);
    }
    if (sprints) {
        FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.h&.", (keys || vaults) ? " " : "",
                       record->sprintsBeaten, sprints);
    }
    self->vt->setText(self, text);
}
#endif

#ifdef VERSION_EU
// Sets the element's text to an episode's title and, for each goal its levels have, how many of how
// many are done: treasure keys, vaults and Master Thief Sprints.
void SetEpisodeSummaryWideText(ScreenElement* self, s32 episode)
{
    char counts[128];
    u16 text[128];
    s32 keys, vaults, sprints;
    CountEpisodeGoals(episode, &keys, &vaults, &sprints);
    EpisodeProgress* record = &g_saveData->episodes[episode];
    char* end = counts;
    counts[0] = 0;
    if (keys) {
        end += FormatToString(end, " &1%d^10~b2a83d/%d~.^.&.&3k&.", record->keysFound, keys);
    }
    if (vaults) {
        end += FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.&.&3v&.", keys ? " " : "", record->vaultsOpened,
                              vaults);
    }
    if (sprints) {
        FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.h&.", (keys || vaults) ? " " : "",
                       record->sprintsBeaten, sprints);
    }
    CopyWideString(text, GetTextTableEntry((s32)g_episodeTitles[episode]));
    AppendStringToWide(text, counts);
    self->vt->setText(self, text);
}
#endif

// Changes the caption's mode. A caption that has slid out with a text waiting slides in again with it;
// one that is hidden for good is no longer an announcement.
void SetLocationCaptionMode(LocationCaption* self, s32 mode)
{
    if (self->pending && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        TakePendingText(self);
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->announcing = 0;
    }
    SetScreenElementMode(self, mode);
}

// Shows the caption, unless it is changing its text: then it comes back by itself.
void ShowLocationCaption(LocationCaption* self)
{
    if (self->mode != SCREEN_ELEMENT_MODE_SLIDING_OUT || !self->pending) {
        ShowScreenElement(self);
    }
}

// Hides the caption; one that is changing its text only forgets the new one.
void HideLocationCaption(LocationCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->pending) {
        self->pending = 0;
    } else {
        HideScreenElement(self);
    }
}

// The height of each of the letterbox's bars.
#ifdef VERSION_EU
#define LETTERBOX_HEIGHT 54.305084f
#else
#define LETTERBOX_HEIGHT 66.40001f
#endif
// The tests of a flat sprite over the screen: every pixel passes.
#define SCREEN_TEST_DEPTH_ONLY GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
// A flat translucent sprite: two A+D writes (the tests, the blend), its color and two corners.
#define SCREEN_SPRITE_REGS GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2)

// Draws the caption over a dark bar along the bottom of the screen, or, for an announcement, on the
// letterbox's.
void DrawLocationCaption(LocationCaption* self)
{
    Rgba color;
    LayoutBuilder layout;
    f32 fade;
    f32 dropY;

    if (self->text[0] == 0) {
        return;
    }
    // The Binocucom's view covers it
    if (g_binocucomScreen.mode != SCREEN_ELEMENT_MODE_HIDDEN
        && (g_binocucomScreen.state == BINOCUCOM_STATE_LOOK
            || g_binocucomScreen.state == BINOCUCOM_STATE_CONVERSATION)) {
        return;
    }
    // An announcement drops with the letterbox's bar; other captions fade
    if (self->announcing) {
        fade = 1.0f;
        dropY = (1.0f - g_letterboxElement.blend) * LETTERBOX_HEIGHT;
    } else {
        fade = self->blend;
        dropY = 0.0f;
    }
    color = self->color;
    color.a = (u8)(s32)((f32)color.a * fade);
#ifdef VERSION_EU
    layout.Set(self->shownX, self->shownY + dropY, self->w, self->h, color.word, NULL, TEXT_ALIGN_START,
               TEXT_ALIGN_START);
#else
    layout.Set(self->shownX, self->shownY + dropY, self->w, self->h, color.word, TEXT_ALIGN_START,
               TEXT_ALIGN_START);
#endif
    // A caption that is no announcement sits on a translucent black bar the height of the letterbox's,
    // unfaded over the map
    if (!self->announcing) {
        GifWriter* gs = &g_gsPacketWriter;
        f32 barFade = fade;
        if (g_warpMenu.open && g_warpMenu.current
            && g_warpMenu.current->mode == WARP_PAGE_BROWSING) {
            barFade = 1.0f;
        }
        Rgba black;
        black.r = 0;
        black.g = 0;
        black.b = 0;
        black.a = (u8)(s32)(barFade * 64.0f);
        f32 barTop = dropY + SCREEN_HEIGHT - LETTERBOX_HEIGHT;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, SCREEN_SPRITE_REGS);
        AddGifRegisterWrite(gs, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRgbaEntry(gs, black.word);
        AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(barTop), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    }
    PushFontScale(self->font, self->scale, self->scale);
    GameTextReader reader(self->text, self->font);
    DrawReaderText(&reader, &layout);
    PopFontScale(self->font);
}

// Sets up the replay prompt: Bentley's icon, with no briefing to replay.
void InitReplayPromptElement(ReplayPromptElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER)->Clone(1.0f, 1.0f);
#ifdef VERSION_EU
    SetScreenElementByteText(self, "B");
#else
    self->vt->setText(self, "B");
#endif
    self->owner = NULL;
}

// Updates the replay prompt each frame: it shows during play while there is a briefing to replay, no
// menu is up and Sly is not hanging from or sneaking along something.
void UpdateReplayPromptElement(ReplayPromptElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->owner && (!g_player || g_player->state != PLAYER_STATE_CONTEXT)
        && g_elementStack.state == ELEMENT_STACK_PLAY && g_elementStack.count < 2) {
        self->vt->show(self);
    } else {
        self->vt->hide(self);
    }
}

// Draws Bentley's icon and, pulsing over it, the L1 button that replays his briefing.
void DrawReplayPromptElement(ReplayPromptElement* self)
{
    DrawScreenElementText(self);
    LayoutBuilder layout;
    s32 gray = TEXT_COLOR_NO_TINT;
    f32 pulse = Cosine(WrapAngle(g_gameClock.elapsed * 8.0f)) * 0.5f + 0.5f;
    Font* font = GetFontById(FONT_ID_BUTTON_ICONS);
    f32 glyphScale = pulse * 0.1f + 0.5f;
    PushFontScale(font, glyphScale, glyphScale);
    f32 width = MeasureFontString(font, "L");
    f32 height = (f32)font->height * font->sy;
#ifdef VERSION_EU
    layout.Set(self->x + 2.0f + self->w * 0.5f - width * 0.5f,
               self->y + 14.0f + self->h * 0.5f - height * 0.5f, width, height, gray,
               NULL, TEXT_ALIGN_START, TEXT_ALIGN_START);
#else
    layout.Set(self->x + 2.0f + self->w * 0.5f - width * 0.5f,
               self->y + 14.0f + self->h * 0.5f - height * 0.5f, width, height, gray,
               TEXT_ALIGN_START, TEXT_ALIGN_START);
#endif
    DrawFontString(font, "L", &layout, NULL, &g_gsPacketWriter);
    PopFontScale(font);
}

// Sets up the letterbox, its bars taking half a second to slide out.
void InitLetterboxElement(LetterboxElement* self)
{
    SetupScreenElementText(self);
    self->outTime = 0.5f;
}

// Changes the letterbox's mode, as the screen fade allows. While the screen fades out the bars stay as
// they are. While it fades in they show only on entering a new level, whose name and goals the
// location caption then announces (but in Paris, or when a step sequence is about to talk). The
// announcement and the saving icon go away with the bars.
void SetLetterboxElementMode(LetterboxElement* self, s32 mode)
{
    if (self->mode != mode) {
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT
            && (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT || mode == SCREEN_ELEMENT_MODE_HIDDEN)) {
            mode = self->mode;
        }
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_IN) {
            if (IsArrivingOrShown(mode)) {
                mode = SCREEN_ELEMENT_MODE_HIDDEN;
                if ((g_worldLoadRequest.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0) {
                    mode = SCREEN_ELEMENT_MODE_SHOWN;
                    if (g_saveData->episodeIndex != EPISODE_PROLOGUE && !g_binocucomScreen.sequence) {
                        LocationCaption* caption = &g_locationCaption;
                        caption->pending = 0;
                        caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_HIDDEN);
#ifdef VERSION_EU
                        SetElementWideTextToLevel(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
#else
                        SetElementTextToLevel(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
#endif
                        caption->announcing = 1;
                        SetScreenElementHoldTime(caption, 0.0f);
                        caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_SHOWN);
                    }
                }
            }
        }
        if (self->mode != mode && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            if (g_locationCaption.announcing) {
                g_locationCaption.vt->setMode(&g_locationCaption, SCREEN_ELEMENT_MODE_HIDDEN);
            }
            if (g_savingIconElement.withLetterbox) {
                g_savingIconElement.vt->setMode(&g_savingIconElement, SCREEN_ELEMENT_MODE_HIDDEN);
            }
        }
    }
    SetScreenElementMode(self, mode);
}

// Draws the letterbox's black bars across the top and the bottom of the screen.
void DrawLetterboxElement(LetterboxElement* self)
{
    f32 barHeight = self->blend * LETTERBOX_HEIGHT;
    f32 bottomBarTop = SCREEN_HEIGHT - barHeight;
    BeginGifTag(&g_gsPacketWriter, GS_PRIM_SPRITE, 7,
                GIF_REGS7(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2,
                          GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(&g_gsPacketWriter, 0x80000000);     // black
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(barHeight),
                    GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(bottomBarTop), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT),
                    GS_DEPTH_NEAREST, 0);
}

f32 g_titleFontScaleX = 0.9f;
f32 g_titleFontScaleY = 0.9f;
FrameStyle g_titleStyle = {NULL};

// The logo's size on the screen.
#define TITLE_LOGO_WIDTH 366.75f
#define TITLE_LOGO_HEIGHT 165.75f
// The logo's tests: it covers everything and leaves the depth as it was.
#define TITLE_LOGO_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
// The logo's texture is filtered both ways and clamped on both axes.
#define TITLE_LOGO_TEX1 GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR)
#define TITLE_LOGO_CLAMP GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP)

// Sets up the title: the logo, or the game's name as text without its picture.
void InitTitleElement(TitleElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_titleFontScaleX, g_titleFontScaleY);
    if (GetFontById(FONT_ID_COUNTER)) {
        self->frame = &g_titleStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->logo = FindMaterial(TITLE_LOGO_MATERIAL);
    if (self->logo) {
        SetScreenElementSize(self, TITLE_LOGO_WIDTH, TITLE_LOGO_HEIGHT);
    } else {
#ifdef VERSION_EU
        u16* text = GetTextTableEntry(PAL_TEXT_GAME_TITLE);
        self->vt->setText(self, text);
#else
        self->vt->setText(self, "Sly Cooper\nand the Thievius Raccoonus");
#endif
    }
}

// Draws the logo, or the title's text without it.
void DrawTitleElement(TitleElement* self)
{
    if (self->logo) {
        TextureSet* textures = self->logo->textureSets;
        ImageRecord* image = textures->images[0];
        u64 tex0 = GetTextureTex0(textures, 0, 0);
        BeginGifTag(&g_gsPacketWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_UV, 10,
                    GIF_REGS10(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD,
                               GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2));
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, TITLE_LOGO_TEST);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEX0_1, tex0);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEX1_1, TITLE_LOGO_TEX1);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_CLAMP_1, TITLE_LOGO_CLAMP);
        AlignedRgba color;
        color.word = 0x80808080;    // untinted, opaque
        AddGifRgbaEntry(&g_gsPacketWriter, color.word);
        // The picture is stored upside down
        AddGifUvEntry(&g_gsPacketWriter, 0, image->height << 4);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(self->x), ScreenToGs::Y(self->y), 0, 0);
        AddGifUvEntry(&g_gsPacketWriter, image->width << 4, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(self->x + self->w),
                        ScreenToGs::Y(self->y + self->h), 0, 0);
    } else {
        DrawScreenElementText(self);
    }
}

f32 g_titlePromptFontScaleX = 0.7f;
f32 g_titlePromptFontScaleY = 0.6f;
// The prompt's lines; PAL's are text ids.
#ifdef VERSION_EU
const char* g_titlePromptLines[] = {
    (const char*)PAL_TEXT_PROMPT_NEW_GAME,
    (const char*)PAL_TEXT_PROMPT_RESUME_GAME,
    (const char*)PAL_TEXT_PROMPT_MENU
};
const char* g_noControllerText = NULL;     // PAL shows PAL_TEXT_NO_CONTROLLER instead
#else
const char* g_titlePromptLines[] = {
    "Press START button for New Game", "Press START button to Resume Game", "Press SELECT button for Menu"
};
const char* g_noControllerText = "No Controller";
#endif
FrameStyle g_titlePromptStyle = {NULL};

// The lines of g_titlePromptLines.
enum TitlePromptLine {
    TITLE_PROMPT_LINE_NEW_GAME = 0,
    TITLE_PROMPT_LINE_RESUME_GAME = 1,
    TITLE_PROMPT_LINE_MENU = 2
};

// Sets up the prompt with the text for the controller and the newest save.
void InitTitlePromptElement(TitlePromptElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_titlePromptFontScaleX, g_titlePromptFontScaleY);
    if (GetFontById(FONT_ID_COUNTER)) {
        self->frame = &g_titlePromptStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->offersResume = 0;
    s32& connected = self->controllerConnected;
    connected = g_padConnectionMode == PAD_MODE_READY;
    self->offersResume = g_memoryCardNewestSlot && g_memoryCardNewestSlot->data.totalTime != 0.0f;
#ifdef VERSION_EU
    RebuildTitlePromptWideText(self);
#else
    RebuildTitlePromptText(self);
#endif
}

#ifndef VERSION_EU
// Rebuilds the prompt's text: in gray what START does over what SELECT does, or in red that there is no
// controller.
void RebuildTitlePromptText(TitlePromptElement* self)
{
    Rgba color;

    if (self->controllerConnected) {
        color.r = 0x6F;
        color.g = 0x6F;
        color.b = 0x6F;
        color.a = 0xFF;
        self->color = color;
        const char* startLine = g_titlePromptLines[self->offersResume ? TITLE_PROMPT_LINE_RESUME_GAME
                                                                      : TITLE_PROMPT_LINE_NEW_GAME];
        FormatToString(self->text, "%s\n%s", startLine, g_titlePromptLines[TITLE_PROMPT_LINE_MENU]);
    } else {
        color.r = 0x6F;
        color.g = 0x1F;
        color.b = 0x1F;
        color.a = 0xFF;
        self->color = color;
        CopyString(self->text, g_noControllerText);
    }
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(self->text, self->font);
    f32 width = MeasureTextWidth(&reader);
    f32 height = MeasureTextHeight(&reader, 0.0f);
    SetScreenElementSize(self, width, height);
    PopFontScale(self->font);
}
#endif

#ifndef VERSION_EU
// Changes the prompt's mode. A prompt that has slid out with a new text due slides in again with it.
void SetTitlePromptElementMode(TitlePromptElement* self, s32 mode)
{
    if (self->pending && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->pending = 0;
        RebuildTitlePromptText(self);
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    SetScreenElementMode(self, mode);
}
#endif

#ifdef VERSION_EU
// Rebuilds the prompt's text: in gray what START does over what SELECT does and, with a choice of
// languages, what Triangle does, or in red that there is no controller.
void RebuildTitlePromptWideText(TitlePromptElement* self)
{
    u16 text[256];
    Rgba color;
    if (self->controllerConnected) {
        color.r = 0x6F;
        color.g = 0x6F;
        color.b = 0x6F;
        color.a = 0xFF;
        self->color = color;
        CopyWideString(text,
                       GetTextTableEntry((s32)g_titlePromptLines[self->offersResume
                                         ? TITLE_PROMPT_LINE_RESUME_GAME : TITLE_PROMPT_LINE_NEW_GAME]));
        AppendStringToWide(text, "\n");
        AppendWideString(text, GetTextTableEntry((s32)g_titlePromptLines[TITLE_PROMPT_LINE_MENU]));
        if (g_languageCount >= 2) {
            AppendStringToWide(text, "\n");
            AppendWideString(text, GetTextTableEntry(PAL_TEXT_PROMPT_LANGUAGE));
        }
    } else {
        color.r = 0x6F;
        color.g = 0x1F;
        color.b = 0x1F;
        color.a = 0xFF;
        self->color = color;
        CopyWideString(text, GetTextTableEntry(PAL_TEXT_NO_CONTROLLER));
    }
    self->vt->setText(self, text);
}
#endif

// Updates the prompt each frame: on the title screen it follows the controller being plugged in or out
// and the memory card's saves.
void UpdateTitlePromptElement(TitlePromptElement* self)
{
    if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        s32 controllerConnected = g_padConnectionMode == PAD_MODE_READY;
        s32 offersResume = g_memoryCard.newestSlot && g_memoryCard.newestSlot->data.totalTime != 0.0f;
        if (!controllerConnected != !self->controllerConnected || !offersResume != !self->offersResume) {
            self->controllerConnected = controllerConnected;
            self->offersResume = offersResume;
#ifdef VERSION_EU
            RebuildTitlePromptWideText(self);
#else
            RebuildTitlePromptText(self);
#endif
        }
    }
    UpdateScreenElementSlide(self);
}

// Draws the prompt pulsing, aligned to the right, coming in with the title.
void DrawTitlePromptElement(TitlePromptElement* self)
{
    LayoutBuilder layout;
    Rgba color;

    f32 pulse = Sine(g_gameClock.elapsed * 3.0f);
    color = self->color;
    color.a = (u8)(s32)((pulse * 0.5f + 0.5f) * 255.0f);
    f32 shown = MinF(g_titleElement.blend, self->blend);
    f32 hidden = 1.0f - shown;
#ifdef VERSION_EU
    layout.Set(hidden * self->hiddenX + shown * self->shownX, hidden * self->hiddenY + shown * self->shownY,
               self->w, self->h, color.word, &self->lines, TEXT_ALIGN_END, TEXT_ALIGN_START);
#else
    layout.Set(hidden * self->hiddenX + shown * self->shownX, hidden * self->hiddenY + shown * self->shownY,
               self->w, self->h, color.word, TEXT_ALIGN_END, TEXT_ALIGN_START);
#endif
    if (self->frame) {
        DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
    }
    PushFontScale(self->font, self->scale, self->scale);
    GameTextReader reader(self->text, self->font);
    DrawReaderText(&reader, &layout);
    PopFontScale(self->font);
}

// A line's tests. With the depth test it is drawn only where it is nearer than what is there, and
// leaves the depth as it was; without it, it covers everything.
#define LINE_TEST_FLAGS GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, 0)
#define GS_TEST_ATE 1
#define GS_TEST_ZTST(method) ((method) << 17)

// Draws a line between two points in GS coordinates, blended when its color is not opaque, and with
// depthTest only where nothing is in front of it.
void DrawLineSegment(s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, const Rgba* color, s32 depthTest)
{
    BeginGifTag(&g_gsPacketWriter, color->a < 0xFF ? GS_PRIM_LINE | GS_PRIM_BLEND : GS_PRIM_LINE, 4,
                GIF_REGS4(GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1,
                        (u64)(depthTest ? LINE_TEST_FLAGS | GS_TEST_ATE : LINE_TEST_FLAGS)
                        | (depthTest ? GS_TEST_ZTST(GS_ZTEST_GREATER) : GS_TEST_ZTST(GS_ZTEST_ALWAYS)));

    // The alpha is halved, rounding up, to the GS's 0 to 128
    AddGifRgbaEntry(&g_gsPacketWriter,
                    ((u32)((color->a + 1) & 0x1FE) << 23) | (color->b << 16) | (color->g << 8) | color->r);
    AddGifXyzfEntry(&g_gsPacketWriter, x0, y0, z0, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, x1, y1, z1, 0);
    g_gsPacketWriter.Close(0);
}

// A beat glyph pops up to its peak size, then settles at its own size this many seconds later.
f32 g_beatGlyphSettleTime = 0.1f;
f32 g_beatGlyphPeakScale = 1.3f;

// Sly's head marks his answers. The counters' font has no 'K', so no glyph shows for Mz. Ruby's calls.
#define MZ_RUBY_CALL_GLYPH 'K'
#define MZ_RUBY_RESPONSE_GLYPH 'L'

// Sets up one of the two beat glyphs of Mz. Ruby's game.
#ifdef VERSION_EU
void InitBeatGlyphElement(BeatGlyphElement* self)
{
    u16 glyph[2];
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    if (self == &g_mzRubyResponseGlyphElement) {
        glyph[0] = MZ_RUBY_RESPONSE_GLYPH;
        glyph[1] = 0;
    } else if (self == &g_mzRubyCallGlyphElement) {
        glyph[0] = MZ_RUBY_CALL_GLYPH;
        glyph[1] = 0;
    }
    self->vt->setText(self, glyph);
}
#else
void InitBeatGlyphElement(BeatGlyphElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    if (self == &g_mzRubyResponseGlyphElement) {
        FormatToString(self->text, "%c", MZ_RUBY_RESPONSE_GLYPH);
    } else if (self == &g_mzRubyCallGlyphElement) {
        FormatToString(self->text, "%c", MZ_RUBY_CALL_GLYPH);
    }
    PushFontScale(self->font, g_beatGlyphPeakScale, g_beatGlyphPeakScale);
    self->w = MeasureFontString(self->font, self->text);
    self->h = (f32)self->font->height * self->font->sy;
    PopFontScale(self->font);
}
#endif

// Draws a beat glyph. It pops up along a parabola in the time from its peak and settles at its size.
void DrawBeatGlyphElement(ScreenElement* self)
{
    PopCurve curve;
    f32 size;
    curve.peak = g_beatGlyphPeakScale;
    curve.zeroFloor = 0;
    curve.curvature = (1.0f - g_beatGlyphPeakScale) / (g_beatGlyphSettleTime * g_beatGlyphSettleTime);
    // The curvature is negative; the FPU takes the root of the magnitude
    f32 peakTime = Fpu::Sqrt(g_beatGlyphPeakScale / curve.curvature);
    f32 age = g_gameClock.elapsed - self->modeSince;
    if (peakTime + g_beatGlyphSettleTime < age) {
        size = 1.0f;
    } else {
        f32 sincePeak = age - peakTime;
        size = MaxF(curve.floor, curve.peak + sincePeak * (sincePeak * curve.curvature));
    }
    size *= self->scale;
    if (!(size <= 0.0f)) {
        PushFontScale(self->font, size, size);
#ifdef VERSION_EU
        // Bug: the size is never set. The text does without it, as it starts at the layout's corner.
        f32 width;
        f32 height;
        PalTextReader reader(self->text, self->font);
        LayoutBuilder layout(self->x, self->y, width, height, self->color.word, NULL, TEXT_ALIGN_START,
                             TEXT_ALIGN_START);
        DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#else
        f32 width = MeasureFontString(self->font, self->text);
        f32 height = (f32)self->font->height * self->font->sy;
        LayoutBuilder layout(self->x, self->y, width, height, self->color.word, TEXT_ALIGN_START,
                             TEXT_ALIGN_START);
        DrawFontString(self->font, self->text, &layout, NULL, &g_gsPacketWriter);
#endif
        PopFontScale(self->font);
    }
}

f32 g_savingIconScale = 0.7f;

// Sets up the saving icon. Its text only sizes it, and is then cleared so that the element's own draw
// method draws nothing: DrawAllScreenElements draws the icon over everything (DrawSavingIconElement).
void InitSavingIconElement(SavingIconElement* self)
{
    ElementChar glyph[2];
    SetupScreenElementText(self);
    SetScreenElementSlideInTime(self, 0.25f);
    SetScreenElementSlideOutTime(self, 0.25f);
    SetScreenElementHoldTime(self, 0.0f);
    self->font = GetFontById(FONT_ID_BUTTON_ICONS);
    SetScreenElementScale(self, g_savingIconScale);
    glyph[0] = GetSavingIconGlyph();
    glyph[1] = 0;
    self->vt->setText(self, glyph);
    self->text[0] = 0;
}

// Changes the icon's mode. A hidden icon no longer goes with the letterbox.
void SetSavingIconElementMode(SavingIconElement* self, s32 mode)
{
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->withLetterbox = 0;
    }
    SetScreenElementMode(self, mode);
}

// Draws the saving icon, Sly's mask blinking, and the completion percent. Shown with the letterbox it
// drops with its bar for the first 2 seconds; otherwise it stays a second at least and until the save
// has ended.
void DrawSavingIconElement(SavingIconElement* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    f32 age = g_gameClock.elapsed - self->modeSince;
    if (self->mode == SCREEN_ELEMENT_MODE_SHOWN && g_letterboxElement.mode == self->mode) {
        self->withLetterbox = age < 2.0f;
    }
    f32 dropY;
    if (self->withLetterbox) {
        dropY = (1.0f - g_letterboxElement.blend) * LETTERBOX_HEIGHT;
    } else {
        dropY = 0.0f;
        if (self->mode == SCREEN_ELEMENT_MODE_SHOWN && age > 1.0f
            && !IsBackgroundJobRunning(&g_backgroundJob)) {
            self->vt->hide(self);
        }
    }
    MenuLayout layout(self->x, self->y + dropY, self->w, self->h, self->color.word, TEXT_ALIGN_START,
                      TEXT_ALIGN_START);
    char text[32];
    FormatToString(text, "%c&1^07~b2a83d%d%%&.", GetSavingIconGlyph(), ComputeCompletionPercent(g_saveData));
    PushFontScale(self->font, self->scale, self->scale);
#ifdef VERSION_EU
    PalTextReader reader((u8*)text, self->font);
#else
    TextReader reader(text, self->font);
#endif
    DrawReaderText(&reader, &layout);
    PopFontScale(self->font);
}

const char* g_savingIconGlyphs = "ab";     // Sly's mask, its eyes blue and gold

// Returns the glyph of the saving icon to show now: the next one every fifth of a second.
GlyphChar GetSavingIconGlyph(void)
{
    u32 step = (s32)(g_gameClock.elapsed * 5.0f);
    return g_savingIconGlyphs[step % (u32)GetStringLength(g_savingIconGlyphs)];
}

// The file's static initializer: builds the frame styles of the captions, the title and its prompt.
void ConstructScreenTextStyles(s32 initialize, s32 priority)
{
    if (priority == STATIC_INIT_DEFAULT_PRIORITY && initialize) {
        for (s32 i = ARRAY_COUNT(g_leftPortrait.lines) - 1; i != -1; i--) {
        }
        for (s32 i = ARRAY_COUNT(g_rightPortrait.lines) - 1; i != -1; i--) {
        }
        for (s32 i = OPENING_CREDITS_LINE_COUNT - 1; i != -1; i--) {
        }
        BuildFrameStyle(&g_framedCaptionStyle, FRAME_BOX_OUTLINED, 2, 1, 0.3f);
        BuildFrameStyle(&g_slidingCaptionStyle, FRAME_BOX_OUTLINED, 2, -4, 0.3f);
        BuildFrameStyle(&g_locationCaptionStyle, FRAME_BOX_SHADED, 2, -4, 0.3f);
        BuildFrameStyle(&g_titleStyle, FRAME_BOX_OUTLINED, 2, -4, 0.3f);
        BuildFrameStyle(&g_titlePromptStyle, FRAME_BOX_OUTLINED, 2, -4, 0.3f);
    }
}

void ConstructScreenTextStylesAtStartup(void) __attribute__((constructor));

// Run at start-up, with the static initializers.
void ConstructScreenTextStylesAtStartup(void)
{
    ConstructScreenTextStyles(1, STATIC_INIT_DEFAULT_PRIORITY);
}
