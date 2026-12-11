// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1AA268 to 0x1AECB0, built whole (layout/us/files.tsv): the screen
// elements' shared methods (SetupScreenElementText sets one up) and those of the screen elements built
// on them, up to the static initializer that builds this file's text styles (ConstructScreenTextStyles)
// and its _GLOBAL_$I$ (ConstructScreenTextStylesAtStartup). Its .rodata (0x24CBD0 to 0x24CFBB) is the
// strings, FLT_MAX literals and jump tables of its functions; its .data (0x2743A0 to 0x2744B8)
// is the globals below, each defined before the first function that reads it.
// Evidence: its .rodata starts a file on 16 at 0x24CBD0 (its first string, aligned to 8, would
// follow object_pool.cpp's FLT_MAX at 0x24CBC8 in one file), and its .data follows the screen
// objects, which have no initializer and so end screen_element_set.cpp's. By the data the cut in
// the code lies at 0x1AA268 or 0x1AA298: InitScreenElement before it reads
// screen_element_set.cpp's g_elementPlaces, UpdateScreenElementSlide this file's first global, and
// SetupScreenElementText between them neither. From StepTimer to SetEpisodeSummaryText it is
// provably one file: the three read one empty string at 0x24CD68 (the last two also one " " at
// 0x24CE18), a literal the compiler shares only within a file. Before StepTimer no signal shows a
// cut, and it stays whole: all of it is the screen elements. Named after the screen elements
// (screen_element.h) whose methods it holds.
#include "common.h"
#include "background_job.h"
#include "switched_collider.h"
#include "list_iter.h"
#include "world.h"
#include "object_pool.h"
#include "screen_element.h"
#include "font.h"
#include "shapes.h"
#include "game_clock.h"
#include "game_progress.h"
#include "text_reader.h"
#include "globals.h"
#include "packet_writer.h"
#include "screen_fade.h"
#include "text_box_layout.h"
#include "layout_builder.h"
#include "font_frame.h"
#include "texture_table.h"
#include "cursor_animator.h"
#include "warp_page.h"
#include "ramp_profile.h"
#include "asm_func.h"
#include "fpu.h"
#include "pad_record.h"
#include "gs_registers.h"
#include "player_state.h"
#include "char_class.h"
#include "functions/group_marker.h"
#include "functions/memory_card.h"
#include "memory_card.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/math_helpers.h"
#include "functions/anim_record.h"
#include "functions/sound_system.h"
#include "functions/text_format.h"
#include "functions/base_object.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "screen_to_gs.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "pal_language.h"
#include "pal_text.h"
#include "movie.h"

// world.cpp's text lookup, only in PAL, declared here: world.cpp's header forward-declares its own
// PackedColor, a struct, where this file's is a union.
const char* GetTextTableEntry(s32 i);
// PAL hands the layout's word at 0x14 an object where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(TextBoxLayout* out, void* p);
#endif

// A text's color with no tint (the top byte is the alpha).
#define TEXT_COLOR_NO_TINT 0xFF808080
// The screen's lines are 1.1 layout units high (PAL's 0.915: 512 lines down its 468.6 units).
#ifdef VERSION_EU
#define SCREEN_LINE_HEIGHT 0.9152542352676392f
#define SCREEN_LINES_PER_UNIT 1.0925925970077515f    // 1 / SCREEN_LINE_HEIGHT
#else
#define SCREEN_LINE_HEIGHT 1.1f
#define SCREEN_LINES_PER_UNIT 0.9090909f    // 1 / SCREEN_LINE_HEIGHT
#endif
// The counter font's icon letters ([inference] from what each counter shows).
#define COUNTER_GLYPH_LIFE 'L'
#define COUNTER_GLYPH_CLUE_BOTTLE '?'
#define COUNTER_GLYPH_ALL_CLUE_BOTTLES '!'
#define COUNTER_GLYPH_KEY 'K'
#define COUNTER_GLYPH_COIN 'C'

// Whether an element in this mode is sliding in or shown.
static inline s32 IsArrivingOrShown(s32 mode)
{
    return (u32)(mode - SCREEN_ELEMENT_MODE_SLIDING_IN) < 2;
}

struct GlyphCycleTable { s8* p; s32 pad; };

// The curve DrawLetterGlyphElement keeps in memory: where it starts, a floor stored as the word 0, and a rate.
struct PopCurve {
    f32 start;
    union {
        s32 none;
        f32 floor;
    };
    f32 k;
};

struct StyleDrawerBuilder {
    static void Draw(FrameStyle* h, LayoutBuilder* out, PacketWriter* tbl)
    {
        if (h->font != 0) {
            h->font->DrawFrame(h, out, tbl);
        }
    }
};

struct ClampFloatSelect {
    static f32 Of(f32 x, f32 lo, f32 hi)
    {
        return x < lo ? lo : (hi < x ? hi : x);
    }
};

struct ChannelLerp {
    static u8 Of(s32 a, s32 b, f32 t)
    {
        if (a == b) return b;
        if (a < b) return a + (s32)(t * ((f32)b + 0.999f - (f32)a));
        return b + (s32)((1.0f - t) * ((f32)a + 0.999f - (f32)b));
    }
};

struct LerpRgba4 {
    static void Do(Rgba4* out, Rgba4* a, Rgba4* b, f32 t)
    {
        Rgba4 r;
        r.r = ChannelLerp::Of(a->r, b->r, t);
        r.g = ChannelLerp::Of(a->g, b->g, t);
        r.b = ChannelLerp::Of(a->b, b->b, t);
        r.a = ChannelLerp::Of(a->a, b->a, t);
        *out = r;
    }
};

extern ScreenElement* const g_screenElements[];
extern Font* g_defaultFont;
extern ElementPlaceTable g_elementPlaces;
extern s8 g_fontEscapeKeys[];
extern u8 g_charClassFlags[];
extern s32 g_pathFollowerTallyGoal;
extern s32 g_padConnectionMode;
extern s32 g_worldLoadFlags;
// g_memoryCard.newestSlot (MemoryCard::newestSlot, memory_card.h) by its own address: retail reads
// it here as a word of its own, which InitPromptElement's schedule shows (a read of the field
// waits for the store before it). The title prompt offers Resume Game while its image has time
// played (InitPromptElement; UpdatePromptElement reads the field).
extern CardSlot* g_memoryCardNewestSlot;
extern LetterboxElement g_letterboxElement;
extern Quadratic16 g_slideEaseOutCoefficients;
extern RampProfile g_gaugeFillRamp;
extern f32 g_elementBlendLimit;
extern FrameStyle g_framedElementStyle;
extern FrameStyle g_pointerCaptionStyle;
extern FrameStyle g_copiedCaptionStyle;
extern f32 g_titleFontScaleX;
extern f32 g_titleFontScaleY;
extern FrameStyle g_titleStyle;
extern f32 g_promptFontScaleX;
// The vertical scale of the clone InitPromptElement makes of its font (g_promptFontScaleX is the
// horizontal one); the label runs on over a word nothing reads.
extern f32 g_promptFontScaleY[2];
extern FrameStyle g_promptStyle;
extern const char* g_promptTexts[];
extern const char* g_noControllerText;
extern const char* g_episodeTitles[];
extern f32 g_letterGlyphScale;
extern f32 g_savingIconElementScale;
extern GlyphCycleTable g_savingIconGlyphs;

void StepTimer(TimerElement* self, f32 value);
void FormatCounterCaption(CounterCaption* self);
void RebuildPromptText(PromptElement* self);
void SetElementTextFromEntry(ScreenElement* self, s32 hi, s32 lo);
#ifdef VERSION_EU
void SetElementWideTextFromEntry(ScreenElement* self, s32 episode, s32 level);
void RebuildPromptWideText(PromptElement* self);
#endif
// The letter GetSavingIconGlyph picks: PAL reads the table's bytes unsigned (matching/docs/VERSIONS.md).
#ifdef VERSION_EU
typedef u8 GlyphChar;
#else
typedef s8 GlyphChar;
#endif
GlyphChar GetSavingIconGlyph(void);
void ConstructScreenTextStyles(s32 a, s32 b);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 CompareStrings(const char* a, const char* b);
extern "C" f32 Cosine(f32 x);
extern "C" f32 Sine(f32 x);

// Gives a text element its defaults: the default font, scale 1.0, no tint and an empty text. It is
// the base's set-up (slot 1), and the other elements' set-ups begin by calling it.
void SetupScreenElementText(ScreenElement* self)
{
    u32 color = TEXT_COLOR_NO_TINT;
    self->font = g_defaultFont;
    self->scale = 1.0f;
    self->color = color;
#ifdef VERSION_EU
    self->wideText[0] = 0;
#else
    self->text[0] = 0;
#endif
}

// The slide's easing, 2p - p * p: a quadratic's coefficients, constant first, as Quadratic16
// (include/shapes.h) holds them. Its alignment to 16 starts the file's .data on 16, 8 bytes after
// screen_element_set.cpp's last screen element (g_completionPercentCaption, 0x280 bytes) ends: the linker's padding.
Quadratic16 g_slideEaseOutCoefficients = { { 0.0f }, 2.0f, -1.0f, 0.0f };

