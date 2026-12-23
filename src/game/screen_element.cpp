// SPDX-License-Identifier: CC0-1.0
// The screen elements (screen_element.h): the objects and where each goes on the screen, then the
// methods: the base's, which most tables share, and those of the counters, the timer, the boss gauge,
// the captions, the replay prompt, the letterbox, the title screen's logo and prompt, Mz. Ruby's beat
// glyphs and the saving icon.
#include "common.h"
#include "gs_color.h"
#include "world_load_request.h"
#include "glyph_char.h"
#include "rounded_lerp.h"
#include "frame_style_box.h"
#include "player.h"
#include "world.h"
#include "binocucom.h"
#include "opening_credits.h"
#include "pause_menu.h"
#include "portrait_window.h"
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
#include "gs_color.h"
#include "functions/draw_requests.h"
#include "functions/memory_card.h"
#include "memory_card.h"
#include "functions/math_helpers.h"
#include "functions/material.h"
#include "functions/text_format.h"
#include "functions/string_helpers.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/gif_writer.h"
#include "functions/world.h"
#include "functions/world_load.h"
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

// The elements' margin from the screen's top or bottom edge, or from the element they are anchored
// to, and the saving icon's from the bottom edge.
#ifdef VERSION_EU
#define ELEMENT_MARGIN_Y 14.0f
#define SAVING_ICON_MARGIN_Y 7.0f
#else
#define ELEMENT_MARGIN_Y 20.0f
#define SAVING_ICON_MARGIN_Y 20.0f
#endif
// Where each element goes, by ScreenElementIndex. Along the top: the coins at the left with the race's
// lap and the hacking hits below them, the lives in the middle with the nitros below them, and the
// clue bottles at the right with the keys and then the chests, the race's place or the security
// codes below them. The boss gauge or the skiff's piranhas are at the left; the timer is at the bottom left
// with the sprint's caption above it, the places' names at the bottom right.
ElementPlace g_elementPlaces[SCREEN_ELEMENT_COUNT] = {
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // LETTERBOX
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // BINOCUCOM
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // AIM_RETICLE
    { 0.0f,   ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // LIVES
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // CLUE_BOTTLES
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_CLUE_BOTTLES,    ELEMENT_RELATION_BELOW },  // KEYS
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // COINS
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_KEYS,            ELEMENT_RELATION_BELOW },  // CHEST_COUNT
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MINIGAME_COUNT
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_COINS,           ELEMENT_RELATION_BELOW },  // RACE_LAP
    { 0.0f,   ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_LIVES,           ELEMENT_RELATION_BELOW },  // NITRO_COUNT
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_KEYS,            ELEMENT_RELATION_BELOW },  // RACE_PLACE
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_KEYS,            ELEMENT_RELATION_BELOW },  // HACKING_CODES
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_COINS,           ELEMENT_RELATION_BELOW },  // HACKING_HITS
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // BOSS_GAUGE
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // PIRANHA_COUNT
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // TIMER
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_TIMER,           ELEMENT_RELATION_ABOVE },  // SPRINT_CAPTION
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // BUTTON_HINT
    { -18.0f, -ELEMENT_MARGIN_Y,     SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // SLIDING_CAPTION
    { -18.0f, -ELEMENT_MARGIN_Y,     SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_SLIDING_CAPTION, ELEMENT_RELATION_ABOVE },  // LOCATION_CAPTION
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_BUTTON_HINT,     ELEMENT_RELATION_ABOVE },  // REPLAY_PROMPT
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // WARP_MENU
    { 0.0f,   -2 * ELEMENT_MARGIN_Y, SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // HIDEOUT_CAPTION
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MOVIE_SELECTOR
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // PAUSE_MENU
    { 1.0f,   -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // LEFT_PORTRAIT
    { -1.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // RIGHT_PORTRAIT
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // VAN_TALLY
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // FIRE_SLUG_TALLY
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // TITLE
    { -18.0f, -ELEMENT_MARGIN_Y,     SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // TITLE_PROMPT
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // OPENING_CREDITS
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MZ_RUBY_CALL
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MZ_RUBY_RESPONSE
    { 18.0f,  -SAVING_ICON_MARGIN_Y, SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // SAVING_ICON
    { 0.0f,   -ELEMENT_MARGIN_Y,     SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // COMPLETION_PERCENT
};

// The elements. InstallScreenElements installs their methods.
CounterCaption g_livesCaption;
CounterCaption g_clueBottleCaption;
CounterCaption g_keyCountCaption;
CounterCaption g_coinCountCaption;
CounterCaption g_chestCountCaption;
CounterCaption g_minigameCountCaption;
CounterCaption g_raceLapCaption;
CounterCaption g_nitroCountCaption;
CounterCaption g_racePlaceCaption;
CounterCaption g_hackingCodeCaption;
CounterCaption g_hackingHitsCaption;
BossGauge g_bossGauge;
CounterCaption g_piranhaCountCaption;
TimerElement g_timerElement;
SprintCaption g_sprintCaption;
FramedCaption g_buttonHintElement;
SlidingCaption g_slidingCaption;
LocationCaption g_locationCaption;
ReplayPromptElement g_replayPromptElement;
WarpMenu g_warpMenu;
HideoutCaption g_hideoutCaptionText;
MovieSelector g_movieSelector;
PauseMenu g_pauseMenuElement;
BinocucomScreen g_binocucomScreen;
AimReticle g_aimReticle;
PortraitWindow g_leftPortrait;
PortraitWindow g_rightPortrait;
LetterboxElement g_letterboxElement;
CounterCaption g_vanTallyCaption;
CounterCaption g_fireSlugTallyCaption;
TitleElement g_titleElement;
TitlePromptElement g_titlePromptElement;
OpeningCredits g_openingCredits;
BeatGlyphElement g_mzRubyCallGlyphElement;
BeatGlyphElement g_mzRubyResponseGlyphElement;
SavingIconElement g_savingIconElement;
CounterCaption g_completionPercentCaption;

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

// The string functions of an element's text.
#ifdef VERSION_EU
static inline s32 GetElementTextLength(const GameChar* text)
{
    return GetWideStringLength(text);
}

static inline s32 CompareElementTexts(const GameChar* a, const GameChar* b)
{
    return CompareWideStrings(a, b);
}

static inline void CopyElementText(GameChar* dst, const GameChar* src)
{
    CopyWideString(dst, src);
}

static inline void SetElementText(ScreenElement* element, const GameChar* text)
{
    SetScreenElementWideText(element, text);
}

// Sets the text from a string of bytes.
static inline void SetElementStringText(ScreenElement* element, const char* text)
{
    SetScreenElementByteText(element, text);
}

// Sets the text to a level's name and goals.
static inline void SetElementLevelText(ScreenElement* element, s32 episode, s32 level)
{
    SetElementWideTextToLevel(element, episode, level);
}
#else
static inline s32 GetElementTextLength(const GameChar* text)
{
    return GetStringLength(text);
}

static inline s32 CompareElementTexts(const GameChar* a, const GameChar* b)
{
    return CompareStrings(a, b);
}

static inline void CopyElementText(GameChar* dst, const GameChar* src)
{
    CopyString(dst, src);
}

static inline void SetElementText(ScreenElement* element, const GameChar* text)
{
    SetScreenElementText(element, text);
}

// Sets the text from a string of bytes.
static inline void SetElementStringText(ScreenElement* element, const char* text)
{
    element->vt->setText(element, text);
}

// Sets the text to a level's name and goals.
static inline void SetElementLevelText(ScreenElement* element, s32 episode, s32 level)
{
    SetElementTextToLevel(element, episode, level);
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
    f32 floor;
    f32 curvature;
};

// Returns how far a letter of a sliding caption has come, 0 to 1: it is in place at the blend `end`.
static inline f32 GetLetterProgress(f32 blend, f32 end)
{
    f32 progress = blend / end;
    return progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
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

// The slide's easing, both ways: 2p - p^2.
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
            self->blend = 1.0f - ClampBetween((now - self->modeSince + self->slideOffset) / length, 0.0f, 1.0f);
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

// Whether a character is a digit.
#define IS_DIGIT(ch) ((g_charClassTable + 1)[ch] & CHAR_CLASS_DIGIT)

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
            if (IS_DIGIT(src[1])) {
                dst += FormatToString(dst, "^05" TEXT_GOLD "/");
                src++;
                while (*src != 0 && IS_DIGIT(*src)) {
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

// Sets a layout up for an element's text, which begins at the layout's top.
static inline void SetElementLayout(LayoutBuilder* layout, ScreenElement* self, f32 x, f32 y, f32 w, f32 h,
                                    s32 colorWord, s32 horizontal)
{
#ifdef VERSION_EU
    layout->Set(x, y, w, h, colorWord, &self->lines, horizontal, TEXT_ALIGN_START);
#else
    layout->Set(x, y, w, h, colorWord, horizontal, TEXT_ALIGN_START);
#endif
}

// Sets the size the element's text is measured and drawn at.
void SetScreenElementScale(ScreenElement* self, f32 scale)
{
    self->scale = scale;
}

// Draws a text element: its frame, if it has one, then its text. An element with no text draws nothing.
void DrawScreenElementText(ScreenElement* self)
{
    if (self->text[0] != 0) {
        LayoutBuilder layout;
        SetElementLayout(&layout, self, self->x, self->y, self->w, self->h, self->color.word, TEXT_ALIGN_START);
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
        self->slideOffset = mode == SCREEN_ELEMENT_MODE_SLIDING_IN
            ? self->blend * self->vt->slideInTime(self)
            : (1.0f - self->blend) * self->vt->slideOutTime(self);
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

// Works out an element's shown place in the free area, on a whole screen line.
// Bug: a centered element is centered from the screen's corner, not from the free area's. No centered
// element has an anchor on the side that would show it.
static inline void PlaceShownElement(ScreenElement* self, f32 left, f32 top, f32 right, f32 bottom)
{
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
}

// Works out an element's hidden place, past the edge it slides in from.
static inline void PlaceHiddenElement(ScreenElement* self)
{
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
}

// Moves an element that is hidden or shown to its place at once.
static inline void MoveRestingElement(ScreenElement* self)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_SHOWN:
        self->x = self->shownX;
        self->y = self->shownY;
        break;
    case SCREEN_ELEMENT_MODE_HIDDEN:
        self->x = self->hiddenX;
        self->y = self->hiddenY;
        break;
    }
}

// Works out where an element shows and hides (ElementPlace), whenever its size or mode or the place
// of its anchor changes. The shown place is on a whole screen line, the hidden one past the edge it
// slides in from. A resting element moves to its place at once.
void PlaceScreenElement(ScreenElement* self)
{
    ElementPlace* place = self->place;
    f32 left = 0.0f;
    f32 right = SCREEN_WIDTH;
    f32 top = 0.0f;
    f32 bottom = SCREEN_HEIGHT;

    // The free area
    for (; place->anchor != SCREEN_ELEMENT_NONE; place = &g_elementPlaces[place->anchor]) {
        ScreenElement* anchor = g_screenElements[place->anchor];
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
    }
    PlaceShownElement(self, left, top, right, bottom);
    PlaceHiddenElement(self);
    MoveRestingElement(self);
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
    if (self->shownCount < 0) {
        self->shownCount = *self->target;
    } else {
        f32 counted = g_gameClock.dt * self->rate + self->fraction;
        s32 whole = (s32)counted;
        self->fraction = counted - (f32)whole;
        s32 goal = *self->target;
        if (goal < self->shownCount) {
            self->shownCount = MaxInt(goal, self->shownCount - whole);
        } else {
            self->shownCount = MinInt(self->shownCount + whole, goal);
        }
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
        SetScreenElementSize(self, SumTextWidth(&reader), GetFontLineHeight(self->font));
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
    f32 fade = g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN ? g_pauseMenuElement.fade : 1.0f;
    color = self->color;
    color.a = (u8)(fade * 255.0f);
    SetElementLayout(&layout, self, self->x, self->y, self->w, self->h, color.word, TEXT_ALIGN_START);
    PushFontScale(self->font, self->scale, self->scale);
    GameTextReader reader(self->text, self->font);
    DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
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
        s32 stoppedForASecond = g_gameClock.time - self->stateSince >= 1.0f;
        if (IsArrivingOrShown(self->mode) && (self->hideWhenStopped || stoppedForASecond)) {
            self->vt->hide(self);
        }
    } else {
        StepTimer(self, g_gameClock.dt);
    }
}

// Draws the timer: its frame, the stopwatch and the time, in the warning color once it has warned.
void DrawTimerElement(TimerElement* self)
{
    LayoutBuilder layout;
    if (self->text[0] != 0) {
        SetPlacedLayout(&layout, self->x, self->y, self->w, self->h, self->color.word);
        if (self->frame) {
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
        char icon[2];
        icon[0] = TIMER_GLYPH_CLOCK;
        icon[1] = 0;
        DrawFontString(self->font, icon, &layout, NULL, &g_gsPacketWriter);
        // The time follows the stopwatch
        layout.x = self->x + MeasureFontString(self->font, icon);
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

// Shows the timer at startTime, set to count down a second per second to 0, with no warning or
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

// Ticks once a second, or twice in the last ten seconds of a countdown.
static inline void PlayTimerTick(TimerElement* self, s32 second, s32 tenth)
{
    if (self->state == TIMER_STATE_COUNTING && self->rate != 0.0f) {
        if (self->rate < 0.0f && self->time >= 0.0f && self->time < 10.0f) {
            if (tenth != self->lastTenth) {
                if (tenth == 9) {
                    PlaySoundEffect(SOUND_EFFECT_COUNTDOWN_TICK);
                } else if (tenth == 4) {
                    PlaySoundEffect(SOUND_EFFECT_COUNTDOWN_TOCK);
                }
            }
        } else if (second != self->lastSecond) {
            PlaySoundEffect((second & 1) ? SOUND_EFFECT_TICK : SOUND_EFFECT_TOCK);
        }
    }
}

// Advances the time, warns once at warnAt and ends the timer at its limit.
static inline void RunTimer(TimerElement* self, f32 dt)
{
    s32 warn = 0;
    s32 end = 0;
    self->time += dt * self->rate;
    if (self->rate < 0.0f) {
        if (self->warnAt != TIMER_NO_WARNING && self->time <= self->warnAt) {
            warn = 1;
        }
        if (self->time <= self->limit) {
            end = 1;
        }
    } else if (self->rate > 0.0f) {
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
}

// Rebuilds the timer's text when a digit on show changes.
static inline void UpdateTimerText(TimerElement* self, f32 shownTime, s32 oldSecond, s32 oldTenths)
{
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
        char text[16];
        FormatToStringBounded(text, sizeof(text), "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        SetScreenElementByteText(self, text);
#else
        FormatToStringBounded(self->text, sizeof(self->text), "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        PushFontScale(self->font, self->scale, self->scale);
        SetScreenElementSize(self, MeasureFontString(self->font, self->text), GetFontLineHeight(self->font));
        PopFontScale(self->font);
#endif
    }
}

// Steps the timer: ticks once a second, or twice in the last ten seconds of a countdown, advances the
// time, warns once at warnAt and ends at the limit. Its text is rebuilt when a digit on show changes.
void StepTimer(TimerElement* self, f32 dt)
{
    f32 shownTime = fabsf(self->time);
    s32 oldSecond = (s32)shownTime;
    s32 oldTenths = (s32)(shownTime * 10.0f);
    s32 tenthOfSecond = (s32)((shownTime - (f32)oldSecond) * 10.0f);

    PlayTimerTick(self, oldSecond, tenthOfSecond);
    self->lastTenth = tenthOfSecond;
    self->lastSecond = oldSecond;

    // The time runs with the game, while the player has the pad
    if (g_gameClock.running && self->state == TIMER_STATE_COUNTING && (g_padRouting & PAD_ROUTING_PLAYER)) {
        RunTimer(self, dt);
        shownTime = fabsf(self->time);
    }

    UpdateTimerText(self, shownTime, oldSecond, oldTenths);
}

// Changes the timer's state and notes when.
void SetTimerState(TimerElement* self, s32 state)
{
    if (self->state != state) {
        self->state = state;
        self->stateSince = g_gameClock.time;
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
    s32 cellCount = 0;
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_LEVEL_ICONS);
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
    f32 outlineWidth = GetFontLineHeight(self->font);
    f32 outlineHeight = self->font->Width(BOSS_GAUGE_GLYPH_OUTLINE);
    f32 faceHeight = GetFontLineHeight(self->font);
    SetScreenElementSize(self, outlineWidth, outlineHeight + faceHeight + BOSS_GAUGE_FACE_MARGIN);
    PopFontScale(self->font);
    self->changedAt = 0.0f;
    cellCount = FillBossGauge(self);
    self->faceX = outlineWidth * 0.5f;
    self->faceY = outlineHeight + BOSS_GAUGE_FACE_MARGIN + faceHeight * 0.5f;
    self->cellCount = cellCount;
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

// Fills a layout's rectangle with a color: a part of the gauge's bar.
static inline void DrawGaugeBar(const TextBoxLayout& bar, const GsColor& color)
{
    WriteColoredSpritePacket(color.r, color.g, color.b, color.a, bar.x, bar.y, bar.x + bar.w, bar.y + bar.h,
                             &g_gsPacketWriter);
}

// Draws the gauge: the bar, dark where it is spent and red where it is left, its outline, and the
// boss's face. For half a second after a hit the bar flashes, and a little longer the face shakes.
void DrawBossGauge(BossGauge* self)
{
    LayoutBuilder layout;
    f32 flash = 0.0f;       // 1 at the hit, falling to 0
    s32 shaking = 0;
    if (self->changedAt != 0.0f) {
        f32 sinceChange = g_gameClock.time - self->changedAt;
        if (sinceChange < 0.5f) {
            flash = 1.0f - 2.0f * sinceChange;
        }
        shaking = sinceChange < 0.75f;
    }
    self->fill = ApproachValueWithRamp(self->fill, self->fillTarget, g_gameClock.dt,
                                       &g_bossGaugeFillRamp.ramp, NULL);
    f32 fillHeight = self->fill * self->barH;
    f32 emptyHeight = self->barH - fillHeight;
    SetPlacedLayout(&layout, self->x + self->barX, self->y + self->barY, self->barW, emptyHeight, TEXT_COLOR_NO_TINT);
    {
        GsColor barColor(0x20, 0x20, 0x20, 0xC0);
        DrawGaugeBar(layout, barColor);
        layout.x = self->x + self->barX;
        layout.y = self->y + self->barY + emptyHeight;
        layout.w = self->barW;
        layout.h = fillHeight;
        LerpColor(&barColor, GsColor(0x60, 0, 0, 0xC0), GsColor(0xC0, 0xC0, 0xC0, 0xFF), flash);
        DrawGaugeBar(layout, barColor);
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

BuiltFrameStyle g_framedCaptionStyle(FRAME_BOX_OUTLINED, 2, 1, 0.3f);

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
void SetFramedCaptionText(FramedCaption* self, const GameChar* text)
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
    if (self->text[0] != 0) {
        Rgba color = self->color;
        FadeColorAlpha(&color, self->blend);
        LayoutBuilder layout;
        SetElementLayout(&layout, self, self->x, self->y, self->w, self->h, color.word, TEXT_ALIGN_START);
        if (self->frame) {
            // The style is shared: its color is put back
            Rgba styleColor = self->frame->color;
            FadeColorAlpha(&self->frame->color, self->blend);
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = styleColor;
        }
        PushFontScale(self->font, self->scale, self->scale);
        GameTextReader reader(self->text, self->font);
        DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}

BuiltFrameStyle g_slidingCaptionStyle(FRAME_BOX_OUTLINED, 2, -4, 0.3f);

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
void SetSlidingCaptionText(SlidingCaption* self, const GameChar* text)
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
    f32 progress = GetLetterProgress(self->blend, 1.0f / (f32)length);
    f32 rest = 1.0f - progress;
    // The frame starts with the first letter and stretches from the hidden place
    // Bug: the width given to the frame is where its right side is to be, so the frame is too wide.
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
        progress = GetLetterProgress(self->blend, (f32)(i + 1) / (f32)length);
        rest = 1.0f - progress;
        self->font->Draw(progress * shownX + rest * hiddenX, self->shownY, ch, self->color.word,
                         &g_gsPacketWriter);
        f32 advance = self->font->Width(ch);
        shownX += advance;
        hiddenX += advance;
    }
    self->font->End(NULL, &g_gsPacketWriter);
}

BuiltFrameStyle g_locationCaptionStyle(FRAME_BOX_SHADED, 2, -4, 0.3f);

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
void SetLocationCaptionText(LocationCaption* self, const GameChar* text)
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
                FormatToString(text, "^10" TEXT_GOLD "0.%d~.^.", (s32)(timeLeft * 10.0f));
            } else {
                s32 seconds = (s32)timeLeft;
                s32 minutes = seconds / 60;
                seconds %= 60;
                FormatToString(text, "^10" TEXT_GOLD "%d:%02d~.^.", minutes, seconds);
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
        SetElementLevelText(self, LEVEL_EPISODE(levelId), LEVEL_INDEX(levelId));
    } else {
        SetElementStringText(self, "<unknown>");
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
        end += FormatToString(end, " &1%d^10" TEXT_GOLD "/%d~.^.&.&3k&.", record->keysFound, keys);
    }
    if (vaults) {
        end += FormatToString(end, "%s&1%d^10" TEXT_GOLD "/%d~.^.&.&3v&.", keys ? " " : "", record->vaultsOpened,
                              vaults);
    }
    if (sprints) {
        FormatToString(end, "%s&1%d^10" TEXT_GOLD "/%d~.^.h&.", (keys || vaults) ? " " : "",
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
        end += FormatToString(end, " &1%d^10" TEXT_GOLD "/%d~.^.&.&3k&.", record->keysFound, keys);
    }
    if (vaults) {
        end += FormatToString(end, "%s&1%d^10" TEXT_GOLD "/%d~.^.&.&3v&.", keys ? " " : "", record->vaultsOpened,
                              vaults);
    }
    if (sprints) {
        FormatToString(end, "%s&1%d^10" TEXT_GOLD "/%d~.^.h&.", (keys || vaults) ? " " : "",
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

// The tests of a flat sprite over the screen: every pixel passes.
#define SCREEN_TEST_DRAW_ALL GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
// A flat translucent sprite: two A+D writes (the tests, the blend), its color and two corners.
#define SCREEN_SPRITE_REGS GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2)

// Draws the bar behind a caption that is no announcement: translucent black and the height of the letterbox's,
// unfaded over the map. dropY is always 0 here.
static inline void DrawLocationCaptionBar(f32 fade, f32 dropY)
{
    GifWriter* gs = &g_gsPacketWriter;
    f32 barFade = fade;
    if (g_warpMenu.open && g_warpMenu.current
        && g_warpMenu.current->mode == WARP_PAGE_BROWSING) {
        barFade = 1.0f;
    }
    GsColor black(0, 0, 0, (u8)(barFade * 64.0f));
    f32 barTop = dropY + SCREEN_HEIGHT - LETTERBOX_HEIGHT;
    BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, SCREEN_SPRITE_REGS);
    AddGifRegisterWrite(gs, GS_TEST_1, SCREEN_TEST_DRAW_ALL);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, black.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(barTop), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
}

// Draws the caption over a dark bar along the bottom of the screen, or, for an announcement, on the
// letterbox's.
void DrawLocationCaption(LocationCaption* self)
{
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
    f32 fade;
    f32 dropY;
    if (self->announcing) {
        fade = 1.0f;
        dropY = (1.0f - g_letterboxElement.blend) * LETTERBOX_HEIGHT;
    } else {
        fade = self->blend;
        dropY = 0.0f;
    }
    Rgba color = self->color;
    FadeColorAlpha(&color, fade);
    MenuLayout layout(self->shownX, self->shownY + dropY, self->w, self->h, color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
    if (!self->announcing) {
        DrawLocationCaptionBar(fade, dropY);
    }
    PushFontScale(self->font, self->scale, self->scale);
    GameTextReader reader(self->text, self->font);
    DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// Sets up the replay prompt: Bentley's icon, with no briefing to replay.
void InitReplayPromptElement(ReplayPromptElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER)->Clone(1.0f, 1.0f);
    SetElementStringText(self, "B");
    self->owner = NULL;
}

// Updates the replay prompt each frame: it shows during play while there is a briefing to replay, no
// menu is up and Sly is not in a Circle move (PLAYER_STATE_CONTEXT).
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
    s32 gray = TEXT_COLOR_NO_TINT;
    f32 pulse = Cosine(WrapAngle(g_gameClock.elapsed * 8.0f)) * 0.5f + 0.5f;
    Font* font = GetFontById(FONT_ID_BUTTON_ICONS);
    f32 glyphScale = pulse * 0.1f + 0.5f;
    PushFontScale(font, glyphScale, glyphScale);
    f32 width = MeasureFontString(font, "L");
    f32 height = GetFontLineHeight(font);
    MenuLayout layout(self->x + 2.0f + self->w * 0.5f - width * 0.5f, self->y + 14.0f + self->h * 0.5f - height * 0.5f,
                      width, height, gray, TEXT_ALIGN_START, TEXT_ALIGN_START);
    DrawFontString(font, "L", &layout, NULL, &g_gsPacketWriter);
    PopFontScale(font);
}

// Sets up the letterbox, its bars taking half a second to slide out.
void InitLetterboxElement(LetterboxElement* self)
{
    SetupScreenElementText(self);
    self->outTime = 0.5f;
}

// Shows the name and goals of the level just entered in the location caption, until the letterbox goes.
static inline void AnnounceLevel(void)
{
    LocationCaption* caption = &g_locationCaption;
    caption->pending = 0;
    caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_HIDDEN);
    SetElementLevelText(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
    caption->announcing = 1;
    SetScreenElementHoldTime(caption, 0.0f);
    caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_SHOWN);
}

// Hides what goes away with the letterbox's bars: the level's announcement and the saving icon.
static inline void HideWithLetterbox(void)
{
    if (g_locationCaption.announcing) {
        g_locationCaption.vt->setMode(&g_locationCaption, SCREEN_ELEMENT_MODE_HIDDEN);
    }
    if (g_savingIconElement.withLetterbox) {
        g_savingIconElement.vt->setMode(&g_savingIconElement, SCREEN_ELEMENT_MODE_HIDDEN);
    }
}

// Changes the letterbox's mode, as the screen fade allows. While the screen fades out the bars do not go away,
// though they may still come. While it fades in they show only on entering a new level, whose name and goals the
// location caption then announces (but in Paris, or when a step sequence is about to talk). The
// announcement and the saving icon go away with the bars.
void SetLetterboxElementMode(LetterboxElement* self, s32 mode)
{
    if (self->mode != mode) {
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT
            && (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT || mode == SCREEN_ELEMENT_MODE_HIDDEN)) {
            mode = self->mode;
        }
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_IN && IsArrivingOrShown(mode)) {
            if (g_worldLoadRequest.flags & WORLD_LOAD_FLAG_SAME_LEVEL) {
                mode = SCREEN_ELEMENT_MODE_HIDDEN;
            } else {
                mode = SCREEN_ELEMENT_MODE_SHOWN;
                if (g_saveData->episodeIndex != EPISODE_PROLOGUE && !g_binocucomScreen.sequence) {
                    AnnounceLevel();
                }
            }
        }
        if (self->mode != mode && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            HideWithLetterbox();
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
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, SCREEN_TEST_DRAW_ALL);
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
BuiltFrameStyle g_titleStyle(FRAME_BOX_OUTLINED, 2, -4, 0.3f);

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
        color.word = COLOR_UNTINTED;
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
BuiltFrameStyle g_titlePromptStyle(FRAME_BOX_OUTLINED, 2, -4, 0.3f);

// The lines of g_titlePromptLines.
enum TitlePromptLine {
    TITLE_PROMPT_LINE_NEW_GAME = 0,
    TITLE_PROMPT_LINE_RESUME_GAME = 1,
    TITLE_PROMPT_LINE_MENU = 2
};

// Whether the memory card's newest save has been played.
static inline s32 HasGameToResume(void)
{
    return g_memoryCard.newestSlot && !IS_CARD_SLOT_EMPTY(g_memoryCard.newestSlot);
}

// Rebuilds the prompt's text for the controller and the newest save.
static inline void UpdateTitlePromptText(TitlePromptElement* self)
{
#ifdef VERSION_EU
    RebuildTitlePromptWideText(self);
#else
    RebuildTitlePromptText(self);
#endif
}

// Sets up the prompt with the text for the controller and the newest save.
void InitTitlePromptElement(TitlePromptElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_titlePromptFontScaleX, g_titlePromptFontScaleY);
    if (GetFontById(FONT_ID_COUNTER)) {
        self->frame = &g_titlePromptStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->controllerConnected = g_padRecord.connectionMode == PAD_MODE_READY;
    self->offersResume = 0;     // written again by the next line
    self->offersResume = HasGameToResume();
    UpdateTitlePromptText(self);
}

#ifndef VERSION_EU
// Rebuilds the prompt's text: in gray what START does over what SELECT does, or in red that there is no
// controller.
void RebuildTitlePromptText(TitlePromptElement* self)
{
    if (self->controllerConnected) {
        self->color = GsColor(0x6F, 0x6F, 0x6F, 0xFF);
        const char* startLine = g_titlePromptLines[self->offersResume ? TITLE_PROMPT_LINE_RESUME_GAME
                                                                      : TITLE_PROMPT_LINE_NEW_GAME];
        FormatToString(self->text, "%s\n%s", startLine, g_titlePromptLines[TITLE_PROMPT_LINE_MENU]);
    } else {
        self->color = GsColor(0x6F, 0x1F, 0x1F, 0xFF);
        CopyString(self->text, g_noControllerText);
    }
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(self->text, self->font);
    SetScreenElementSize(self, MeasureTextWidth(&reader), MeasureTextHeight(&reader, 0.0f));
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
    if (self->controllerConnected) {
        self->color = GsColor(0x6F, 0x6F, 0x6F, 0xFF);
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
        self->color = GsColor(0x6F, 0x1F, 0x1F, 0xFF);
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
        s32 controllerConnected = g_padRecord.connectionMode == PAD_MODE_READY;
        s32 offersResume = HasGameToResume();
        if (!controllerConnected != !self->controllerConnected || !offersResume != !self->offersResume) {
            self->controllerConnected = controllerConnected;
            self->offersResume = offersResume;
            UpdateTitlePromptText(self);
        }
    }
    UpdateScreenElementSlide(self);
}

// Draws the prompt pulsing, aligned to the right, coming in with the title.
void DrawTitlePromptElement(TitlePromptElement* self)
{
    LayoutBuilder layout;
    f32 pulse = Sine(g_gameClock.elapsed * 3.0f) * 0.5f + 0.5f;
    Rgba color = self->color;
    color.a = (u8)(pulse * 255.0f);
    f32 shown = MinF(g_titleElement.blend, self->blend);
    f32 hidden = 1.0f - shown;
    SetElementLayout(&layout, self, hidden * self->hiddenX + shown * self->shownX,
                     hidden * self->hiddenY + shown * self->shownY, self->w, self->h, color.word, TEXT_ALIGN_END);
    if (self->frame) {
        DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
    }
    PushFontScale(self->font, self->scale, self->scale);
    GameTextReader reader(self->text, self->font);
    DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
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
    self->h = GetFontLineHeight(self->font);
    PopFontScale(self->font);
}
#endif

// Draws a beat glyph. It pops up along a parabola in the time from its peak and settles at its size.
void DrawBeatGlyphElement(ScreenElement* self)
{
    PopCurve curve;
    curve.peak = g_beatGlyphPeakScale;
    curve.floor = 0.0f;
    curve.curvature = (1.0f - g_beatGlyphPeakScale) / (g_beatGlyphSettleTime * g_beatGlyphSettleTime);
    // The curvature is negative; the FPU takes the root of the magnitude
    f32 peakTime = Fpu::Sqrt(g_beatGlyphPeakScale / curve.curvature);
    f32 age = g_gameClock.elapsed - self->modeSince;
    f32 size;
    if (peakTime + g_beatGlyphSettleTime < age) {
        size = 1.0f;
    } else {
        f32 sincePeak = age - peakTime;
        size = MaxF(curve.floor, curve.peak + sincePeak * (sincePeak * curve.curvature));
    }
    size *= self->scale;
    if (size <= 0.0f) {
        return;
    }
    PushFontScale(self->font, size, size);
#ifdef VERSION_EU
    // Bug: the size is never set. The text does without it, as it starts at the layout's corner.
    f32 width;
    f32 height;
    PalTextReader reader(self->text, self->font);
    MenuLayout layout(self->x, self->y, width, height, self->color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
    DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#else
    f32 width = MeasureFontString(self->font, self->text);
    f32 height = GetFontLineHeight(self->font);
    MenuLayout layout(self->x, self->y, width, height, self->color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
    DrawFontString(self->font, self->text, &layout, NULL, &g_gsPacketWriter);
#endif
    PopFontScale(self->font);
}

f32 g_savingIconScale = 0.7f;

// Sets up the saving icon. Its text only sizes it, and is then cleared so that the element's own draw
// method draws nothing: DrawAllScreenElements draws the icon over everything (DrawSavingIconElement).
void InitSavingIconElement(SavingIconElement* self)
{
    GameChar glyph[2];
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

// Draws the saving icon, Sly's mask blinking, and the completion percent. When the letterbox leaves in the icon's
// first 2 seconds, the icon drops and goes with its bar; otherwise it stays a second at least and until the save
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
    FormatToString(text, "%c&1^07" TEXT_GOLD "%d%%&.", GetSavingIconGlyph(), ComputeCompletionPercent(g_saveData));
    PushFontScale(self->font, self->scale, self->scale);
#ifdef VERSION_EU
    PalTextReader reader((u8*)text, self->font);
#else
    TextReader reader(text, self->font);
#endif
    DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
    PopFontScale(self->font);
}

const char* g_savingIconGlyphs = "ab";     // Sly's mask, its eyes blue and gold

// Returns the glyph of the saving icon to show now: the next one every fifth of a second.
GlyphChar GetSavingIconGlyph(void)
{
    u32 step = (s32)(g_gameClock.elapsed * 5.0f);
    return g_savingIconGlyphs[step % (u32)GetStringLength(g_savingIconGlyphs)];
}