// Clamps v to lo..hi, written with ifs (the slide-in's form; the slide-out's is ClampFloatSelect).
static inline f32 ClampWithIfs(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Per-frame slide of a screen element (slot 2). Sliding in, the blend rises from 0 to 1 over the
// slide-in time (slot 11); shown, the element starts sliding out once its hold time (slot 12) has
// passed; sliding out, the blend falls back to 0 over the slide-out time (slot 13). While the mode
// stays, the element moves along the eased blend between its hidden and shown places. Ends by
// setting the mode, new or not (slot 16).
void UpdateScreenElementSlide(ScreenElement* self)
{
    f32 now = *self->clock;
    s32 mode = self->mode;
    switch (mode) {
    // Shown: slide out once the hold time has passed (a hold of 0 stays for ever)
    case SCREEN_ELEMENT_MODE_SHOWN: {
        f32 hold = self->vt->holdTime(self);
        if (hold != 0.0f) {
            if (hold <= now - self->since) {
                mode = SCREEN_ELEMENT_MODE_SLIDING_OUT;
            }
        }
        break;
    }
    // Sliding in: the blend is the share of the slide-in time gone, shown once it reaches 1
    case SCREEN_ELEMENT_MODE_SLIDING_IN: {
        f32 length = self->vt->slideInTime(self);
        if (length != 0.0f) {
            self->blend = ClampWithIfs((now - self->since + self->offset) / length, 0.0f, 1.0f);
        }
        if (self->blend >= 1.0f) {
            mode = SCREEN_ELEMENT_MODE_SHOWN;
        }
        break;
    }
    // Sliding out: the blend is the share of the slide-out time still to go, hidden at 0
    case SCREEN_ELEMENT_MODE_SLIDING_OUT: {
        f32 length = self->vt->slideOutTime(self);
        if (length != 0.0f) {
            f32 gone = ClampFloatSelect::Of((now - self->since + self->offset) / length, 0.0f, 1.0f);
            self->blend = 1.0f - gone;
        }
        if (self->blend <= 0.0f) {
            mode = SCREEN_ELEMENT_MODE_HIDDEN;
        }
        break;
    }
    }
    // Still in the same mode: move along the eased slide
    if (mode == self->mode) {
        f32 blend = self->blend;
        f32 eased = g_slideEaseOutCoefficients.x
                  + blend * (g_slideEaseOutCoefficients.y + blend * g_slideEaseOutCoefficients.z);
        self->x = self->hiddenX + eased * (self->shownX - self->hiddenX);
        self->y = self->hiddenY + eased * (self->shownY - self->hiddenY);
        PlaceAnchoredScreenElements(self);
    }
    self->vt->setMode(self, mode);
}

#ifndef VERSION_EU
// Sets the element's text (slot 8): copies it in (or clears the text for none or an empty one) and
// sizes the element to the text measured at its scale.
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
#endif

#ifdef VERSION_EU
// Only in PAL: sets the element's text from an 8-bit string: a string that is set and not empty is
// widened into the text at +0x8, otherwise the text is cleared; then the element's setText (slot 8)
// is called with the 16-bit text.
void SetScreenElementByteText(ScreenElement* self, const char* s)
{
    if (s != 0 && GetStringLength(s) != 0) {
        CopyStringToWide(self->wideText, (u8*)s);
    } else {
        self->wideText[0] = 0;
    }
    self->vt->setText(self, (const char*)self->wideText);
}

// Only in PAL: sets the element's 16-bit text: a string that is set and not empty (GetWideStringLength,
// its length) is copied to the text at +0x8, laid out at the element's font scale into the line
// record at +0x408, and the size taken from the record; otherwise the text is cleared and the
// size is zero.
void SetScreenElementWideText(ScreenElement* self, u16* s)
{
    if (s != 0 && GetWideStringLength(s) != 0) {
        CopyWideString(self->wideText, s);
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, 0.0f);
        SetScreenElementSize(self, self->lines.width, self->lines.height);
        PopFontScale(self->font);
    } else {
        self->wideText[0] = 0;
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}
#endif

// Rewrites the element's text with the escapes it needs to draw: a character the element's font
// lacks is drawn in font 3 or 4, whichever has it ("&<font key><char>&."), and the digits after a
// '/' (the "of 5" of "3/5") are drawn small and gold ("^05~b2a83d" ... "~.^."). Runs after a
// counter caption's text is built.
#ifdef VERSION_EU
// PAL: the text to rewrite is passed (FormatCounterCaption's buffer), and the result goes in
// through SetScreenElementByteText, which widens it.
void SubstituteScreenElementGlyphs(ScreenElement* self, u8* s)
{
    char buf[0x200];
    char* dst = buf;
    u8 c;
    while (*s != 0) {
        // A character the font lacks borrows font 3 or 4
        Font* font = self->font;
        if (font->Has(*s) == 0) {
            Font* fallbackA = GetFontById(FONT_ID_FALLBACK_A);
            if (fallbackA->Has(*s) != 0) {
                dst += FormatToString(dst, "&%c%c&.", (u8)g_fontEscapeKeys[FONT_ID_FALLBACK_A], *s);
                goto next;
            }
            Font* fallbackB = GetFontById(FONT_ID_FALLBACK_B);
            if (fallbackB->Has(*s) != 0) {
                dst += FormatToString(dst, "&%c%c&.", (u8)g_fontEscapeKeys[FONT_ID_FALLBACK_B], *s);
                goto next;
            }
        }
        // A '/' before digits: the digits in the small style
        c = *s;
        if (c == '/') {
            if ((g_charClassFlags[s[1]] & CHAR_CLASS_DIGIT) != 0) {
                dst += FormatToString(dst, "^05~b2a83d/");
                s++;
                while (*s != 0 && (g_charClassFlags[*s] & CHAR_CLASS_DIGIT) != 0) {
                    *dst++ = *s++;
                }
                dst += FormatToString(dst, "~.^.");
                s--;
            } else {
                *dst++ = c;
            }
        } else {
            *dst++ = c;
        }
    next:
        s++;
    }
    *dst = 0;
    SetScreenElementByteText(self, buf);
}
#else
void SubstituteScreenElementGlyphs(ScreenElement* self)
{
    char rewritten[0x200];
    char* src = self->text;
    char* dst = rewritten;
    for (; *src != 0; src++) {
        // A character the font lacks borrows font 3 or 4
        if (self->font->Has(*src) == 0) {
            if (GetFontById(FONT_ID_FALLBACK_A)->Has(*src) != 0) {
                dst += FormatToString(dst, "&%c%c&.", g_fontEscapeKeys[FONT_ID_FALLBACK_A], *src);
                continue;
            }
            if (GetFontById(FONT_ID_FALLBACK_B)->Has(*src) != 0) {
                dst += FormatToString(dst, "&%c%c&.", g_fontEscapeKeys[FONT_ID_FALLBACK_B], *src);
                continue;
            }
        }
        // A '/' before digits: the digits small and gold, the slash with them
        if (*src == '/') {
            if (g_charClassFlags[src[1]] & CHAR_CLASS_DIGIT) {
                dst += FormatToString(dst, "^05~b2a83d/");
                src++;
                while (*src != 0 && (g_charClassFlags[*src] & CHAR_CLASS_DIGIT)) {
                    *dst = *src;
                    src++;
                    dst++;
                }
                dst += FormatToString(dst, "~.^.");
                src--;
            } else {
                *dst = *src;
                dst++;
            }
        } else {
            *dst = *src;
            dst++;
        }
    }
    *dst = 0;
    CopyString(self->text, rewritten);
}
#endif

// Sets the scale the element's text is measured and drawn at.
void SetScreenElementScale(ScreenElement* self, f32 scale)
{
    self->scale = scale;
}

// Draws a text element (slot 9): its frame, if it has one, then its text at its place and size, in
// its color and at its scale. An element with no text draws nothing.
#ifdef VERSION_EU
// PAL: the 16-bit text, drawn through PAL's reader into a layout linked to the element's line
// record (0x408), with the layout's fourth word cleared (SetTextLayoutVerticalPlacement).

// The layout and, after it, the word its color is passed through.
struct PalElementTextLayout {
    TextBoxLayout box;       // 0x00
    s32 color;                  // 0x20
};

void DrawScreenElementText(ScreenElement* self)
{
    PalElementTextLayout layout;
    if (self->wideText[0] != 0) {
        PalTextLines* lines = &self->lines;
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.box.Pos(self->x, self->y);
        layout.box.Size(width, height);
        layout.color = color;
        layout.box.Color(&layout.color);
        layout.box.SetHorizontalAlign((s32)lines);
        layout.box.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement((TextBoxLayout*)&layout, 0);
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            Font* frameFont = frame->font;
            if (frameFont != 0) {
                frameFont->DrawFrame(frame, (TextBoxLayout*)&layout, &g_gsPacketWriter);
            }
        }
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        DrawWrappedAlignedText(&reader, (TextBoxLayout*)&layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawScreenElementText(ScreenElement* self)
{
    TextBoxLayout layout;

    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 elementColor = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        s32 color = elementColor;
        layout.Color(&color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        // The frame behind the text, drawn by its font
        FrameStyle* frame = self->frame;
        if (frame != 0 && frame->font != 0) {
            frame->font->DrawFrame(frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
        DrawFontString(self->font, self->text, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

LINKER_REMNANT(func_001AA890);

// The time the element takes to slide in (slot 11).
f32 GetScreenElementSlideInTime(ScreenElement* self)
{
    return self->inTime;
}

// The time the element stays shown before it slides out, 0 for ever (slot 12).
f32 GetScreenElementHoldTime(ScreenElement* self)
{
    return self->holdTime;
}

// The time the element takes to slide out (slot 13).
f32 GetScreenElementSlideOutTime(ScreenElement* self)
{
    return self->outTime;
}

// Sets the time the element takes to slide in.
void SetScreenElementSlideInTime(ScreenElement* self, f32 seconds)
{
    self->inTime = seconds;
}

// Sets the time the element stays shown (0 for ever).
void SetScreenElementHoldTime(ScreenElement* self, f32 seconds)
{
    self->holdTime = seconds;
}

// Sets the time the element takes to slide out.
void SetScreenElementSlideOutTime(ScreenElement* self, f32 seconds)
{
    self->outTime = seconds;
}

// Hides the element at once (slot 5).
void ResetScreenElement(ScreenElement* self)
{
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
}

// Shows the element (slot 14): a hidden or sliding-out element starts sliding in; a shown one
// restarts its hold time.
void ShowScreenElement(ScreenElement* self)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_IN);
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        self->since = *self->clock;
        break;
    }
}

// Hides the element (slot 15): one sliding in or shown starts sliding out.
void HideScreenElement(ScreenElement* self)
{
    s32 mode = self->mode;
    if (mode < SCREEN_ELEMENT_MODE_SLIDING_OUT) {
        if (mode > SCREEN_ELEMENT_MODE_HIDDEN) {
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
        }
    }
}

// Changes a screen element's mode (slot 16): a slide that starts part way (one that reverses)
// keeps how far it had come, as time already gone; hidden and shown snap the element to their
// place. Remembers when the mode began, and places the element again when it leaves or reaches a
// resting mode.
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
            self->offset = self->blend * self->vt->slideInTime(self);
        } else {
            self->offset = (1.0f - self->blend) * self->vt->slideOutTime(self);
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
        self->offset = 0.0f;
        break;
    case SCREEN_ELEMENT_MODE_HIDDEN:
        placeAgain = 1;
        self->x = self->hiddenX;
        self->y = self->hiddenY;
        self->blend = 0.0f;
        self->offset = 0.0f;
        break;
    }
    self->mode = mode;
    self->since = *self->clock;
    if (placeAgain) {
        PlaceScreenElement(self);
    }
}

// Whether two elements are on the screen together (slot 18), for placing one against the other:
// both sliding in or shown, both sliding out, or the other sliding out while this one is shown.
s32 AreScreenElementsTogether(ScreenElement* self, ScreenElement* other)
{
    s32 mode = self->mode;
    return (IsArrivingOrShown(mode) && IsArrivingOrShown(other->mode))
        || (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT)
        || (other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && mode == SCREEN_ELEMENT_MODE_SHOWN);
}

// Sets the element's width and height (a negative value leaves that one as it is) and places it
// again.
void SetScreenElementSize(ScreenElement* self, f32 width, f32 height)
{
    if (0.0f <= width) {
        self->w = width;
    }
    if (0.0f <= height) {
        self->h = height;
    }
    PlaceScreenElement(self);
}

// Works out where a screen element shows and hides, whenever its size or mode changes or an
// element it is anchored to moves. The free area is the screen less the first element along its
// anchor chain that is on the screen with it (the element sits right of, left of, below or above
// that one); the margins dx and dy place it in that area (0 centers, a negative one counts from the
// far edge), on a whole screen line. The hidden place is past the edge it slides in from. A hidden
// or shown element moves to its place at once.
void PlaceScreenElement(ScreenElement* self)
{
    ElementPlace* place = self->place;
    f32 left = 0.0f;
    f32 right = SCREEN_WIDTH;
    f32 bottom = SCREEN_HEIGHT;
    f32 top = 0.0f;

    // The free area: the screen, less the first element along the anchor chain that is on screen
    // with this one
    if (place->anchor != SCREEN_ELEMENT_NONE) {
        ScreenElement* const* elements = g_screenElements;
        ElementPlace* places = g_elementPlaces.e;
        do {
            ScreenElement* anchor = elements[place->anchor];
            if (anchor->vt->isOnScreenWith(anchor, self)) {
                switch (place->relation) {
                case ELEMENT_RELATION_RIGHT_OF:
                    if (anchor->w != 0.0f) left = anchor->x + anchor->w;
                    break;
                case ELEMENT_RELATION_LEFT_OF:
                    if (anchor->w != 0.0f) right = anchor->x;
                    break;
                case ELEMENT_RELATION_BELOW:
                    if (anchor->h != 0.0f) top = anchor->y + anchor->h;
                    break;
                case ELEMENT_RELATION_ABOVE:
                    if (anchor->h != 0.0f) bottom = anchor->y;
                    break;
                }
                break;
            }
            place = &places[place->anchor];
        } while (place->anchor != SCREEN_ELEMENT_NONE);
    }
    // The shown place within it
    f32 dx = self->place->dx;
    if (dx == 0.0f) {
        self->shownX = (right - left - self->w) * 0.5f;
    } else if (0.0f < dx) {
        self->shownX = left + dx;
    } else {
        self->shownX = right + dx - self->w;
    }
    f32 dy = self->place->dy;
    if (dy == 0.0f) {
        self->shownY = (bottom - top - self->h) * 0.5f;
    } else if (0.0f < dy) {
        self->shownY = top + dy;
    } else {
        self->shownY = bottom + dy - self->h;
    }
    // Snapped down to a whole screen line
    f32 lineY = TruncateFloat(self->shownY * SCREEN_LINES_PER_UNIT) * SCREEN_LINE_HEIGHT;
    self->hiddenX = self->shownX;
    self->shownY = lineY;
    self->hiddenY = lineY;
    // The hidden place, past the edge it slides in from
    switch (self->place->from) {
    case SCREEN_EDGE_LEFT: self->hiddenX = -self->w; break;
    case SCREEN_EDGE_RIGHT: self->hiddenX = SCREEN_WIDTH; break;
    case SCREEN_EDGE_TOP: self->hiddenY = -self->h; break;
    case SCREEN_EDGE_BOTTOM: self->hiddenY = SCREEN_HEIGHT; break;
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

// Places again every element that is anchored to the element that moved.
void PlaceAnchoredScreenElements(ScreenElement* moved)
{
    ElementPlace* place = g_elementPlaces.e;
    s32 i;

    for (i = 0; i < SCREEN_ELEMENT_COUNT; i++, place++) {
        s32 anchor = place->anchor;
        if (anchor != SCREEN_ELEMENT_NONE) {
            if (g_screenElements[anchor] == moved) {
                PlaceScreenElement(g_screenElements[i]);
            }
        }
    }
}

// Chooses the clock the element reads its times from (slot 17; none means the elapsed-time
// clock), restarting the current mode's time when the clock changes.
void SetScreenElementClock(ScreenElement* self, f32* clock)
{
    if (self->clock != clock) {
        if (clock == 0) {
            clock = &g_elapsedTime;
        }
        self->since = *clock;
    }
    self->clock = clock;
}

// Sets up a counter caption (font 2, counting 6000 a second) and points it at the counter it
// shows: lives, the clue bottles found in the level out of the level's total, the treasure keys
// found in the episode, or coins; the other counter captions count to a value their owners store
// in `shown` itself.
void InitCounterCaption(CounterCaption* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    self->shown = -1;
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
    case SCREEN_ELEMENT_GAUGE_BAR:  // [inference] never a counter caption: the gauge bar has its own set-up
    case SCREEN_ELEMENT_SWAMP_SKIFF_FUEL:
    case SCREEN_ELEMENT_FIRST_TALLY:
    case SCREEN_ELEMENT_SECOND_TALLY:
    case SCREEN_ELEMENT_COMPLETION_PERCENT:
        self->target = &self->shown;
        break;
    }
}

// Per-frame update of a counter caption: slides it, makes the shown value approach the target by
// rate per second (at once on the first update, while it is -1), calls the done callback once when
// it arrives, rebuilds the text and sizes the element to the text's one line.
void UpdateCounterCaption(CounterCaption* self)
{
    UpdateScreenElementSlide(self);
    s32* target = self->target;
    // Count the shown value toward the target at the rate, carrying the fraction between frames
    if (self->shown == *target) {
        return;
    }
    if (self->shown >= 0) {
        f32 counted = g_frameDt * self->rate + self->fraction;
        s32 whole = (s32)counted;
        self->fraction = counted - (f32)whole;
        s32 goal = *self->target;
        if (goal < self->shown) {
            s32 down = self->shown - whole;
            self->shown = goal < down ? down : goal;
        } else {
            s32 up = self->shown + whole;
            self->shown = up < goal ? up : goal;
        }
    } else {
        self->shown = *target;
    }
    // Arrived: call the done callback once, then rebuild the text and size
    if (self->shown == *self->target && self->onDone != 0) {
        self->onDone(self->doneArg);
        self->onDone = 0;
        self->doneArg = 0;
    }
    FormatCounterCaption(self);
#ifdef VERSION_EU
    if (self->wideText[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        PalTextReader reader(self->wideText, self->font, 0);
        f32 width = SumTextWidth(&reader);
        f32 height = (f32)self->font->height * self->font->sy;
        SetScreenElementSize(self, width, height);
        PopFontScale(self->font);
    } else {
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
#else
    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        TextReader reader(self->text, self->font);
        f32 width = SumTextWidth(&reader);
        f32 height = (f32)self->font->height * self->font->sy;
        SetScreenElementSize(self, width, height);
        PopFontScale(self->font);
    } else {
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
#endif
}

// A color word read whole or byte by byte.
union PackedColor {
    S32P word;
    RgbaBytes bytes;
};

// Draws the counter caption's text, faded with the pause menu while that is up.
#ifdef VERSION_EU
// PAL: the 16-bit text through PAL's reader, the layout linked to the element's line record and
// its fourth word cleared.
void DrawCounterCaption(CounterCaption* self)
{
    TextBoxLayout layout;
    PackedColor faded;
    Quad4 color;    // its first word is the color Color reads

    if (self->wideText[0] == 0) {
        return;
    }
    PauseMenu* pauseMenu = &g_pauseMenuElement;
    f32 fade = 1.0f;
    if (pauseMenu->mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        fade = pauseMenu->fade;
    }
    faded.word = self->colorWord;
    void* lines = &self->lines;
    faded.bytes.c[3] = (u8)(s32)(fade * 255.0f);
    s32 colorWord = faded.word.v;
    f32 width = self->w;
    f32 height = self->h;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    color.w[0] = colorWord;
    layout.Color(&color.w[0]);
    SetTextLayoutHorizontalAlign(&layout, lines);
    layout.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&layout, 0);
    PushFontScale(self->font, self->scale, self->scale);
    PalTextReader reader(self->wideText, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
#else
void DrawCounterCaption(CounterCaption* self)
{
    TextBoxLayout layout;
    PackedColor faded;
    Quad4 color;    // its first word is the color Color reads

    if (self->text[0] == 0) {
        return;
    }
    // The alpha is the pause menu's fade, or opaque while it is not up
    f32 fade = 1.0f;
    if (g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        fade = g_pauseMenuElement.fade;
    }
    faded.word = self->colorWord;
    faded.bytes.c[3] = (u8)(s32)(fade * 255.0f);
    s32 colorWord = faded.word.v;
    f32 width = self->w;
    f32 height = self->h;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    color.w[0] = colorWord;
    layout.Color(&color.w[0]);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(self->text, self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
#endif

// Builds a counter caption's text from the counter it shows and the shown value, in the counter
// font's icon letters ([inference] each letter is the counter's icon): the value with its icon and,
// where the counter has one, its total ("3/5"); a row of five pips for the hacking avatar's hits; a
// percentage for the completion caption. Lives, keys and coins show nothing where they do not
// apply. Then adds the glyph escapes (SubstituteScreenElementGlyphs).
#ifdef VERSION_EU
// PAL: the text is built in a buffer of its own, which SubstituteScreenElementGlyphs sets.
void FormatCounterCaption(CounterCaption* self)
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
    case SCREEN_ELEMENT_CHEST_COUNT:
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
    case SCREEN_ELEMENT_HACKING_CODES:
        FormatToStringBounded(text, 0x200, "%d/%d%c", self->shown, *self->limit, 'd');
        break;
    // A row of five pips after its icon, filled up to the count
    case SCREEN_ELEMENT_HACKING_HITS:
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
#else
void FormatCounterCaption(CounterCaption* self)
{
    switch (self->index) {
    case SCREEN_ELEMENT_LIVES:
        FormatToStringBounded(self->text, 0x200, "%c%d", COUNTER_GLYPH_LIFE, self->shown);
        break;
    // Clue bottles found of the level's, the icon changing once all are found
    case SCREEN_ELEMENT_CLUE_BOTTLES:
        if (*self->limit != 0) {
            FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, *self->limit,
                          self->shown < *self->limit ? COUNTER_GLYPH_CLUE_BOTTLE : COUNTER_GLYPH_ALL_CLUE_BOTTLES);
        } else {
            self->text[0] = 0;
        }
        break;
    // Treasure keys of the episode, in episodes 1 to 4
    case SCREEN_ELEMENT_KEYS:
        if ((u32)(g_saveData->episodeIndex - 1) < 4) {
            FormatToStringBounded(self->text, 0x200, "%d%c", self->shown, COUNTER_GLYPH_KEY);
        } else {
            self->text[0] = 0;
        }
        break;
    // Coins, where the world has them
    case SCREEN_ELEMENT_COINS:
        if (g_currentWorld->coinsEnabled != 0) {
            FormatToStringBounded(self->text, 0x200, "%c%d", COUNTER_GLYPH_COIN, self->shown);
        } else {
            self->text[0] = 0;
        }
        break;
    case SCREEN_ELEMENT_CHEST_COUNT:
        FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, *self->limit, 'V');
        break;
    case SCREEN_ELEMENT_MINIGAME_COUNT:
        FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, *self->limit, 'N');
        break;
    case SCREEN_ELEMENT_RACE_LAP:
        FormatToStringBounded(self->text, 0x200, "%c%d/%d", 'F', self->shown, *self->limit);
        break;
    case SCREEN_ELEMENT_NITRO_COUNT:
        FormatToStringBounded(self->text, 0x200, "%c%d", 'N', self->shown);
        break;
    case SCREEN_ELEMENT_RACE_PLACE:
        FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, *self->limit, 'V');
        break;
    // The two tallies count to the path followers' goal
    case SCREEN_ELEMENT_FIRST_TALLY:
        FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, g_pathFollowerTallyGoal, 'V');
        break;
    case SCREEN_ELEMENT_SECOND_TALLY:
        FormatToStringBounded(self->text, 0x200, "%c%d/%d", 'N', self->shown, g_pathFollowerTallyGoal);
        break;
    case SCREEN_ELEMENT_HACKING_CODES:
        FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, *self->limit, 'd');
        break;
    // A row of five pips after its icon, filled up to the count
    case SCREEN_ELEMENT_HACKING_HITS:
        FormatToStringBounded(self->text, 0x200, "%c%c%c%c%c%c", 's',
                      self->shown >= 1 ? 'b' : 'm', self->shown >= 2 ? 'b' : 'm',
                      self->shown >= 3 ? 'b' : 'm', self->shown >= 4 ? 'b' : 'm',
                      self->shown >= 5 ? 'b' : 'm');
        break;
    // [inference] never reached: index 14 is the gauge bar, not a counter caption
    case SCREEN_ELEMENT_GAUGE_BAR:
        FormatToStringBounded(self->text, 0x200, "rstuv");
        break;
    case SCREEN_ELEMENT_SWAMP_SKIFF_FUEL:
        FormatToStringBounded(self->text, 0x200, "%c%d/5", 'F', self->shown);
        break;
    case SCREEN_ELEMENT_COMPLETION_PERCENT:
        FormatToStringBounded(self->text, 0x200, "%d%%", self->shown);
        break;
    }
    SubstituteScreenElementGlyphs(self);
}
#endif

// How long a caption stays before sliding out (its hold time, slot 12): 2.5 s while the game
// clock runs, otherwise 0 (it stays until hidden).
f32 GetCaptionHoldTime(void)
{
    return g_gameClock.running != 0 ? 2.5f : 0.0f;
}

// Plays one of the timer's sounds, unpositioned at full volume.
static inline void PlayTimerSound(s32 sound)
{
    StartSoundEffect(sound, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Sets up a timer element (its init slot) in font 2 with no seconds or tenths shown yet, no
// warning time, hiding when stopped and the stopped state.
void InitTimerElement(TimerElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    self->lastTenth = self->lastSecond = -1;
    self->warnAt = TIMER_NO_WARNING;
    self->hideWhenStopped = 1;
    SetTimerState(self, TIMER_STATE_STOPPED);
}

// Per-frame update of a timer element: updates the slide; once the timer has stopped, an element
// sliding in or shown hides itself (at once when hideWhenStopped is set, otherwise a second after
// stopping); a running timer steps by the frame time.
void UpdateTimerElement(TimerElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    if (self->state == TIMER_STATE_STOPPED) {
        s32 stoppedASecondAgo = (1.0f <= g_gameTime - self->stateSince);
        if (IsArrivingOrShown(self->mode)) {
            if (self->hideWhenStopped != 0 || stoppedASecondAgo) {
                self->vt->hide(self);
            }
        }
    } else {
        StepTimer(self, g_frameDt);
    }
}

// The timer's draw scratch: first the color word Color reads, then the clock icon's string.
union TimerDrawScratch {
    s32 color;
    char icon[16];
};

// Draws the timer: its frame box, the clock icon, then the time text after it, in the warning
// color once the timer has warned.
#ifdef VERSION_EU
// PAL: the time after the icon is the 16-bit text from its second character, drawn through PAL's
// reader; the layout's fourth word is cleared.
void DrawTimerElement(TimerElement* self)
{
    TextBoxLayout layout;
    TimerDrawScratch scratch;
    S32P warnColor;
    if (self->wideText[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        scratch.color = color;
        layout.Color(&scratch.color);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&layout, 0);
        FrameStyle* frame = self->frame;
        if (frame != 0 && frame->font != 0) {
            frame->font->DrawFrame(frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
        scratch.icon[0] = TIMER_GLYPH_CLOCK;
        scratch.icon[1] = 0;
        DrawFontString(self->font, (u8*)scratch.icon, &layout, 0, &g_gsPacketWriter);
        // The time follows the icon, from the element's top
        f32 textX = self->x + MeasureFontString(self->font, (const u8*)scratch.icon);
        layout.y = self->y;
        layout.x = textX;
        if (self->warned != 0) {
            warnColor = self->warnColor;
            *(S32P*)&layout.color = warnColor;
        }
        PalTextReader reader(&self->wideText[1], self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawTimerElement(TimerElement* self)
{
    TextBoxLayout layout;
    TimerDrawScratch scratch;
    S32P warnColor;
    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        scratch.color = color;
        layout.Color(&scratch.color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        FrameStyle* frame = self->frame;
        if (frame != 0 && frame->font != 0) {
            frame->font->DrawFrame(frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
        scratch.icon[0] = TIMER_GLYPH_CLOCK;
        scratch.icon[1] = 0;
        DrawFontString(self->font, scratch.icon, &layout, 0, &g_gsPacketWriter);
        // The time follows the icon, from the element's top
        f32 textX = self->x + MeasureFontString(self->font, scratch.icon);
        layout.y = self->y;
        layout.x = textX;
        if (self->warned != 0) {
            warnColor = self->warnColor;
            *(S32P*)&layout.color = warnColor;
        }
        DrawFontString(self->font, &self->text[1], &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

// Starts the timer at startTime with no limit, warning or callbacks, counting down one second per
// second, in gray, and shows it (not yet counting: StartTimerCounting).
void StartTimer(TimerElement* self, f32 startTime)
{
    self->onWarn = 0;
    self->warned = 0;
    self->limit = 0;
    self->onEnd = 0;
    self->hideWhenStopped = 0;
    self->color = TIMER_COLOR_GRAY;
    self->rate = -1.0f;
    self->lastSecond = -1;
    self->lastTenth = -1;
    self->warnAt = TIMER_NO_WARNING;
    self->time = startTime;
    SetTimerState(self, TIMER_STATE_SHOWN);
    StepTimer(self, 0.0f);
    self->vt->show(self);
}

// Sets how fast the timer runs, in seconds per second (negative counts down).
void SetTimerRate(TimerElement* self, f32 rate)
{
    self->rate = rate;
}

// Sets the time at which the timer ends and the function to call then.
void SetTimerLimit(TimerElement* self, f32 limit, TimerElementFn onEnd)
{
    self->limit = limit;
    self->onEnd = onEnd;
}

// Lets a shown timer count.
void StartTimerCounting(TimerElement* self)
{
    SetTimerState(self, TIMER_STATE_COUNTING);
}

// Stops the timer and has its element hide at once.
void StopTimer(TimerElement* self)
{
    self->hideWhenStopped = 1;
    SetTimerState(self, TIMER_STATE_STOPPED);
}

// Steps the timer by dt (UpdateTimerElement each frame, StartTimer with 0): while counting it
// ticks (once a second, or twice a second in the last ten seconds of a countdown), advances the
// time by dt * rate, warns once at warnAt and ends at the limit (sound, stopped, onEnd); then
// rebuilds its text and size when a shown digit changes (PAL: formats it into a buffer of its own
// and sets it through SetScreenElementByteText).
void StepTimer(TimerElement* self, f32 dt)
{
#ifdef VERSION_EU
    char text[16];
#endif
    f32 shownTime = __builtin_fabsf(self->time);
    s32 oldSecond = (s32)shownTime;
    s32 oldTenths = (s32)(shownTime * 10.0f);
    s32 tenthOfSecond = (s32)((shownTime - (f32)oldSecond) * 10.0f);

    // Tick sounds: one each second, or two a second in the last ten seconds of a countdown
    if (self->state == TIMER_STATE_COUNTING)
    {
        f32 rate = self->rate;
        if (rate != 0.0f)
        {
            if (rate < 0.0f && 0.0f <= self->time && self->time < 10.0f)
            {
                if (tenthOfSecond != self->lastTenth)
                {
                    if (tenthOfSecond == 9)
                        PlayTimerSound(TIMER_SOUND_COUNTDOWN_TICK);
                    else if (tenthOfSecond == 4)
                        PlayTimerSound(TIMER_SOUND_COUNTDOWN_TOCK);
                }
            }
            else if (oldSecond != self->lastSecond)
            {
                PlayTimerSound((oldSecond & 1) ? TIMER_SOUND_TICK_ODD : TIMER_SOUND_TICK_EVEN);
            }
        }
    }
    self->lastTenth = tenthOfSecond;
    self->lastSecond = oldSecond;

    // Advance the time while the game runs; warn once at warnAt, and end at the limit
    if (g_gameClock.running != 0 && self->state == TIMER_STATE_COUNTING && (g_padRouting & PAD_ROUTING_PLAYER))
    {
        s32 warn = 0;
        s32 end = 0;
        f32 rate = self->rate;
        self->time = self->time + dt * rate;
        if (rate < 0.0f)
        {
            if (self->warnAt != TIMER_NO_WARNING && self->time <= self->warnAt)
                warn = 1;
            if (self->time <= self->limit)
                end = 1;
        }
        else if (rate > 0.0f)
        {
            if (self->warnAt != TIMER_NO_WARNING && self->warnAt <= self->time)
                warn = 1;
            if (self->time >= self->limit)
                end = 1;
        }
        if (warn && self->warned == 0)
        {
            self->warned = 1;
            if (self->onWarn != 0)
                self->onWarn(self, 0);
        }
        if (end)
        {
            self->time = self->limit;
            PlayTimerSound(TIMER_SOUND_END);
            SetTimerState(self, TIMER_STATE_STOPPED);
            if (self->onEnd != 0)
                self->onEnd(self, 1);
        }
        shownTime = __builtin_fabsf(self->time);
    }

    // Rebuild the text when a shown digit changes: below ten seconds "s.t" (seconds and tenths),
    // else "m:ss"; a timer just shown builds it on its first frame
    s32 show = 0;
    s32 withTenths = 0;
    s32 high;
    s32 low;
    s32 separator;
    s32 tenths;
    if (shownTime < 10.0f && (tenths = (s32)(shownTime * 10.0f)) != oldTenths)
    {
        high = tenths / 10;
        low = tenths % 10;
        separator = '.';
        withTenths = 1;
        show = 1;
    }
    else
    {
        s32 seconds = (s32)shownTime;
        if (seconds != oldSecond
            || (self->state == TIMER_STATE_SHOWN && g_gameClock.time - self->stateSince <= g_gameClock.dt))
        {
            high = seconds / 60;
            low = seconds % 60;
            separator = ':';
            show = 1;
        }
    }
    if (show)
    {
#ifdef VERSION_EU
        FormatToStringBounded(text, sizeof(text), "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        SetScreenElementByteText(self, text);
#else
        FormatToStringBounded(self->text, 0x200, "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        PushFontScale(self->font, self->scale, self->scale);
        f32 width = MeasureFontString(self->font, self->text);
        Font* font = self->font;
        SetScreenElementSize(self, width, (f32)font->height * font->sy);
        PopFontScale(self->font);
#endif
    }
}

// Changes the timer's state (a TimerState) and stamps the time of the change.
void SetTimerState(TimerElement* self, s32 state)
{
    if (self->state != state) {
        self->state = state;
        self->stateSince = g_gameTime;
    }
}

// The chest hunt manager's count caption stays until hidden (hold time 0).
f32 GetChestCountCaptionHoldTime(void)
{
    return 0.0f;
}

// The minigame count caption stays until hidden (hold time 0).
f32 GetMinigameCountCaptionHoldTime(void)
{
    return 0.0f;
}

// The swamp skiff's fuel caption stays until hidden (hold time 0).
f32 GetSwampSkiffFuelCaptionHoldTime(void)
{
    return 0.0f;
}

f32 g_gaugeBarX = 18.0f;
f32 g_gaugeBarY = 8.0f;
f32 g_gaugeBarWidth = 26.0f;
f32 g_gaugeBarHeight = 340.0f;

// The gauge's font, its icon glyph (drawn at the top) and the first of its letter glyphs (the
// letter field counts from it).
#define GAUGE_FONT FONT_ID_FALLBACK_B
#define GAUGE_GLYPH_ICON 'z'
#define GAUGE_GLYPH_FIRST_LETTER 'r'

// Starts the gauge's count from its episode's segments and returns the number of cells.
static inline s32 StartGaugeCount(GaugeBar* gauge)
{
    s32 cells = gauge->segmentCount * gauge->cellsPerSegment;
    gauge->segmentsLeft = gauge->segmentCount;
    gauge->cellsLeft = gauge->cellsPerSegment;
    return cells;
}

// Sets up the gauge element (its init slot): font 4 at scale 1, the number of segments and cells
// per segment by the current episode (the bar starts full in episodes 2 and 3, else rises to
// full), the bar's place from the gauge constants, and the element's size and the letter's place
// from the font: the icon above, then the letter centered below it.
void InitGauge(GaugeBar* self)
{
    s32 count = GAUGE_FONT;  // the font id, later the cell count
    SetupScreenElementText(self);
    self->font = GetFontById(count);
    self->scale = 1.0f;
    self->fillTarget = 1.0f;
    self->fill = 0;
    switch (g_saveData->episodeIndex) {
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
    f32 gap = 5.0f;
    self->barX = g_gaugeBarX * self->scale;
    self->barY = g_gaugeBarY * self->scale;
    self->barW = g_gaugeBarWidth * self->scale;
    self->barH = g_gaugeBarHeight * self->scale;
    PushFontScale(self->font, self->scale, self->scale);
    f32 lineHeight = (f32)self->font->height * self->font->sy;
    f32 iconWidth = self->font->Width(GAUGE_GLYPH_ICON);
    f32 letterHeight = (f32)self->font->height * self->font->sy;
    SetScreenElementSize(self, lineHeight, iconWidth + letterHeight + gap);
    PopFontScale(self->font);
    self->changedAt = 0;
    count = StartGaugeCount(self);
    self->letterX = lineHeight * 0.5f;
    self->letterY = iconWidth + gap + letterHeight * 0.5f;
    self->cellCount = count;
}

// Takes one cell off the gauge (moving to the next segment when a segment is used up), then
// sets its fill target to the cells left of the whole bar and notes the time of the change.
void DecrementGaugeCount(GaugeBar* self)
{
    s32 left = self->cellsLeft - 1;
    self->cellsLeft = left;
    if (left <= 0) {
        left = self->segmentsLeft - 1;
        self->segmentsLeft = left;
        if (left <= 0) {
            self->cellsLeft = 0;
            self->segmentsLeft = 0;
        } else {
            self->cellsLeft = self->cellsPerSegment;
        }
    }

    // The full segments still to go, then the cells of the current one
    s32 fullSegments = self->segmentsLeft - 1;
    if (fullSegments < 0) {
        fullSegments = 0;
    }
    self->fillTarget = (f32)(fullSegments * self->cellsPerSegment + self->cellsLeft) / (f32)self->cellCount;
    self->changedAt = g_gameClock.time;
}

RampProfile g_gaugeFillRamp = { 0.5f, 0.25f, 0.2f, 0.0f };

// Draws the vertical gauge element: a dark background bar, a fill bar in proportion to the fill
// value (which eases toward its target), whose color flashes from red toward gray for half a
// second after a change, the icon and the gauge's letter, which shakes for 0.75 s after a change.
void DrawGauge(GaugeBar* self)
{
    TextBoxLayout layout;
    // For a moment after a change the fill flashes and the letter shakes
    f32 flash = 0.0f;  // 1 at the change, falling to 0 over half a second
    s32 shaking = 0;
    if (self->changedAt != 0.0f) {
        f32 sinceChange = g_gameClock.time - self->changedAt;
        if (sinceChange < 0.5f) flash = 1.0f - (sinceChange + sinceChange);
        shaking = sinceChange < 0.75f;
    }
    u32 gray = 0xFF808080;
    // The dark bar, then the fill rising from its bottom, flashing from red to gray
    self->fill = ApproachValueWithRamp(self->fill, self->fillTarget, g_gameClock.dt, &g_gaugeFillRamp, 0);
    f32 emptyHeight = self->barH;
    f32 fillHeight = self->fill * emptyHeight;
    emptyHeight -= fillHeight;
    f32 barWidth = self->barW;
    layout.Pos(self->x + self->barX, self->y + self->barY);
    layout.Size(barWidth, emptyHeight);
    {
        Quad4 colorWord;
        colorWord.w[0] = gray;
        layout.Color(colorWord.w);
    }
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
#ifdef VERSION_EU
    SetTextLayoutVerticalPlacement(&layout, 0);
#endif
    {
        // The fill's color starts as the dark bar's
        Rgba4 fillColor;
        fillColor.r = 0x20; fillColor.g = 0x20; fillColor.b = 0x20; fillColor.a = 0xC0;
        WriteColoredSpritePacket(0x20, 0x20, 0x20, 0xC0, layout.x, layout.y, layout.x + layout.w, layout.y + layout.h, &g_gsPacketWriter);
        {
            layout.x = self->x + self->barX;
            layout.y = self->y + self->barY + emptyHeight;
            layout.w = self->barW;
            layout.h = fillHeight;
            Rgba4 settled, flashed;
            settled.r = 0x60; settled.g = 0; settled.b = 0; settled.a = 0xC0;
            flashed.r = 0xC0; flashed.g = 0xC0; flashed.b = 0xC0; flashed.a = 0xFF;
            LerpRgba4::Do(&fillColor, &settled, &flashed, flash);
        }
        WriteColoredSpritePacket(fillColor.r, fillColor.g, fillColor.b, fillColor.a, layout.x, layout.y, layout.x + layout.w, layout.y + layout.h, &g_gsPacketWriter);
    }
    // The gauge's icon, then its letter, shaking after a change
    PushFontScale(self->font, self->scale, self->scale);
    self->font->DrawTurned(self->x, self->y, GAUGE_GLYPH_ICON, layout.color.value, &g_gsPacketWriter);
    f32 dx = 0.0f;
    f32 dy = 0.0f;
    if (shaking) {
        dx = Sine(g_gameClock.elapsed * 40.0f) * 8.0f;
        dy = Cosine(g_gameClock.elapsed * 15.0f) * 4.0f;
    }
    layout.x = self->x + self->letterX + dx;
    layout.y = self->y + self->letterY + dy;
    layout.w = 0.0f;
    layout.h = 0.0f;
#ifdef VERSION_EU
    layout.verticalAlign = TEXT_ALIGN_CENTER;
    layout.verticalPlacement = TEXT_ALIGN_CENTER;
#else
    layout.horizontalAlign = TEXT_ALIGN_CENTER;
    layout.verticalAlign = TEXT_ALIGN_CENTER;
#endif
    char letter[2] = { self->letter + GAUGE_GLYPH_FIRST_LETTER, 0 };
#ifdef VERSION_EU
    DrawFontString(self->font, (u8*)letter, &layout, 0, &g_gsPacketWriter);
#else
    DrawFontString(self->font, letter, &layout, 0, &g_gsPacketWriter);
#endif
    PopFontScale(self->font);
}

// The font whose glyphs the captions' frame boxes are cut from (FrameStyle::font).
#define SCREEN_ELEMENT_FRAME_FONT FONT_ID_COUNTER

FrameStyle g_framedElementStyle = {0};

// Sets up a framed element (its init slot) with a 1.25 scaled copy of its font and, once the
// frame font is loaded, the shared frame style.
void InitFramedElement(ButtonHintElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(1.25f, 1.25f);
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_framedElementStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

#ifndef VERSION_EU
// Copies the text (or clears it for none or an empty one) and sizes the element to the text
// measured at the element's scale; an empty text has height 0.
void SetCaptionTextAndSize(ButtonHintElement* self, const char* text)
{
    if (text != 0 && GetStringLength(text)) {
        CopyString(self->text, text);
    } else {
        self->text[0] = 0;
    }
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(&self->text[0], self->font);
    f32 width, height;
    MeasureText(&reader, 0.0f, &width, &height);
    SetScreenElementSize(self, width, (self->text[0] != 0) ? height : 0.0f);
    PopFontScale(self->font);
}
#endif

// Draws the element's frame and text, both faded by multiplying their alpha by the element's
// blend (the frame style's color is restored afterwards).
#ifdef VERSION_EU
// PAL: the 16-bit text through PAL's reader; the layout is linked to the element's line record
// and has a fourth word (SetTextLayoutVerticalPlacement).

// PAL's layout (LayoutBuilder) with its line record and PAL's setter of its vertical alignment.
struct PalFadedFrameLayout : LayoutBuilder {
    void Link(void* p) { SetTextLayoutHorizontalAlign(this, p); }
    void SetVerticalPlacement(s32 f) { SetTextLayoutVerticalPlacement(this, f); }
};
// Draws a frame style's box behind a layout through its font (US StyleDrawerBuilder).
struct PalFrameStyleDrawer {
    static void Draw(FrameStyle* frame, PalFadedFrameLayout* layout, PacketWriter* writer)
    {
        Font* frameFont = frame->font;
        if (frameFont != 0) {
            frameFont->DrawFrame(frame, (TextBoxLayout*)layout, writer);
        }
    }
};

void DrawElementWithFadedFrame(ButtonHintElement* self)
{
    S32P fadedColor;
    PalFadedFrameLayout layout;
    if (self->wideText[0] != 0) {
        PalTextLines* lines = &self->lines;
        fadedColor = self->colorWord;
        ColorAlpha(&fadedColor) = (u8)((f32)ColorAlpha(&fadedColor) * self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 held = fadedColor.v;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        {
            S32P colorWord;
            colorWord.v = held;
            layout.Color(&colorWord.v);
        }
        layout.Link(lines);
        layout.SetVerticalAlign(0);
        layout.SetVerticalPlacement(0);
        FrameStyle* frame = self->frame;
        f32 scale;
        if (frame != 0) {
            S32P saved = *(S32P*)&frame->color;
            ColorAlpha(&frame->color) = (u8)((f32)ColorAlpha(&frame->color) * self->blend);
            PalFrameStyleDrawer::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = saved;
        }
        scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawElementWithFadedFrame(ButtonHintElement* self)
{
    S32P fadedColor;
    LayoutBuilder layout;
    S32P colorWord;  // the text color Color reads, then the frame's saved color

    if (self->text[0] != 0) {
        fadedColor = self->colorWord;
        ColorAlpha(&fadedColor) = (u8)((f32)ColorAlpha(&fadedColor) * self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 fadedBits = fadedColor.v;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        colorWord.v = fadedBits;
        layout.Color(&colorWord.v);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        FrameStyle* frame = self->frame;
        if (frame != 0) {
            colorWord = *(S32P*)&frame->color;
            ColorAlpha(&frame->color) = (u8)((f32)ColorAlpha(&frame->color) * self->blend);
            StyleDrawerBuilder::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = colorWord;
        }
        PushFontScale(self->font, self->scale, self->scale);
        TextReader reader(&self->text[0], self->font);
        DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

FrameStyle g_pointerCaptionStyle = {0};

// Sets up a caption (its init slot) with a 0.9 scaled copy of its font, a translucent gray color
// and, once the frame font is loaded, its frame style.
void InitPointerTextCaption(PointerTextCaption* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(0.9f, 0.9f);
    self->color = 0xDF7F7F7Fu;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_pointerCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

// Sets the caption's text, keeping only its pointer (setText slot): at once while hidden; while
// on screen (modes 1 to 3) a different text waits and the caption slides out first, the text
// being applied when it is hidden (SetElementModeApplyingPendingText).
#ifdef VERSION_EU
// PAL: the text is 16-bit (SetScreenElementWideText, CompareWideStrings).
void SetElementTextAfterSlideOut(PointerTextCaption* self, u16* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetScreenElementWideText(self, text);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    if (CompareWideStrings(self->wideText, text) == 0) {
        return;
    }
    self->pendingText = text;
    self->pending = 1;
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
}
#else
void SetElementTextAfterSlideOut(PointerTextCaption* self, const char* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetScreenElementText(self, text);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    if (CompareStrings(self->text, text) != 0) {
        self->pendingText = text;
        self->pending = 1;
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
    }
}
#endif

// Sets the caption's mode (setMode slot): when it becomes hidden with a text waiting, it takes
// the text and slides in again instead.
void SetElementModeApplyingPendingText(PointerTextCaption* self, s32 mode)
{
    if (self->pending != 0 && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->pending = 0;
#ifdef VERSION_EU
        SetScreenElementWideText(self, self->pendingText);
#else
        SetScreenElementText(self, self->pendingText);
#endif
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    SetScreenElementMode(self, mode);
}

// Whether the two elements are together or this one has a text waiting.
s32 AreElementsTogetherOrPending(PointerTextCaption* self, ScreenElement* other)
{
    return AreScreenElementsTogether(self, other) != 0 || self->pending != 0;
}

// Shows the caption, except while it slides out to change its text (it comes back by itself).
void ShowElementUnlessTextPending(PointerTextCaption* self)
{
    if (self->mode != SCREEN_ELEMENT_MODE_SLIDING_OUT || self->pending == 0) {
        ShowScreenElement(self);
    }
}

// Hides the caption; while it slides out to change its text it only drops the waiting text, so
// that it stays hidden.
void HideElementOrDropPendingText(PointerTextCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->pending != 0) {
        self->pending = 0;
    } else {
        HideScreenElement(self);
    }
}

// Draws a caption whose characters slide in one by one, each blended from its hidden x to its
// shown x as the element's blend rises (character i is in place at blend (i + 1) / length), with
// the frame box stretching along. Shown, it is drawn as plain text.
void DrawSlidingGlyphElement(PointerTextCaption* self)
{
    LayoutBuilder layout;
    s32 length;
    s32 i;
    f32 progress;  // how far the current character is along its slide, 0 to 1
    f32 rest;
    f32 shownX;
    f32 hiddenX;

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
#ifdef VERSION_EU
    length = GetWideStringLength(self->wideText);
#else
    length = GetStringLength(self->text);
#endif
    if (length == 0) {
        return;
    }
    // The frame starts with the first character and stretches from the hidden x as the blend rises
    shownX = self->shownX;
    hiddenX = self->hiddenX;
    progress = ClampFloatSelect::Of(self->blend / (1.0f / (f32)length), 0.0f, 1.0f);
    rest = 1.0f - progress;
    if (self->frame != 0) {
        s32 gray = (s32)TEXT_COLOR_NO_TINT;
        f32 width = shownX * self->blend + hiddenX * (1.0f - self->blend) + self->w;
        f32 height = self->h;
        layout.Pos(shownX * progress + hiddenX * rest, self->y);
        layout.Size(width, height);
        layout.Color(gray);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
#ifdef VERSION_EU
        SetTextLayoutVerticalPlacement(&layout, 0);
#endif
        Font* frameFont = self->frame->font;
        if (frameFont != 0) {
            frameFont->DrawFrame(self->frame, &layout, &g_gsPacketWriter);
        }
    }
    // Each character slides in a step after the one before it
    self->font->Begin(0, &g_gsPacketWriter);
    for (i = 0; i < length; i++) {
#ifdef VERSION_EU
        s32 ch = self->wideText[i];
#else
        s32 ch = self->text[i];
#endif
        f32 advance;
        progress = ClampFloatSelect::Of(self->blend / ((f32)(i + 1) / (f32)length), 0.0f, 1.0f);
        rest = 1.0f - progress;
        self->font->Draw(progress * shownX + rest * hiddenX, self->shownY, ch, self->color, &g_gsPacketWriter);
        advance = self->font->Width(ch);
        shownX += advance;
        hiddenX += advance;
    }
    self->font->End(0, &g_gsPacketWriter);
}

FrameStyle g_copiedCaptionStyle = {0};

// Sets up a caption (its init slot) with an unscaled copy of font 0 drawn at scale 0.8, a
// half-second slide-out and, once the frame font is loaded, its frame style.
void InitCopiedTextCaption(CopiedTextCaption* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_DEFAULT)->Clone(1.0f, 1.0f);
    self->scale = 0.8f;
    self->outTime = 0.5f;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_copiedCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

// Sets the caption's text, copying it (setText slot): at once while hidden; while on screen
// (modes 1 to 3) a different text, or any text once one already waits, is copied aside and the
// caption slides out first, the text being applied when it is hidden.
#ifdef VERSION_EU
// PAL: the text is 16-bit (SetScreenElementWideText, CompareWideStrings, CopyWideString).
void SetElementTextCopiedAfterSlideOut(CopiedTextCaption* self, u16* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetScreenElementWideText(self, text);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    if (self->pending == 0 && CompareWideStrings(self->wideText, text) == 0) {
        return;
    }
    self->pending = 1;
    if (text != 0) {
        CopyWideString(self->pendingText, text);
    } else {
        self->pendingText[0] = 0;
    }
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
}
#else
void SetElementTextCopiedAfterSlideOut(CopiedTextCaption* self, const char* text)
{
    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        SetScreenElementText(self, text);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SHOWN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    if (self->pending == 0 && CompareStrings(self->text, text) == 0) {
        return;
    }
    self->pending = 1;
    if (text != 0) {
        CopyString(self->pendingText, text);
    } else {
        self->pendingText[0] = 0;
    }
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
}
#endif

// The goals' glyphs in font 3 (key, vault) and font 1 (sprint), the first of each pair for a goal
// done, the second for one still to do; a sprint's best time follows its glyph, in the pale gold
// ~b2a83d at scale 1.0 (^10).
//
// Writes into text the glyphs of the goals levelHas names (LevelFlag bits: the level's treasure key,
// vault and Master Thief Sprint), separated by spaces, each showing whether the record has it
// done; a beaten sprint adds its best time left, as tenths of a second below one second,
// otherwise as minutes:seconds.
void FormatFlagGlyphs(char* text, const LevelRecord* record, u32 levelHas)
{
    u32 done = record->bits;
    *text = 0;
    if (levelHas & LEVEL_FLAG_KEY) {
        text += FormatToString(text, "&3%s&.", (done & LEVEL_FLAG_KEY) ? "k" : "l");
    }
    if (levelHas & LEVEL_FLAG_VAULT) {
        if (levelHas & LEVEL_FLAG_KEY) {
            *text++ = ' ';
        }
        text += FormatToString(text, "&3%s&.", (done & LEVEL_FLAG_VAULT) ? "v" : "w");
    }
    if (levelHas & LEVEL_FLAG_SPRINT) {
        u32 sprintBeaten;
        if (levelHas & (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT)) {
            *text++ = ' ';
        }
        sprintBeaten = done & LEVEL_FLAG_SPRINT;
        text += FormatToString(text, "&1%s", sprintBeaten ? "h" : "i");
        if (sprintBeaten) {
            f32 bestTime = record->sprintBestTimeLeft;
            if (bestTime < 1.0f) {
                FormatToString(text, "^10~b2a83d0.%d~.^.", (s32)(bestTime * 10.0f));
            } else {
                s32 seconds = (s32)bestTime;
                s32 minutes = seconds / 60;
                s32 secondsPastMinute = seconds % 60;
                FormatToString(text, "^10~b2a83d%d:%02d~.^.", minutes, secondsPastMinute);
            }
        }
        AppendString(text, "&.");
    }
}

// Sets the text to a level's name and goal glyphs from its id (the episode in the bits above 8,
// the level in the low byte), or "<unknown>" for -1.
#ifdef VERSION_EU
// PAL: the name and glyphs are built as a 16-bit text (SetElementWideTextFromEntry), and
// "<unknown>" is set through SetScreenElementByteText.
void SetElementTextFromPackedEntry(ScreenElement* self, s32 packed)
{
    if (packed != -1) {
        SetElementWideTextFromEntry(self, packed >> 8, (u8)packed);
        return;
    }
    SetScreenElementByteText(self, "<unknown>");
}
#else
void SetElementTextFromPackedEntry(ScreenElement* self, s32 levelId)
{
    if (levelId != -1) {
        SetElementTextFromEntry(self, levelId >> 8, (u8)levelId);
    } else {
        self->vt->setText(self, "<unknown>");
    }
}
#endif

#ifndef VERSION_EU
// US only: PAL builds a 16-bit text instead (SetElementWideTextFromEntry, matching/docs/VERSIONS.md).
// Sets the element's text to a level's name followed by the glyphs of its goals (FormatFlagGlyphs),
// for the level picker and the level's announcement.
void SetElementTextFromEntry(ScreenElement* self, s32 episode, s32 level)
{
    char glyphs[64];
    char text[64];
    s32 levelId = (episode << 8) | level;

    FormatFlagGlyphs(glyphs, &g_saveData->episodes[episode].levels[level], GetLevelFlags(levelId));
    if (GetStringLength(glyphs)) {
        // the separator only between a name and glyphs (tested again, though always true here)
        FormatToString(text, "%s%s%s", GetLevelName(levelId), GetStringLength(glyphs) ? " " : "", glyphs);
    } else {
        CopyString(text, GetLevelName(levelId));
    }
    self->vt->setText(self, text);
}
#endif

#ifdef VERSION_EU
// Only in PAL (US SetElementTextFromEntry): looks up a level's record and name by its episode and
// level, builds the 16-bit name followed by a space and the glyphs of its goals, if any, and
// passes it to the element's setText (slot 8).
// The two buffers the text is built in.
struct LevelEntryText {
    u16 name[0x80];             // 0x00: the level's name, then the glyphs
    char glyphs[0x40];          // 0x100: the goals' glyphs (FormatFlagGlyphs)
};

void SetElementWideTextFromEntry(ScreenElement* self, s32 episode, s32 level)
{
    LevelEntryText buffers;
    s32 levelId = (episode << 8) | level;
    LevelRecord* record = &g_saveData->episodes[episode].levels[level];
    u32 levelHas = GetLevelFlags(levelId);
    CopyWideString(buffers.name, (const u16*)GetLevelName(levelId));
    char* glyphs = buffers.glyphs;
    FormatFlagGlyphs(glyphs, record, levelHas);
    if (GetStringLength(glyphs) != 0) {
        AppendStringToWide(buffers.name, (const u8*)" ");
        AppendStringToWide(buffers.name, (const u8*)glyphs);
    }
    self->vt->setText(self, (const char*)buffers.name);
}
#endif

// The names the level picker shows, by level (the first, empty, for none).
#ifdef VERSION_EU
// PAL: the entries are text ids (and -1 for the first), where US has pointers to the strings: each
// episode's title is its first movie's.
const char* g_episodeTitles[6] = {
    (const char*)-1,
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_TIDE_OF_TERROR),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_SUNSET_SNAKE_EYES),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_VICIOUS_VOODOO),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_FIRE_IN_THE_SKY),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_COLD_HEART_OF_HATE)
};
#else
const char* g_episodeTitles[6] = { "", "Tide of Terror", "Sunset Snake Eyes", "Vicious Voodoo", "Fire in the Sky", "The Cold Heart of Hate" };
#endif

#ifndef VERSION_EU
// US only: PAL builds a 16-bit text instead (SetEpisodeSummaryWideText, matching/docs/VERSIONS.md).
// Sets the element's text to an episode's title followed by found / total, with its glyph, for each
// goal its levels have: treasure keys, vaults and Master Thief Sprints (the counts in font 1, the
// totals in pale gold, the glyphs as FormatFlagGlyphs draws them).
void SetEpisodeSummaryText(ScreenElement* self, s32 episode)
{
    char text[0x200];
    s32 keys, vaults, sprints;
    CountEpisodeLevelFlags(episode, &keys, &vaults, &sprints);
    EpisodeRecord* record = &g_saveData->episodes[episode];
    CopyString(text, g_episodeTitles[episode]);
    char* end = text + GetStringLength(text);
    if (keys)
        end += FormatToString(end, " &1%d^10~b2a83d/%d~.^.&.&3k&.", record->keysFound, keys);
    if (vaults)
        end += FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.&.&3v&.", keys ? " " : "", record->vaultsOpened, vaults);
    if (sprints)
        FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.h&.", (keys || vaults) ? " " : "", record->sprintsBeaten, sprints);
    self->vt->setText(self, text);
}
#endif

#ifdef VERSION_EU
// Only in PAL: formats up to three counts of the episode's record (its keys, vaults and sprints, by
// CountEpisodeLevelFlags) into an 8-bit buffer with US SetEpisodeSummaryText's three formats,
// appends it to the episode's name from the text table widened to 16 bits, and hands that to the
// element's setText (slot 8).
void SetEpisodeSummaryWideText(ScreenElement* self, s32 episode)
{
    char counts[0x80];
    u16 text[0x80];
    s32 keys, vaults, sprints;
    CountEpisodeLevelFlags(episode, &keys, &vaults, &sprints);
    EpisodeRecord* record = &g_saveData->episodes[episode];
    char* end = counts;
    counts[0] = 0;
    if (keys != 0) {
        end += FormatToString(end, " &1%d^10~b2a83d/%d~.^.&.&3k&.", record->keysFound, keys);
    }
    if (vaults != 0) {
        end += FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.&.&3v&.", keys != 0 ? " " : "", record->vaultsOpened, vaults);
    }
    if (sprints != 0) {
        FormatToString(end, "%s&1%d^10~b2a83d/%d~.^.h&.", (keys != 0 || vaults != 0) ? " " : "", record->sprintsBeaten, sprints);
    }
    CopyWideString(text, (const u16*)GetTextTableEntry((s32)g_episodeTitles[episode]));
    AppendStringToWide(text, (const u8*)counts);
    self->vt->setText(self, (const char*)text);
}
#endif

// Sets the element's mode. Hiding it with a copied text waiting (the slide-out of
// SetElementTextCopiedAfterSlideOut has ended) applies that text and slides it in again instead;
// hiding it for good ends the announcement.
void SetElementModeApplyingCopiedText(CopiedTextCaption* self, s32 mode)
{
    if (self->pending != 0 && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->pending = 0;
#ifdef VERSION_EU
        SetScreenElementWideText(self, self->pendingText);
#else
        SetScreenElementText(self, self->pendingText);
#endif
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->announce = 0;
    }
    SetScreenElementMode(self, mode);
}

// Shows the element, except while it slides out to change its text (the new text slides in by
// itself).
void ShowElementUnlessCopiedTextPending(CopiedTextCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->pending != 0) return;
    ShowScreenElement(self);
}

// Hides the element; while it already slides out to change its text, it only drops the new text so
// that it stays hidden.
void HideElementOrDropCopiedText(CopiedTextCaption* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->pending != 0) {
        self->pending = 0;
    } else {
        HideScreenElement(self);
    }
}

// The letterbox's bar at the bottom of the screen at full blend (PAL's on its 468.6-unit screen).
#ifdef VERSION_EU
#define LETTERBOX_HEIGHT 54.305084f
#else
#define LETTERBOX_HEIGHT 66.40001f
#endif
// The depth the screen's sprites and lines are drawn at, in front of everything.
#define GS_DEPTH_NEAREST 0x0FFFFFF0

// The tests of the screen's flat sprites: depth written, always passing.
#define SCREEN_TEST_DEPTH_ONLY GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
// A flat translucent sprite: two A+D writes (the tests, the blend), its color and two corners.
#define SCREEN_SPRITE_REGS GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2)

// Draws a message element: its text, faded by the element's blend, with a translucent black bar
// behind it at the bottom of the screen when it is not an announcement; hidden while the Binocucom's
// view is on screen.
#ifdef VERSION_EU
// PAL: the 16-bit text through PAL's reader, and the layout's fourth word cleared; the letterbox's
// blend is read through its label (g_letterboxBlend).

// PAL's layout (LayoutBuilder) with PAL's setter of its vertical alignment.
struct PalMessageLayout : LayoutBuilder {
    void SetVerticalPlacement(s32 v) { SetTextLayoutVerticalPlacement(this, v); }
};
extern f32 g_letterboxBlend;

void DrawMessageElement(CopiedTextCaption* self)
{
    S32P textColor;
    PalMessageLayout layout;
    S32P color;
    f32 fade;
    f32 dropY;
    f32 textScale;
    if (self->wideText[0] == 0) {
        return;
    }
    // Hidden under the Binocucom's view
    BinocucomScreen* binocucom = &g_binocucomScreen;
    if (binocucom->mode != 0) {
        if ((u32)(binocucom->state - BINOCUCOM_STATE_LOOK) < 2) {
            return;
        }
    }
    // An announcement drops with the letterbox's bar; a message fades with its blend
    if (self->announce != 0) {
        fade = 1.0f;
        dropY = (fade - g_letterboxBlend) * LETTERBOX_HEIGHT;
    } else {
        fade = self->blend;
        dropY = 0.0f;
    }
    // the element's color with its alpha scaled by the fade
    textColor = self->colorWord;
    ColorAlpha(&textColor) = (u8)((f32)ColorAlpha(&textColor) * fade);
    f32 width = self->w;
    f32 height = self->h;
    s32 colorBits = textColor.v;
    layout.Pos(self->shownX, self->shownY + dropY);
    layout.Size(width, height);
    color.v = colorBits;
    layout.Color(&color.v);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    layout.SetVerticalPlacement(0);
    // A message sits on a translucent black bar along the bottom, the letterbox's height (unfaded
    // over a map page of the warp menu)
    if (self->announce == 0) {
        PacketWriter* gs = &g_gsPacketWriter;
        f32 barFade = fade;
        WarpPageList* mapScreens = &g_mapScreenList;
        if (mapScreens->open != 0 && mapScreens->current != 0 && mapScreens->current->mode == 2) {
            barFade = 1.0f;
        }
        ((u8*)&color)[0] = 0;
        ((u8*)&color)[1] = 0;
        ((u8*)&color)[2] = 0;
        ColorAlpha(&color) = (u8)(barFade * 64.0f);
        f32 barTop = dropY + SCREEN_HEIGHT - LETTERBOX_HEIGHT;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRegisterWrite(gs, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS));
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRgbaEntry(gs, color.v);
        AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(barTop), 0xFFFFFF0, 0);
        AddGifXyzfEntry(gs, ScreenToGs::X(640.0f), ScreenToGs::Y(SCREEN_HEIGHT), 0xFFFFFF0, 0);
    }
    textScale = self->scale;
    PushFontScale(self->font, textScale, textScale);
    PalTextReader reader(self->wideText, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
#else
void DrawMessageElement(CopiedTextCaption* self)
{
    S32P textColor;
    LayoutBuilder layout;
    S32P color;
    f32 fade;
    f32 dropY;
    f32 width;
    f32 height;
    s32 colorBits;

    if (self->text[0] == 0) {
        return;
    }
    // Hidden under the Binocucom's view
    if (g_binocucomScreen.mode != 0 && (u32)(g_binocucomScreen.state - BINOCUCOM_STATE_LOOK) < 2) {
        return;
    }
    // An announcement drops with the letterbox's bar; a message fades with its blend
    if (self->announce != 0) {
        fade = 1.0f;
        dropY = (1.0f - g_letterboxElement.blend) * LETTERBOX_HEIGHT;
    } else {
        fade = self->blend;
        dropY = 0.0f;
    }
    // the element's color with its alpha scaled by the fade
    textColor = self->colorWord;
    ColorAlpha(&textColor) = (u8)(s32)((f32)ColorAlpha(&textColor) * fade);
    colorBits = textColor.v;
    width = self->w;
    height = self->h;
    layout.Pos(self->shownX, self->shownY + dropY);
    layout.Size(width, height);
    color.v = colorBits;
    layout.Color(&color.v);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    // A message sits on a translucent black bar along the bottom, the letterbox's height (unfaded
    // over a map page of the warp menu)
    if (self->announce == 0) {
        PacketWriter* gs = &g_gsPacketWriter;
        f32 barFade = fade;
        if (g_mapScreenList.open != 0 && g_mapScreenList.current != 0 && g_mapScreenList.current->mode == 2) {
            barFade = 1.0f;
        }
        // black, half opaque (64 of the GS's 128) at full fade
        ((u8*)&color)[0] = 0;
        ((u8*)&color)[1] = 0;
        ((u8*)&color)[2] = 0;
        ColorAlpha(&color) = (u8)(s32)(barFade * 64.0f);
        f32 barTop = dropY + SCREEN_HEIGHT - LETTERBOX_HEIGHT;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, SCREEN_SPRITE_REGS);
        AddGifRegisterWrite(gs, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRgbaEntry(gs, (u32)color.v);
        AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(barTop), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    }
    PushFontScale(self->font, self->scale, self->scale);
    TextReader reader(&self->text[0], self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
#endif

// Sets up the replay prompt with its own copy of the counters' font and the text "B", with no
// owner sequence yet.
void InitReplayPromptElement(ReplayPromptElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER)->Clone(1.0f, 1.0f);
#ifdef VERSION_EU
    SetScreenElementByteText(self, "B");
#else
    self->vt->setText(self, "B");
#endif
    self->owner = 0;
}

// Per-frame update of the replay prompt: shown while a played step sequence owns it (offering its
// replay), during play with no menu over it, and while Sly is not in a Circle move on a target;
// hidden otherwise.
void UpdateReplayPromptElement(ReplayPromptElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->owner != 0 && (g_player == 0 || g_player->state != PLAYER_STATE_CONTEXT)
        && g_elementStack.state == ELEMENT_STACK_PLAY && g_elementStack.count < 2) {
        self->vt->show(self);
        return;
    }
    self->vt->hide(self);
}

// Draws the element's text plus the glyph "L" (the L1 button that replays the sequence) of the
// icons' font centered on it (2 right, 14 down), its size pulsing between 0.5 and 0.6 with the
// elapsed time.
void DrawReplayPromptElement(ReplayPromptElement* self)
{
    TextBoxLayout layout;
    Quad4 color;
    s32 gray = (s32)TEXT_COLOR_NO_TINT;
    DrawScreenElementText(self);
    f32 pulse = Cosine(WrapAngle(g_elapsedTime * 8.0f)) * 0.5f + 0.5f;
    Font* font = GetFontById(FONT_ID_ICONS);
    f32 glyphScale = pulse * 0.1f + 0.5f;
    PushFontScale(font, glyphScale, glyphScale);
#ifdef VERSION_EU
    f32 width = MeasureFontString(font, (const u8*)"L");
#else
    f32 width = MeasureFontString(font, "L");
#endif
    f32 height = (f32)font->height * font->sy;
    layout.Pos(self->x + 2.0f + self->w * 0.5f - width * 0.5f, self->y + 14.0f + self->h * 0.5f - height * 0.5f);
    layout.Size(width, height);
    color.w[0] = gray;
    layout.Color(&color.w[0]);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
#ifdef VERSION_EU
    SetTextLayoutVerticalPlacement(&layout, 0);
    DrawFontString(font, (u8*)"L", &layout, 0, &g_gsPacketWriter);
#else
    DrawFontString(font, "L", &layout, 0, &g_gsPacketWriter);
#endif
    PopFontScale(font);
}

// Sets up the letterbox element with a slide-out time of 0.5 s.
void InitLetterboxElement(LetterboxElement* self)
{
    SetupScreenElementText(self);
    self->outTime = 0.5f;
}

// Sets the letterbox's mode, as the screen fade allows: while the screen fades out the bars stay
// as they are; while it fades in they come up only on entering a new level, at once, and with
// them the copied caption announces the level's name and goals (outside Paris and step
// sequences). Hiding the bars hides the announcement and the saving icon too.
void SetElementModeFollowingFade(LetterboxElement* self, s32 mode)
{
    if (self->mode != mode) {
        // While the screen fades out, it keeps its mode
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT) {
            if (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT || mode == SCREEN_ELEMENT_MODE_HIDDEN) {
                mode = self->mode;
            }
        }
        // While it fades in, the bars come up only for a new level, announcing the level's name
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_IN) {
            if (mode == SCREEN_ELEMENT_MODE_SLIDING_IN || mode == SCREEN_ELEMENT_MODE_SHOWN) {
                mode = SCREEN_ELEMENT_MODE_HIDDEN;
                if ((g_worldLoadFlags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0) {
                    mode = SCREEN_ELEMENT_MODE_SHOWN;
                    if (g_saveData->episodeIndex != 0 && g_activeStepSequence == 0) {
                        CopiedTextCaption* caption = &g_copiedTextCaption;
                        caption->pending = 0;
                        caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_HIDDEN);
#ifdef VERSION_EU
                        SetElementWideTextFromEntry(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
#else
                        SetElementTextFromEntry(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
#endif
                        caption->announce = 1;
                        SetScreenElementHoldTime(caption, 0.0f);
                        caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_SHOWN);
                    }
                }
            }
        }
        // Going away takes the announcement and the saving icon with it
        if (self->mode != mode && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            CopiedTextCaption* announcement = &g_copiedTextCaption;
            if (announcement->announce != 0) {
                announcement->vt->setMode(announcement, SCREEN_ELEMENT_MODE_HIDDEN);
            }
            SavingIconElement* savingIcon = &g_savingIconElement;
            if (savingIcon->withLetterbox != 0) {
                savingIcon->vt->setMode(savingIcon, SCREEN_ELEMENT_MODE_HIDDEN);
            }
        }
    }
    SetScreenElementMode(self, mode);
}

// Draws the letterbox's black bars, LETTERBOX_HEIGHT high at full blend, across the top and the
// bottom of the screen: one sprite each on the GS.
void DrawLetterboxElement(LetterboxElement* self)
{
    f32 barHeight = self->blend * LETTERBOX_HEIGHT;
    f32 bottomBarTop = SCREEN_HEIGHT - barHeight;
    BeginGifTag(&g_gsPacketWriter, GS_PRIM_SPRITE, 7,
                GIF_REGS7(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(&g_gsPacketWriter, 0x80000000);     // black
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(barHeight), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(bottomBarTop), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
}

f32 g_titleFontScaleX = 0.9f;
f32 g_titleFontScaleY = 0.9f;
FrameStyle g_titleStyle = {0};

// The title screen's logo: its animation record and its size on screen.
#define TITLE_LOGO_ANIM_RECORD 0x493
#define TITLE_LOGO_WIDTH 366.75f
#define TITLE_LOGO_HEIGHT 165.75f
// The logo sprite's tests: alpha test failing every pixel but still writing its color (the depth
// untouched), depth always passing.
#define TITLE_LOGO_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
// TEX1_1: bilinear filtering when magnified and minified. CLAMP_1: clamped in u and in v.
#define GS_TEX1_LINEAR 0x60
#define GS_CLAMP_BOTH 5

// Sets up the title element with a scaled copy of its font and the counters' font as its frame;
// with the logo's record present it is sized to the logo, otherwise it shows the game's title as
// text.
void InitTitleElement(TitleElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_titleFontScaleX, g_titleFontScaleY);
    if (GetFontById(FONT_ID_COUNTER) != 0) {
        self->frame = &g_titleStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->icon = FindAnimRecord(TITLE_LOGO_ANIM_RECORD);
    if (self->icon != 0) {
        SetScreenElementSize(self, TITLE_LOGO_WIDTH, TITLE_LOGO_HEIGHT);
    } else {
#ifdef VERSION_EU
        const char* text = GetTextTableEntry(PAL_TEXT_GAME_TITLE);
        self->vt->setText(self, text);
#else
        self->vt->setText(self, "Sly Cooper\nand the Thievius Raccoonus");
#endif
    }
}

// Draws the title element: the logo as one textured sprite over the element's rectangle when it
// has one, otherwise its text.
void DrawTitleElement(TitleElement* self)
{
    if (self->icon != 0) {
        TextureTable* textures = self->icon->elems;
        ImageRecord* image = (ImageRecord*)textures->entries[0];
        u64 tex0 = GetTextureRegisterBits(textures, 0, 0);
        Quad4 color;
        BeginGifTag(&g_gsPacketWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_UV, 10,
                    GIF_REGS10(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD,
                               GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2));
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, TITLE_LOGO_TEST);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEX0_1, tex0);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEX1_1, GS_TEX1_LINEAR);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_CLAMP_1, GS_CLAMP_BOTH);
        color.w[0] = (s32)0x80808080;      // untinted, opaque (0x80 is the GS's 1.0)
        AddGifRgbaEntry(&g_gsPacketWriter, color.w[0]);
        // the image's bottom-left texel at the top-left corner, its top-right at the bottom-right
        // [inference: the image is stored upside down]
        AddGifUvEntry(&g_gsPacketWriter, 0, image->height << 4);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(self->x), ScreenToGs::Y(self->y), 0, 0);
        AddGifUvEntry(&g_gsPacketWriter, image->width << 4, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(self->x + self->w), ScreenToGs::Y(self->y + self->h), 0, 0);
    } else {
        DrawScreenElementText(self);
    }
}

f32 g_promptFontScaleX = 0.7f;
f32 g_promptFontScaleY[2] = { 0.6f, 0.0f };
#ifdef VERSION_EU
// PAL: the three entries are text ids, where US has pointers to the strings.
const char* g_promptTexts[3] = { (const char*)PAL_TEXT_PROMPT_NEW_GAME, (const char*)PAL_TEXT_PROMPT_RESUME_GAME, (const char*)PAL_TEXT_PROMPT_MENU };
// PAL: 0, where US has a pointer to the string; no PAL code reads it (RebuildPromptWideText names
// PAL_TEXT_NO_CONTROLLER itself).
const char* g_noControllerText = (const char*)0x0;
#else
const char* g_promptTexts[3] = { "Press START button for New Game", "Press START button to Resume Game", "Press SELECT button for Menu" };
const char* g_noControllerText = "No Controller";
#endif
FrameStyle g_promptStyle = {0};

// The pad record's connection mode once a controller is connected and ready [inference].
#define PAD_CONNECTION_READY 3
// The prompt's text: g_promptTexts's two first lines, and its line for the menu.
enum PromptText { PROMPT_TEXT_NEW_GAME = 0, PROMPT_TEXT_RESUME_GAME = 1, PROMPT_TEXT_MENU = 2 };

// Sets up the title screen's prompt with a scaled copy of its font and the counters' font as its
// frame, reads whether a controller is connected and whether a game can be resumed, and builds its
// text.
void InitPromptElement(PromptElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_promptFontScaleX, g_promptFontScaleY[0]);
    if (GetFontById(FONT_ID_COUNTER)) {
        self->frame = &g_promptStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    s32 offersResume = 0;
    self->offersResume = 0;
    *(s32*)&self->controllerConnected = g_padConnectionMode == PAD_CONNECTION_READY;
    if (g_memoryCardNewestSlot != 0 && g_memoryCardNewestSlot->data.totalTime != 0.0f) {
        offersResume = 1;
    }
    self->offersResume = offersResume;
#ifdef VERSION_EU
    RebuildPromptWideText(self);
#else
    RebuildPromptText(self);
#endif
}

#ifndef VERSION_EU
// US only: PAL builds a 16-bit text instead (RebuildPromptWideText, matching/docs/VERSIONS.md).
// Rebuilds the prompt's text: in gray, "Press START" for a new game or to resume it over "Press
// SELECT button for Menu" when a controller is connected, otherwise "No Controller" in red; then
// sizes the element to the text.
void RebuildPromptText(PromptElement *self)
{
    RgbaBytes color;

    if (self->controllerConnected != 0) {
        color.c[0] = 0x6F;
        color.c[1] = 0x6F;
        color.c[2] = 0x6F;
        color.c[3] = 0xFF;
        self->rgba = color;
        const char* startLine = g_promptTexts[self->offersResume ? PROMPT_TEXT_RESUME_GAME : PROMPT_TEXT_NEW_GAME];
        FormatToString(self->text, "%s\n%s", startLine, g_promptTexts[PROMPT_TEXT_MENU]);
    } else {
        color.c[0] = 0x6F;
        color.c[1] = 0x1F;
        color.c[2] = 0x1F;
        color.c[3] = 0xFF;
        self->rgba = color;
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
// US only: PAL has no prompt pending word and puts SetScreenElementMode in this slot (matching/docs/VERSIONS.md).
// Sets the prompt's mode; hiding it with a change waiting rebuilds the text and slides it in again
// instead.
void SetElementModeRebuildingText(PromptElement* self, s32 mode)
{
    if (self->pending != 0 && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->pending = 0;
        RebuildPromptText(self);
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    SetScreenElementMode(self, mode);
}
#endif

#ifdef VERSION_EU
// Only in PAL (US RebuildPromptText): builds the prompt's 16-bit text on the stack from PAL's text
// table (a line, a separator, an optional third), sets the color at +0x518 (gray with a
// controller, red without) and passes the text to the element's setText (slot 8).
void RebuildPromptWideText(PromptElement* self)
{
    u16 text[256];
    Rgba4 c;
    if (self->controllerConnected != 0) {
        c.r = 0x6F;
        c.g = 0x6F;
        c.b = 0x6F;
        c.a = 0xFF;
        *(Rgba4*)&self->rgba = c;
        CopyWideString(text, (const u16*)GetTextTableEntry((s32)g_promptTexts[self->offersResume != 0]));     // new game or resume
        AppendStringToWide(text, (const u8*)"\n");
        AppendWideString(text, (u16*)GetTextTableEntry((s32)g_promptTexts[PROMPT_TEXT_MENU]));
        if (g_languageCount >= 2) {
            AppendStringToWide(text, (const u8*)"\n");
            AppendWideString(text, (u16*)GetTextTableEntry(PAL_TEXT_PROMPT_LANGUAGE));
        }
    } else {
        c.r = 0x6F;
        c.g = 0x1F;
        c.b = 0x1F;
        c.a = 0xFF;
        *(Rgba4*)&self->rgba = c;
        CopyWideString(text, (const u16*)GetTextTableEntry(PAL_TEXT_NO_CONTROLLER));
    }
    self->vt->setText(self, (const char*)text);
}
#endif

// Per-frame update of the prompt: on the title screen it rebuilds its text when a controller has
// been connected or disconnected or the resume offer has changed, then updates the slide.
void UpdatePromptElement(PromptElement* self)
{
    if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        s32 offersResume = 0;
        s32 controllerConnected = g_padConnectionMode == PAD_CONNECTION_READY;
        if (g_memoryCard.newestSlot != 0 && g_memoryCard.newestSlot->data.totalTime != 0.0f) {
            offersResume = 1;
        }
        if ((controllerConnected == 0) != (self->controllerConnected == 0) || (offersResume == 0) != (self->offersResume == 0)) {
            self->controllerConnected = controllerConnected;
            self->offersResume = offersResume;
#ifdef VERSION_EU
            RebuildPromptWideText(self);
#else
            RebuildPromptText(self);
#endif
        }
    }
    UpdateScreenElementSlide(self);
}

// Draws the prompt: its frame and text, right-aligned, placed between where it hides and where it
// rests by the blend, its alpha pulsing between 0 and 255 with the elapsed time.
void DrawPromptElement(PromptElement* self)
{
    LayoutBuilder layout;
    S32P pulsingColor;
    S32P color;
#ifdef VERSION_EU
    PalTextLines* lines = &self->lines;
#endif

    f32 pulse = Sine(g_elapsedTime * 3.0f);
    pulsingColor = self->colorWord;
    ColorAlpha(&pulsingColor) = (u8)(s32)((pulse * 0.5f + 0.5f) * 255.0f);
    f32 shown = g_elementBlendLimit <? self->blend;
    f32 hidden = 1.0f - shown;
    f32 width = self->w;
    f32 height = self->h;
    s32 colorBits = pulsingColor.v;
    layout.Pos(hidden * self->hiddenX + shown * self->shownX, hidden * self->hiddenY + shown * self->shownY);
    layout.Size(width, height);
    color.v = colorBits;
    layout.Color(&color.v);
#ifdef VERSION_EU
    // PAL's layout: the line record, then the horizontal alignment (right), then the vertical
    layout.SetHorizontalAlign((s32)lines);
    layout.SetVerticalAlign(TEXT_ALIGN_END);
    SetTextLayoutVerticalPlacement(&layout, TEXT_ALIGN_START);
#else
    layout.SetHorizontalAlign(TEXT_ALIGN_END);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
#endif
    if (self->frame != 0) {
        StyleDrawerBuilder::Draw(self->frame, &layout, &g_gsPacketWriter);
    }
    PushFontScale(self->font, self->scale, self->scale);
#ifdef VERSION_EU
    PalTextReader reader(&self->wideText[0], self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
#else
    TextReader reader(&self->text[0], self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
#endif
    PopFontScale(self->font);
}

// A line's tests, in two parts the flag picks separately: with the depth test the alpha test is on
// (failing every pixel, which keeps only the color: the depth is left as it was) and the depth
// method is nearer only; without it the alpha test is off and the depth always passes.
#define LINE_TEST_FLAGS GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, 0)
#define GS_TEST_ATE 1
#define GS_TEST_ZTST(method) ((method) << 17)

// Draws one line between two points in GS coordinates (x, y, z of each end) in the RGBA color
// given (its alpha 0 to 255, halved to the GS's 0 to 128), blended when it is not opaque; with
// depthTest, only where it is nearer than what is drawn.
void DrawLineSegment(s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, void* color, s32 depthTest)
{
    u8* rgba = (u8*)color;
    BeginGifTag(&g_gsPacketWriter, rgba[3] < 0xFF ? GS_PRIM_LINE | GS_PRIM_BLEND : GS_PRIM_LINE, 4,
                GIF_REGS4(GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1,
                        (u64)(depthTest ? LINE_TEST_FLAGS | GS_TEST_ATE : LINE_TEST_FLAGS)
                        | (depthTest ? GS_TEST_ZTST(GS_ZTEST_GREATER) : GS_TEST_ZTST(GS_ZTEST_ALWAYS)));

    // the alpha rounded to half, (a + 1) / 2, above the red, green and blue bytes
    AddGifRgbaEntry(&g_gsPacketWriter, ((u32)((rgba[3] + 1) & 0x1FE) << 23) | (rgba[2] << 16) | (rgba[1] << 8) | rgba[0]);
    AddGifXyzfEntry(&g_gsPacketWriter, x0, y0, z0, 0);
    AddGifXyzfEntry(&g_gsPacketWriter, x1, y1, z1, 0);
    CloseGifTag(&g_gsPacketWriter, 0);
}

f32 g_letterPopDuration = 0.1f;
f32 g_letterGlyphScale = 1.3f;

// The glyphs of the counters' font the Mz. Ruby game shows: hers for the call, Sly's for the
// response [inference: the key and life icons of the counters].
#define MZ_RUBY_CALL_GLYPH 'K'
#define MZ_RUBY_RESPONSE_GLYPH 'L'

// Sets up one of the Mz. Ruby game's two glyphs: the counters' font, its glyph as text, and its
// size at the glyph's full scale.
#ifdef VERSION_EU
// PAL: the glyph is set as a 16-bit text through the element's setText, which sizes it.
void InitLetterGlyphElement(BeatGlyphElement* self)
{
    u16 glyph[2];
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    if ((u8*)self == (u8*)&g_mzRubyResponseGlyphElement) {
        glyph[1] = 0;
        glyph[0] = MZ_RUBY_RESPONSE_GLYPH;
    } else if ((u8*)self == (u8*)&g_mzRubyCallGlyphElement) {
        glyph[1] = 0;
        glyph[0] = MZ_RUBY_CALL_GLYPH;
    }
    self->vt->setText(self, (const char*)glyph);
}
#else
void InitLetterGlyphElement(BeatGlyphElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER);
    if (self == &g_mzRubyResponseGlyphElement) {
        FormatToString(self->text, "%c", MZ_RUBY_RESPONSE_GLYPH);
    } else if (self == &g_mzRubyCallGlyphElement) {
        FormatToString(self->text, "%c", MZ_RUBY_CALL_GLYPH);
    }
    PushFontScale(self->font, g_letterGlyphScale, g_letterGlyphScale);
    self->w = MeasureFontString(self->font, self->text);
    Font* font = self->font;
    self->h = (f32)font->height * font->sy;
    PopFontScale(self->font);
}
#endif

// Draws a Mz. Ruby glyph popping up: since it appeared its size follows a parabola from 0 up to
// g_letterGlyphScale (1.3), then down to 1 g_letterPopDuration later, where it stays; times the
// element's scale. Nothing is drawn at size 0.
#ifdef VERSION_EU
// PAL: the 16-bit text through PAL's reader, with the layout's fourth word set. PAL never sets the
// size it hands to the layout: its two floats are read before they are written (they sit in $f20
// and $f21).

// PAL's layout (LayoutBuilder) with PAL's setter of its vertical alignment.
struct PalLetterGlyphLayout : LayoutBuilder {
    void SetVerticalPlacement(s32 f) { SetTextLayoutVerticalPlacement(this, f); }
};

void DrawLetterGlyphElement(ScreenElement* self)
{
    PopCurve curve;
    s32 color;
    f32 width;      // never set: PAL passes whatever $f20 and $f21 hold
    f32 height;
    f32 size = 1.0f;
    curve.start = g_letterGlyphScale;
    curve.none = 0;
    curve.k = (1.0f - g_letterGlyphScale) / (g_letterPopDuration * g_letterPopDuration);
    f32 peakTime = Fpu::Sqrt(g_letterGlyphScale / curve.k);
    f32 age = g_elapsedTime - self->since;
    if (!(peakTime + g_letterPopDuration < age)) {
        f32 sincePeak = age - peakTime;
        size = (curve.floor >? curve.start + sincePeak * (sincePeak * curve.k));
    }
    size *= self->scale;
    if (!(size <= 0.0f)) {
        PushFontScale(self->font, size, size);
        PalTextReader reader(self->wideText, self->font, 0);
        PalLetterGlyphLayout layout;
        s32 colorBits = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color = colorBits;
        layout.Color((s32*)&color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        layout.SetVerticalPlacement(TEXT_ALIGN_START);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawLetterGlyphElement(ScreenElement* self)
{
    PopCurve curve;
    LayoutBuilder layout;
    s32 color;
    f32 size = 1.0f;
    curve.start = g_letterGlyphScale;
    curve.none = 0;
    // size = start + k * t * t with t from the peak, which reaches 1 at t = g_letterPopDuration
    curve.k = (1.0f - g_letterGlyphScale) / (g_letterPopDuration * g_letterPopDuration);
    f32 peakTime = Fpu::Sqrt(g_letterGlyphScale / curve.k);
    f32 age = g_elapsedTime - self->since;
    if (!(peakTime + g_letterPopDuration < age)) {
        f32 sincePeak = age - peakTime;
        size = (curve.floor >? curve.start + sincePeak * (sincePeak * curve.k));
    }
    size *= self->scale;
    if (!(size <= 0.0f)) {
        PushFontScale(self->font, size, size);
        char* text = self->text;
        f32 width = MeasureFontString(self->font, text);
        Font* font = self->font;
        f32 height = (f32)font->height * font->sy;
        s32 colorBits = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color = colorBits;
        layout.Color(&color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        DrawFontString(self->font, text, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

f32 g_savingIconElementScale = 0.7f;

// Sets up the saving icon: the icons' font at 0.7, slides of 0.25 s with no hold, and the icon's
// current glyph as its text (sizing it), whose visible flag (its first byte) is then cleared.
#ifdef VERSION_EU
// PAL: the glyph is a 16-bit text of one character, and the visible flag cleared is its first
// 16-bit character.
void InitSavingIconElement(SavingIconElement* self)
{
    f32 slideTime = 0.25f;
    u16 glyphText[2];
    s32 glyph;

    SetupScreenElementText(self);
    SetScreenElementSlideInTime(self, slideTime);
    SetScreenElementSlideOutTime(self, slideTime);
    SetScreenElementHoldTime(self, 0.0f);
    Font* font = GetFontById(FONT_ID_ICONS);
    f32 scale = *(f32*)&g_savingIconElementScale;
    self->font = font;
    SetScreenElementScale(self, scale);
    glyph = GetSavingIconGlyph();
    glyphText[1] = 0;
    glyphText[0] = glyph;
    self->vt->setText(self, (const char*)glyphText);
    self->wideText[0] = 0;
}
#else
void InitSavingIconElement(SavingIconElement* self)
{
    f32 slideTime = 0.25f;
    char glyphText[2];

    SetupScreenElementText(self);
    SetScreenElementSlideInTime(self, slideTime);
    SetScreenElementSlideOutTime(self, slideTime);
    SetScreenElementHoldTime(self, 0.0f);
    self->font = GetFontById(FONT_ID_ICONS);
    SetScreenElementScale(self, g_savingIconElementScale);
    glyphText[0] = GetSavingIconGlyph();
    glyphText[1] = 0;
    self->vt->setText(self, glyphText);
    self->text[0] = 0;
}
#endif

// Sets the saving icon's mode; hiding it also ends its ride on the letterbox (withLetterbox).
void SetSavingIconElementMode(SavingIconElement* self, s32 mode)
{
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->withLetterbox = 0;
    }
    SetScreenElementMode(self, mode);
}

// Draws the saving icon, the icons' font's 'a' and 'b' in turn (the icon the autosave notice shows,
// "When the following icon appears, your progress is being saved"), and after it the completion
// percent in pale gold, dropped with the letterbox's bar while withLetterbox is set. Shown while
// the letterbox is up it keeps withLetterbox for its first 2 s; otherwise it hides itself once it
// has been up a second and the background job (the save, StartMemoryCardSave) has ended.
void DrawSavingIconElement(SavingIconElement* self)
{
    TextBoxLayout layout;
    s32 color[4];
    char text[0x20];
    f32 dropY;
    f32 age;
    s32 colorBits;
    s32 glyph;
    const char* format;
    char* textStart;
    f32 width;
    f32 height;

    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    // With the letterbox it stays 2 s; otherwise it hides a second after the save job ends
    age = g_elapsedTime - self->since;
    if (self->mode == SCREEN_ELEMENT_MODE_SHOWN) {
        if (g_letterboxElement.mode == self->mode) {
            self->withLetterbox = age < 2.0f;
        }
    }
    if (self->withLetterbox != 0) {
        dropY = (1.0f - g_letterboxElement.blend) * LETTERBOX_HEIGHT;
    } else {
        dropY = 0.0f;
        if (self->mode == SCREEN_ELEMENT_MODE_SHOWN) {
            if (1.0f < age) {
                if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
                    self->vt->hide(self);
                }
            }
        }
    }
    colorBits = self->color;
    width = self->w;
    height = self->h;
    layout.Pos(self->x, self->y + dropY);
    layout.Size(width, height);
    color[0] = colorBits;
    layout.Color(color);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
#ifdef VERSION_EU
    SetTextLayoutVerticalPlacement(&layout, TEXT_ALIGN_START);
#endif
    // the glyph, then the percent in font 1, pale gold, at 0.7
    format = "%c&1^07~b2a83d%d%%&.";
    textStart = text;
    glyph = GetSavingIconGlyph();
    FormatToString(textStart, format, glyph, ComputeCompletionPercent(g_saveData));
    PushFontScale(self->font, self->scale, self->scale);
#ifdef VERSION_EU
    PalTextReader reader((u8*)textStart, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
#else
    TextReader reader(textStart, self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
#endif
    PopFontScale(self->font);
}

GlyphCycleTable g_savingIconGlyphs = { (s8*)"ab", 0 };

// The saving icon's glyph to show now, of g_savingIconGlyphs ("ab"): the next one every 0.2 s of
// elapsed time. The autosave notice's title shows the same glyph (UpdatePauseMenu).
GlyphChar GetSavingIconGlyph(void)
{
    s32 step = (s32)(g_elapsedTime * 5.0f);
    u32 glyphCount = GetStringLength((const char*)g_savingIconGlyphs.p);
    return g_savingIconGlyphs.p[(u32)step % glyphCount];
}

// The file's static initializer: on the construction pass at the highest priority it walks the
// elements of three arrays that need no construction, then builds the five frame styles. The
// 16 bytes left of two layout setters follow it.
void ConstructScreenTextStyles(s32 initialize, s32 priority)
{
    if (priority == 0xFFFF && initialize) {
        s32 i;
        // the three arrays' element constructions, empty: by their lengths [inference] the two
        // portrait arcs' points (57, PAL's 69) and the stacked captions' four items
        for (i = sizeof(g_leftArcElement.pts) / sizeof(PortraitArcPoint) - 1; i != -1; i--) {
        }
        for (i = sizeof(g_rightArcElement.pts) / sizeof(PortraitArcPoint) - 1; i != -1; i--) {
        }
        for (i = 3; i != -1; i--) {
        }
        // Each style: zeroed, its glyph, padding, scale 0.3 and the frame color (blue 0x4B,
        // green 0x7D, opaque)
        FillMemory(&g_framedElementStyle, 0, sizeof(FrameStyle));
        g_framedElementStyle.glyph = '-';
        g_framedElementStyle.paddingX = 2.0f;
        g_framedElementStyle.paddingY = 1.0f;
        g_framedElementStyle.scaleY = g_framedElementStyle.scaleX = 0.3f;
        g_framedElementStyle.color = 0xFF7D4B00;
        FillMemory(&g_pointerCaptionStyle, 0, sizeof(FrameStyle));
        g_pointerCaptionStyle.glyph = '-';
        g_pointerCaptionStyle.paddingX = 2.0f;
        g_pointerCaptionStyle.paddingY = -4.0f;
        g_pointerCaptionStyle.scaleY = g_pointerCaptionStyle.scaleX = 0.3f;
        g_pointerCaptionStyle.color = 0xFF7D4B00;
        FillMemory(&g_copiedCaptionStyle, 0, sizeof(FrameStyle));
        g_copiedCaptionStyle.glyph = '=';
        g_copiedCaptionStyle.paddingX = 2.0f;
        g_copiedCaptionStyle.paddingY = -4.0f;
        g_copiedCaptionStyle.scaleY = g_copiedCaptionStyle.scaleX = 0.3f;
        g_copiedCaptionStyle.color = 0xFF7D4B00;
        FillMemory(&g_titleStyle, 0, sizeof(FrameStyle));
        g_titleStyle.glyph = '-';
        g_titleStyle.paddingX = 2.0f;
        g_titleStyle.paddingY = -4.0f;
        g_titleStyle.scaleY = g_titleStyle.scaleX = 0.3f;
        g_titleStyle.color = 0xFF7D4B00;
        FillMemory(&g_promptStyle, 0, sizeof(FrameStyle));
        g_promptStyle.glyph = '-';
        g_promptStyle.paddingX = 2.0f;
        g_promptStyle.paddingY = -4.0f;
        g_promptStyle.scaleY = g_promptStyle.scaleX = 0.3f;
        g_promptStyle.color = 0xFF7D4B00;
    }
}

LINKER_REMNANT(func_001AEC80);

// Constructs the screen text styles once at startup.
void ConstructScreenTextStylesAtStartup(void)
{
    ConstructScreenTextStyles(1, 0xFFFF);
}
