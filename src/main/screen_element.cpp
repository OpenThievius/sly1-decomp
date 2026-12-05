// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1AA268 to 0x1AECB0, built whole (config/us/files.tsv): the screen
// elements' shared methods (SetupScreenElementText sets one up) and those of the screen elements built
// on them, up to the static initialiser that builds this file's text styles (ConstructScreenTextStyles)
// and its _GLOBAL_$I$ (ConstructScreenTextStylesAtStartup). Its .rodata (0x24CBD0 to 0x24CFBB) is the
// strings, FLT_MAX literals and jump tables of its functions; its .data (0x2743A0 to 0x2744B8)
// is the globals below, each defined before the first function that reads it, so that the
// strings of the name tables land between their neighbours' as in retail. Named after the
// screen elements (screen_element.h) whose methods it holds.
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
#include "functions/group_marker.h"
#include "functions/memory_card.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/warp_menu.h"
#include "functions/anim_record.h"
#include "functions/sound_system.h"
#include "functions/text_format.h"
#include "functions/base_object.h"
#include "functions/font.h"
#include "functions/game_progress.h"

// A text's colour with no tint (the top byte is the alpha).
#define TEXT_COLOR_NO_TINT 0xFF808080
// GetFontById's fonts: the counters' font, and the two that lend a glyph another font lacks.
#define FONT_ID_COUNTER 2
#define FONT_ID_FALLBACK_A 3
#define FONT_ID_FALLBACK_B 4
// g_charClassFlags: the bit of a decimal digit.
#define CHAR_CLASS_DIGIT 4
// The screen's layout units: 640 across, 492.8 down, in lines 1.1 units high.
#define SCREEN_WIDTH 640.0f
#define SCREEN_HEIGHT 492.800018f
#define SCREEN_LINE_HEIGHT 1.1f
#define SCREEN_LINES_PER_UNIT 0.9090909f    // 1 / SCREEN_LINE_HEIGHT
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

// A text reader and the size MeasureText gives for it.
struct MeasuredText {
    TextReader reader;
    f32 x;
    f32 y;
};

// What g_resumePromptSource points to: a float at 0x0C whose being nonzero makes the prompt offer
// to resume the game rather than start a new one (InitPromptElement, UpdatePromptElement); retail
// never sets the pointer.
struct ResumePromptSource { u8 pad0[0xC]; f32 offersResume; };

// A colour and a text reader, one frame slot (RebuildPromptText).
struct ColoredText { RgbaBytes col; u8 pad[12]; TextReader reader; };

struct GlyphCycleTable { s8* p; s32 pad; };

// The gauge's font (Font, font.h) as DrawGauge calls its table's entry 8 (DrawFontGlyphTurned):
// the position's two floats declared before the glyph, the colour and the writer. FontVt's own
// order (the method's, floats last) loads the colour after the floats, where retail loads it
// before them, so DrawGauge keeps this form of the entry.
struct FontMethodEntry { s16 delta; s16 index; void (*fn)(void* self, f32 x, f32 y, s32 a, s32 b, void* c); };
struct GaugeIconFont { u8 pad[0x4C]; FontMethodEntry* vtbl; };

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
    static void Draw(FrameStyle* h, LayoutBuilder* out, void* tbl)
    {
        if (h->font != 0) {
            const FontVt* vt = h->font->vt;
            // the class's this-adjustment from its vtable, not a field
            vt->drawBox((Font*)((u8*)h->font + vt->adj9), h, out, tbl);
        }
    }
};

// The font object's calls.
struct FontCalls {
    // the class's this-adjustment from its vtable, not a field
    static f32 Advance(Font* f, s32 ch) { return f->vt->width((Font*)((u8*)f + f->vt->adj3), ch); }
    // the class's this-adjustment from its vtable, not a field
    static void Begin(Font* f, Vec4U* clip, PacketWriter* d) { f->vt->begin((Font*)((u8*)f + f->vt->adj4), clip, d); }
    // the class's this-adjustment from its vtable, not a field
    static void Glyph(Font* f, s32 ch, s32 color, PacketWriter* d, f32 x, f32 y) { f->vt->draw(x, y, (Font*)((u8*)f + f->vt->adj6), ch, color, d); }
    // the class's this-adjustment from its vtable, not a field
    static void End(Font* f, Vec4U* clip, PacketWriter* d) { f->vt->end((Font*)((u8*)f + f->vt->adj7), clip, d); }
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

extern void* const g_screenElements[];
extern Font* g_defaultFont;
extern ElementPlaceTable g_elementPlaces;
extern s8 g_fontEscapeKeys[];
extern u8 g_charClassFlags[];
extern s32 g_pathFollowerTallyGoal;
extern s32 g_padConnectionMode;
extern s32 g_worldLoadFlags;
extern ResumePromptSource* g_resumePromptSource;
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
extern f32 g_cyclingGlyphElementScale;
extern GlyphCycleTable g_cyclingGlyphSet;

void StepTimer(TimerElement* self, f32 value);
void FormatCounterCaption(CounterCaption* self);
void RebuildPromptText(PromptElement* self);
void SetElementTextFromEntry(ScreenElement* self, s32 hi, s32 lo);
// The letter GetCyclingGlyph picks: PAL reads the table's bytes unsigned (docs/VERSIONS.md).
#ifdef VERSION_EU
typedef u8 GlyphChar;
#else
typedef s8 GlyphChar;
#endif
GlyphChar GetCyclingGlyph(void);
void ConstructScreenTextStyles(s32 a, s32 b);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 CompareStrings(const char* a, const char* b);
extern "C" f32 Cosine(f32 x);
extern "C" f32 Sine(f32 x);

// Gives a text element its defaults: the default font, scale 1.0, no tint and an empty text. It is
// the base's set-up (slot 1), and the other elements' set-ups begin by calling it.
void SetupScreenElementText(ScreenElement* self)
{
    Font* defaultFont = g_defaultFont;
    u32 noTint = TEXT_COLOR_NO_TINT;
    self->font = defaultFont;
    self->scale = 1.0f;
    self->color = noTint;
    self->text[0] = 0;
}

// The slide's easing, 2p - p * p: a quadratic's coefficients, constant first, as Quadratic16
// (include/shapes.h) holds them. Its alignment to 16 starts the file's .data on 16, 8 bytes after
// object_pool.cpp's last screen element (g_completionPercentCaption, 0x280 bytes) ends: the linker's padding.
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
    TextReader reader;
    InitTextReader(&reader, self->text, self->font);
    f32 width, height;
    MeasureText(&reader, 0.0f, &width, &height);
    SetScreenElementSize(self, width, height);
    PopFontScale(self->font);
}

// Rewrites the element's text with the escapes it needs to draw: a character the element's font
// lacks is drawn in font 3 or 4, whichever has it ("&<font key><char>&."), and the digits after a
// '/' (the "of 5" of "3/5") are drawn small and gold ("^05~b2a83d" ... "~.^."). Runs after a
// counter caption's text is built.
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
                *dst = *(u8*)src;
                dst++;
            }
        } else {
            *dst = *(u8*)src;
            dst++;
        }
    }
    *dst = 0;
    CopyString(self->text, rewritten);
}

// Sets the scale the element's text is measured and drawn at.
void SetScreenElementScale(ScreenElement* self, f32 scale)
{
    self->scale = scale;
}

// Draws a text element (slot 9): its frame, if it has one, then its text at its place and size, in
// its colour and at its scale. An element with no text draws nothing.
void DrawScreenElementText(ScreenElement* self)
{
    TextBoxLayout layout;
    s32 color;
    FrameStyle* frame;
    f32 scale;

    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 elementColor = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color = elementColor;
        layout.Color(&color);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        // The frame behind the text, drawn by its font
        frame = self->frame;
        if (frame != 0) {
            Font* frameFont = *(Font**)frame;
            if (frameFont != 0) {
                const FontVt* vt = frameFont->vt;
                // the class's this-adjustment from its vtable, not a field
                vt->drawBox((Font*)((u8*)frameFont + vt->adj9), frame, &layout, &g_gsPacketWriter);
            }
        }
        scale = self->scale;
        PushFontScale(self->font, scale, scale);
        DrawFontString(self->font, &self->text[0], &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}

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
    // Two nested tests: one test of the range (|| or &&) folds into a subtract-and-compare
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
    s32 together = 0;
    s32 mode = self->mode;
    if ((IsArrivingOrShown(mode) && IsArrivingOrShown(other->mode))
        || (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT)
        || (other->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && mode == SCREEN_ELEMENT_MODE_SHOWN)) {
        together = 1;
    }
    return together;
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
// that one); the margins dx and dy place it in that area (0 centres, a negative one counts from the
// far edge), on a whole screen line. The hidden place is past the edge it slides in from. A hidden
// or shown element moves to its place at once.
void PlaceScreenElement(ScreenElement* self)
{
    ElementPlace* place = self->place;
    f32 left = 0.0f;
    f32 right = SCREEN_WIDTH;
    f32 bottom = SCREEN_HEIGHT;
    f32 top = left;

    // The free area: the screen, less the first element along the anchor chain that is on screen
    // with this one
    if (place->anchor != SCREEN_ELEMENT_NONE) {
        ScreenElement** elements = (ScreenElement**)g_screenElements;
        ElementPlace* places = (ElementPlace*)&g_elementPlaces;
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
    ElementPlace* place = (ElementPlace*)&g_elementPlaces;
    s32 i;

    for (i = 0; i < SCREEN_ELEMENT_COUNT; i++, place++) {
        s32 anchor = place->anchor;
        if (anchor != SCREEN_ELEMENT_NONE) {
            if (((ScreenElement**)g_screenElements)[anchor] == moved) {
                PlaceScreenElement(((ScreenElement**)g_screenElements)[i]);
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
    case SCREEN_ELEMENT_PAIR_CONTROLLER_COUNT:
    case SCREEN_ELEMENT_MINIGAME_COUNT:
    case SCREEN_ELEMENT_RACE_LAP:
    case SCREEN_ELEMENT_NITRO_COUNT:
    case SCREEN_ELEMENT_RACE_PLACE:
    case SCREEN_ELEMENT_HIT_COUNT_A:
    case SCREEN_ELEMENT_HIT_COUNT_B:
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
    TextReader reader;
    f32 counted;
    s32 whole;
    s32 target;
    s32* targetPtr;

    UpdateScreenElementSlide(self);
    targetPtr = self->target;
    // Count the shown value toward the target at the rate, carrying the fraction between frames
    if (self->shown == *targetPtr) {
        return;
    }
    if (self->shown >= 0) {
        counted = g_frameDt * self->rate + self->fraction;
        whole = (s32)counted;
        self->fraction = counted - (f32)whole;
        target = *self->target;
        if (target < self->shown) {
            s32 down = self->shown - whole;
            self->shown = target < down ? down : target;
        } else {
            s32 up = self->shown + whole;
            self->shown = up < target ? up : target;
        }
    } else {
        self->shown = *targetPtr;
    }
    // Arrived: call the done callback once, then rebuild the text and size
    if (self->shown == *self->target && self->onDone != 0) {
        self->onDone(self->doneArg);
        self->onDone = 0;
        self->doneArg = 0;
    }
    FormatCounterCaption(self);
    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        InitTextReader(&reader, &self->text[0], self->font);
        f32 width = SumTextWidth(&reader);
        f32 height = (f32)self->font->height * self->font->sy;
        SetScreenElementSize(self, width, height);
        PopFontScale(self->font);
    } else {
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}

// Draws the counter caption's text, faded with the pause menu while that is up.
void DrawCounterCaption(CounterCaption* self)
{
    TextBoxLayout layout;
    S32P fadedColor;
    s32 colorWord;
    Quad4 color;    // a 16-byte slot in retail's frame, its first word passed (a lone s32 or a later
                    // declaration moves the reader)
    TextReader reader;
    f32 fade;
    f32 width;
    f32 height;
    PauseMenu* pauseMenu;

    if (self->text[0] == 0) {
        return;
    }
    // The alpha is the pause menu's fade, or opaque while it is not up
    pauseMenu = &g_pauseMenuElement;
    fade = 1.0f;
    if (pauseMenu->mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        fade = pauseMenu->fade;
    }
    fadedColor = self->colorWord;
    ((u8*)&fadedColor)[3] = (u8)(s32)(fade * 255.0f);
    colorWord = fadedColor.v;
    width = self->w;
    height = self->h;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    color.w[0] = colorWord;
    layout.Color(&color.w[0]);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(&reader, &self->text[0], self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// Builds a counter caption's text from the counter it shows and the shown value, in the counter
// font's icon letters ([inference] each letter is the counter's icon): the value with its icon and,
// where the counter has one, its total ("3/5"); a row of five pips for the second hit count; a
// percentage for the completion caption. Lives, keys and coins show nothing where they do not
// apply. Then adds the glyph escapes (SubstituteScreenElementGlyphs).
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
    case SCREEN_ELEMENT_PAIR_CONTROLLER_COUNT:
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
    case SCREEN_ELEMENT_HIT_COUNT_A:
        FormatToStringBounded(self->text, 0x200, "%d/%d%c", self->shown, *self->limit, 'd');
        break;
    // A row of five pips after its icon, filled up to the count
    case SCREEN_ELEMENT_HIT_COUNT_B:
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
    self->font = GetFontById(2);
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
        // mode 1 or 2: sliding in or shown
        if ((u32)(self->mode - SCREEN_ELEMENT_MODE_SLIDING_IN) < 2) {
            if (self->hideWhenStopped != 0 || stoppedASecondAgo) {
                self->vt->hide(self);
            }
        }
    } else {
        StepTimer(self, g_frameDt);
    }
}

// Draws the timer: its frame box, the clock icon, then the time text after it, in the warning
// colour once the timer has warned.
void DrawTimerElement(TimerElement* self)
{
    TextBoxLayout layout;
    Quad4 scratch;  // first the colour word Color reads, then the clock icon's one-character string
    S32P warnColor;
    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        scratch.w[0] = color;
        layout.Color(&scratch.w[0]);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            Font* frameFont = frame->font;
            if (frameFont != 0) {
                const FontVt* vt = frameFont->vt;
                // the class's this-adjustment from its vtable, not a field
                vt->drawBox((Font*)((u8*)frameFont + vt->adj9), frame, &layout, &g_gsPacketWriter);
            }
        }
        f32 scale = self->scale;
        u8* writer = (u8*)&g_gsPacketWriter;
        PushFontScale(self->font, scale, scale);
        ((u8*)&scratch)[0] = TIMER_GLYPH_CLOCK;
        ((u8*)&scratch)[1] = 0;
        DrawFontString(self->font, (const char*)&scratch, &layout, 0, (PacketWriter*)writer);
        // The time follows the icon, from the element's top
        f32 iconWidth = MeasureFontString(self->font, (const char*)&scratch);
        f32 textX = self->x + iconWidth;
        layout.y = self->y;
        layout.x = textX;
        if (self->warned != 0) {
            warnColor = self->warnColor;
            *(S32P*)&layout.color = warnColor;
        }
        DrawFontString(self->font, &self->text[1], &layout, 0, (PacketWriter*)writer);
        PopFontScale(self->font);
    }
}

// Starts the timer at startTime with no limit, warning or callbacks, counting down one second per
// second, in grey, and shows it (not yet counting: StartTimerCounting).
void StartTimer(TimerElement* self, f32 startTime)
{
    self->onWarn = 0;
    self->warned = 0;
    self->limit = 0;
    self->onEnd = 0;
    self->hideWhenStopped = 0;
    self->color = TIMER_COLOR_GREY;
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
// rebuilds its text and size when a shown digit changes.
void StepTimer(TimerElement* self, f32 dt)
{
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
    if (g_gameClock.running != 0 && self->state == TIMER_STATE_COUNTING && (g_padRouting & 2))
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
        FormatToStringBounded(self->text, 0x200, "%c%d%c%s%d", TIMER_GLYPH_CLOCK, high, separator,
                              (low < 10 && !withTenths) ? "0" : "", low);
        PushFontScale(self->font, self->scale, self->scale);
        f32 width = MeasureFontString(self->font, self->text);
        Font* font = self->font;
        SetScreenElementSize(self, width, (f32)font->height * font->sy);
        PopFontScale(self->font);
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

// The pair controller's count caption stays until hidden (hold time 0).
f32 GetPairCaptionHoldTime(void)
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
#define GAUGE_FONT 4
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
// from the font: the icon above, then the letter centred below it.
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
    f32 total = (f32)self->cellCount;
    s32 fullSegments = self->segmentsLeft - 1;
    if (fullSegments < 0) {
        fullSegments = 0;
    }
    self->fillTarget = (f32)(fullSegments * self->cellsPerSegment + self->cellsLeft) / total;
    self->changedAt = g_gameClock.time;
}

RampProfile g_gaugeFillRamp = { 0.5f, 0.25f, 0.2f, 0.0f };

// Draws the vertical gauge element: a dark background bar, a fill bar in proportion to the fill
// value (which eases toward its target), whose colour flashes from red toward grey for half a
// second after a change, the icon and the gauge's letter, which shakes for 0.75 s after a change.
void DrawGauge(GaugeBar* self)
{
    TextBoxLayout layout;
    // For a moment after a change the fill flashes and the letter shakes
    f32 flash = 0.0f;  // 1 at the change, falling to 0 over half a second
    s32 shaking = 0;
    if (self->changedAt != flash) {
        f32 sinceChange = g_gameClock.time - self->changedAt;
        if (sinceChange < 0.5f) flash = 1.0f - (sinceChange + sinceChange);
        shaking = sinceChange < 0.75f;
    }
    u32 grey = 0xFF808080;
    // The dark bar, then the fill rising from its bottom, flashing from red to grey
    self->fill = ApproachValueWithRamp(self->fill, self->fillTarget, g_gameClock.dt, &g_gaugeFillRamp, 0);
    f32 emptyHeight = self->barH;
    f32 fillHeight = self->fill * emptyHeight;
    emptyHeight -= fillHeight;
    f32 barWidth = self->barW;
    layout.Pos(self->x + self->barX, self->y + self->barY);
    layout.Size(barWidth, emptyHeight);
    {
        Quad4 colorWord;
        colorWord.w[0] = grey;
        layout.Color(colorWord.w);
    }
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    {
    Rgba4 fillColor;
    fillColor.r = 0x20; fillColor.g = 0x20; fillColor.b = 0x20; fillColor.a = 0xC0;
    // the dark colour given as constants (passing fillColor's bytes, which hold the same, loads
    // them back and reorders the stores)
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
    GaugeIconFont* iconFont = (GaugeIconFont*)self->font;
    FontMethodEntry* drawGlyph = &iconFont->vtbl[8];
    // the class's this-adjustment from its vtable, not a field
    drawGlyph->fn((u8*)self->font + drawGlyph->delta, self->x, self->y, GAUGE_GLYPH_ICON, layout.color.value, &g_gsPacketWriter);
    f32 dx = 0.0f;
    f32 dy = dx;
    if (shaking) {
        dx = Sine(g_gameClock.elapsed * 40.0f) * 8.0f;
        dy = Cosine(g_gameClock.elapsed * 15.0f) * 4.0f;
    }
    layout.x = self->x + self->letterX + dx;
    layout.y = self->y + self->letterY + dy;
    layout.w = 0.0f;
    layout.h = 0.0f;
    layout.horizontalAlign = TEXT_ALIGN_CENTER;
    layout.verticalAlign = TEXT_ALIGN_CENTER;
    char letter[2] = { self->letter + GAUGE_GLYPH_FIRST_LETTER, 0 };
    DrawFontString(self->font, letter, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// The font whose glyphs the captions' frame boxes are cut from (FrameStyle::font).
#define SCREEN_ELEMENT_FRAME_FONT 2

FrameStyle g_framedElementStyle = {0};

// Sets up a framed element (its init slot) with a 1.25 scaled copy of its font and, once the
// frame font is loaded, the shared frame style.
void InitFramedElement(ButtonHintElement* self)
{
    const FontVt* vt;

    SetupScreenElementText(self);
    vt = self->font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)self->font + vt->adj1), 1.25f, 1.25f);
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_framedElementStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

// Copies the text (or clears it for none or an empty one) and sizes the element to the text
// measured at the element's scale; an empty text has height 0.
void SetCaptionTextAndSize(ButtonHintElement* self, const char* text)
{
    MeasuredText measured;

    if (text != 0 && GetStringLength(text)) {
        CopyString(self->text, text);
    } else {
        self->text[0] = 0;
    }
    f32 scale = self->scale;
    PushFontScale(self->font, scale, scale);
    InitTextReader(&measured.reader, &self->text[0], self->font);
    f32 noLimit = 0.0f;
    MeasureText(&measured.reader, noLimit, &measured.x, &measured.y);
    f32 width = measured.x;
    SetScreenElementSize(self, width, (self->text[0] != 0) ? measured.y : 0.0f);
    PopFontScale(self->font);
}

// Draws the element's frame and text, both faded by multiplying their alpha by the element's
// blend (the frame style's colour is restored afterwards).
void DrawElementWithFadedFrame(ButtonHintElement* self)
{
    S32P fadedColor;
    LayoutBuilder layout;
    S32P colorWord;  // the text colour Color reads, then the frame's saved colour
    TextReader reader;

    if (self->text[0] != 0) {
        fadedColor = self->colorWord;
        ((u8*)&fadedColor)[3] = (u8)((f32)((u8*)&fadedColor)[3] * self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 held = fadedColor.v;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        colorWord.v = held;
        layout.Color(&colorWord.v);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        FrameStyle* frame = self->frame;
        if (frame != 0) {
            colorWord = *(S32P*)&frame->color;
            ((u8*)&frame->color)[3] = (u8)((f32)((u8*)&frame->color)[3] * self->blend);
            StyleDrawerBuilder::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = colorWord;
        }
        PushFontScale(self->font, self->scale, self->scale);
        InitTextReader(&reader, &self->text[0], self->font);
        DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}

FrameStyle g_pointerCaptionStyle = {0};

// Sets up a caption (its init slot) with a 0.9 scaled copy of its font, a translucent grey colour
// and, once the frame font is loaded, its frame style.
void InitPointerTextCaption(PointerTextCaption* self)
{
    const FontVt* vt;

    SetupScreenElementText(self);
    vt = self->font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)self->font + vt->adj1), 0.9f, 0.9f);
    self->color = 0xDF7F7F7Fu;
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_pointerCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
}

// Sets the caption's text, keeping only its pointer (setText slot): at once while hidden; while
// on screen (modes 1 to 3) a different text waits and the caption slides out first, the text
// being applied when it is hidden (SetElementModeApplyingPendingText).
void SetElementTextAfterSlideOut(PointerTextCaption* self, const char* text)
{
    s32 mode = self->mode;
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        SetScreenElementText(self, text);
        return;
    }
    // nothing for a mode outside 0 to 3 (one test of the range compiles differently)
    if (mode < 0) {
        return;
    }
    if (mode > SCREEN_ELEMENT_MODE_SLIDING_OUT) {
        return;
    }
    if (CompareStrings(self->text, text) != 0) {
        self->pendingText = text;
        self->pending = 1;
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
    }
}

// Sets the caption's mode (setMode slot): when it becomes hidden with a text waiting, it takes
// the text and slides in again instead.
void SetElementModeApplyingPendingText(PointerTextCaption* self, s32 mode)
{
    if (self->pending != 0 && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        const char* pending = self->pendingText;
        self->pending = 0;
        SetScreenElementText(self, pending);
        mode = SCREEN_ELEMENT_MODE_SLIDING_IN;
    }
    SetScreenElementMode(self, mode);
}

// Whether the two elements are together or this one has a text waiting.
s32 AreElementsTogetherOrPending(PointerTextCaption* self, ScreenElement* other)
{
    s32 result = 0;
    if (AreScreenElementsTogether(self, other) != 0 || self->pending != 0) {
        result = 1;
    }
    return result;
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
    length = GetStringLength(self->text);
    if (length == 0) {
        return;
    }
    // The frame starts with the first character and stretches from the hidden x as the blend rises
    shownX = self->shownX;
    hiddenX = self->hiddenX;
    progress = ClampFloatSelect::Of(self->blend / (1.0f / (f32)length), 0.0f, 1.0f);
    rest = 1.0f - progress;
    if (self->frame != 0) {
        s32 grey = 0xFF808080;
        f32 width = shownX * self->blend + hiddenX * (1.0f - self->blend) + self->w;
        f32 height = self->h;
        layout.Pos(shownX * progress + hiddenX * rest, self->y);
        layout.Size(width, height);
        layout.Color(grey);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        Font* frameFont = self->frame->font;
        if (frameFont != 0) {
            // the class's this-adjustment from its vtable, not a field
            frameFont->vt->drawBox((Font*)((u8*)frameFont + frameFont->vt->adj9), self->frame, &layout, &g_gsPacketWriter);
        }
    }
    // Each character slides in a step after the one before it
    FontCalls::Begin(self->font, 0, &g_gsPacketWriter);
    for (i = 0; i < length; i++) {
        s32 ch = self->text[i];
        f32 advance;
        progress = ClampFloatSelect::Of(self->blend / ((f32)(i + 1) / (f32)length), 0.0f, 1.0f);
        rest = 1.0f - progress;
        FontCalls::Glyph(self->font, ch, self->color, &g_gsPacketWriter, progress * shownX + rest * hiddenX, self->shownY);
        advance = FontCalls::Advance(self->font, ch);
        shownX += advance;
        hiddenX += advance;
    }
    FontCalls::End(self->font, 0, &g_gsPacketWriter);
}

FrameStyle g_copiedCaptionStyle = {0};

// Sets up a caption (its init slot) with an unscaled copy of font 0 drawn at scale 0.8, a
// half-second slide-out and, once the frame font is loaded, its frame style.
void InitCopiedTextCaption(CopiedTextCaption* self)
{
    Font* baseFont;
    const FontVt* vt;

    SetupScreenElementText(self);
    baseFont = GetFontById(0);
    vt = baseFont->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)baseFont + vt->adj1), 1.0f, 1.0f);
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
void SetElementTextCopiedAfterSlideOut(CopiedTextCaption* self, const char* text)
{
    s32 mode = self->mode;
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        SetScreenElementText(self, text);
        return;
    }
    // nothing for a mode outside 0 to 3 (one test of the range compiles differently)
    if (mode < 0) {
        return;
    }
    if (mode > SCREEN_ELEMENT_MODE_SLIDING_OUT) {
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
void SetElementTextFromPackedEntry(ScreenElement* self, s32 levelId)
{
    if (levelId != -1) {
        SetElementTextFromEntry(self, levelId >> 8, (u8)levelId);
    } else {
        self->vt->setText(self, "<unknown>");
    }
}

// Sets the element's text to a level's name followed by the glyphs of its goals (FormatFlagGlyphs),
// for the level picker and the level's announcement.
void SetElementTextFromEntry(ScreenElement* self, s32 episode, s32 level)
{
    char glyphs[64];
    char text[64];
    s32 levelId = (episode << 8) | level;

    FormatFlagGlyphs(glyphs, &g_saveData->episodes[episode].levels[level], GetLevelFlags(levelId));
    if (GetStringLength(glyphs)) {
        // retail tests the length again for the separator
        FormatToString(text, "%s%s%s", GetLevelName(levelId), GetStringLength(glyphs) ? " " : "", glyphs);
    } else {
        CopyString(text, GetLevelName(levelId));
    }
    self->vt->setText(self, text);
}

// The names the level picker shows, by level (the first, empty, for none).
const char* g_episodeTitles[6] = { "", "Tide of Terror", "Sunset Snake Eyes", "Vicious Voodoo", "Fire in the Sky", "The Cold Heart of Hate" };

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

// Sets the element's mode. Hiding it with a copied text waiting (the slide-out of
// SetElementTextCopiedAfterSlideOut has ended) applies that text and slides it in again instead;
// hiding it for good ends the announcement.
void SetElementModeApplyingCopiedText(CopiedTextCaption* self, s32 mode)
{
    if (self->pending != 0 && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->pending = 0;
        SetScreenElementText(self, self->pendingText);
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

// The letterbox's bar at the bottom of the screen at full blend, and the GS's view of the screen:
// x from 1728, y from 1936 scaled to the 224 lines of a field, in sixteenths of a pixel.
#define LETTERBOX_HEIGHT 66.40001f
#define GS_FIELD_LEFT 1728.0f
#define GS_FIELD_TOP 1936.0f
#define GS_LINES_PER_UNIT 0.45454547f       // 224 lines / 492.8 units
#define GS_SUBPIXELS 16.0f
// The depth the screen's sprites and lines are drawn at, in front of everything.
#define GS_DEPTH_NEAREST 0x0FFFFFF0

// A point of the screen in the GS's coordinates (a constant point folds to its integer).
struct ScreenToGs {
    static s32 X(f32 x)
    {
        return (s32)((x + GS_FIELD_LEFT) * GS_SUBPIXELS);
    }

    static s32 Y(f32 y)
    {
        return (s32)((y * GS_LINES_PER_UNIT + GS_FIELD_TOP) * GS_SUBPIXELS);
    }
};

// The tests of the screen's flat sprites: depth written, always passing.
#define SCREEN_TEST_DEPTH_ONLY GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
// A flat translucent sprite: two A+D writes (the tests, the blend), its colour and two corners.
#define SCREEN_SPRITE_REGS GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2)

// Draws a message element: its text, faded by the element's blend, with a translucent black bar
// behind it at the bottom of the screen when it is not an announcement; hidden while the Binocucom's
// view is on screen.
void DrawMessageElement(CopiedTextCaption* self)
{
    S32P textColor;
    LayoutBuilder layout;
    S32P color;
    TextReader reader;
    f32 fade;
    f32 dropY;
    f32 width;
    f32 height;
    s32 colorBits;
    BinocucomScreen* binocucom;

    if (self->text[0] == 0) {
        return;
    }
    // Hidden under the Binocucom's view
    binocucom = &g_binocucomScreen;
    if (binocucom->mode != 0 && (u32)(binocucom->state - BINOCUCOM_STATE_LOOK) < 2) {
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
    // the element's colour with its alpha scaled by the fade
    textColor = self->colorWord;
    ((u8*)&textColor)[3] = (u8)(s32)((f32)((u8*)&textColor)[3] * fade);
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
        WarpPageList* mapScreen = &g_mapScreenList;
        PacketWriter* gs = &g_gsPacketWriter;
        f32 barFade = fade;
        f32 barTop;
        if (mapScreen->open != 0 && mapScreen->current != 0 && mapScreen->current->mode == 2) {
            barFade = 1.0f;
        }
        // black at a quarter alpha, byte by byte (one word store, alpha << 24, changes the code)
        ((u8*)&color)[0] = 0;
        ((u8*)&color)[1] = 0;
        ((u8*)&color)[2] = 0;
        ((u8*)&color)[3] = (u8)(s32)(barFade * 64.0f);
        barTop = dropY + SCREEN_HEIGHT - LETTERBOX_HEIGHT;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, SCREEN_SPRITE_REGS);
        AddGifRegisterWrite(gs, GS_TEST_1, SCREEN_TEST_DEPTH_ONLY);
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRgbaEntry(gs, (u32)color.v);
        AddGifXyzfEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(barTop), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    }
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(&reader, &self->text[0], self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// The font of the hint's pulsing glyph and of the cycling glyphs [inference: the button and icon
// glyphs].
#define FONT_ID_ICONS 1

// Sets up the hint glyph with its own copy of the counters' font and the text "B", initially off.
void InitHintGlyphElement(HintGlyphElement* self)
{
    Font* font;
    const FontVt* vt;

    SetupScreenElementText(self);
    font = GetFontById(FONT_ID_COUNTER);
    vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)font + vt->adj1), 1.0f, 1.0f);
    self->vt->setText(self, "B");
    self->flag = 0;
}

// Per-frame update of the hint glyph: shown while its flag is set, during play with no menu over
// it, and while Sly is not in a Circle move on a target; hidden otherwise.
void UpdateHintGlyphElement(HintGlyphElement* self)
{
    Player* player;
    ElementStack* stack;

    UpdateScreenElementSlide(self);
    if (self->flag != 0) {
        player = g_player;
        if (player == 0 || player->state != PLAYER_STATE_CONTEXT) {
            stack = &g_elementStack;
            if (stack->state == ELEMENT_STACK_PLAY && stack->count < 2) {
                self->vt->show(self);
                return;
            }
        }
    }
    self->vt->hide(self);
}

// Draws the element's text plus the glyph "L" of the icons' font centred on it (2 right, 14 down),
// its size pulsing between 0.5 and 0.6 with the elapsed time.
void DrawHintGlyphElement(HintGlyphElement* self)
{
    TextBoxLayout layout;
    Quad4 color;
    s32 grey = (s32)TEXT_COLOR_NO_TINT;
    DrawScreenElementText(self);
    f32 half = 0.5f;
    f32 pulse = Cosine(WrapAngle(g_elapsedTime * 8.0f)) * half + half;
    Font* font = GetFontById(FONT_ID_ICONS);
    f32 glyphScale = pulse * 0.1f + half;
    PushFontScale(font, glyphScale, glyphScale);
    f32 width = MeasureFontString(font, "L");
    f32 height = (f32)font->height * font->sy;
    layout.Pos(self->x + 2.0f + self->w * half - width * half, self->y + 14.0f + self->h * half - height * half);
    layout.Size(width, height);
    color.w[0] = grey;
    layout.Color(&color.w[0]);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    DrawFontString(font, "L", &layout, 0, &g_gsPacketWriter);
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
// sequences). Hiding the bars hides the announcement and the cycling glyph too.
void SetElementModeFollowingFade(LetterboxElement* self, s32 mode)
{
    CopiedTextCaption* caption;
    GameProgress* progress;

    if (self->mode != mode) {
        // While the screen fades out, it keeps its mode
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_OUT) {
            if (mode == SCREEN_ELEMENT_MODE_SLIDING_OUT || mode == SCREEN_ELEMENT_MODE_HIDDEN) {
                mode = self->mode;
            }
        }
        // While it fades in, the bars come up only for a new level, announcing the level's name
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_IN) {
            if ((u32)(mode - SCREEN_ELEMENT_MODE_SLIDING_IN) < 2) {     // sliding in or shown
                mode = SCREEN_ELEMENT_MODE_HIDDEN;
                if ((g_worldLoadFlags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0) {
                    mode = SCREEN_ELEMENT_MODE_SHOWN;
                    if (g_saveData->episodeIndex != 0 && g_activeStepSequence == 0) {
                        caption = &g_copiedTextCaption;
                        caption->pending = 0;
                        caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_HIDDEN);
                        progress = g_saveData;
                        SetElementTextFromEntry(caption, progress->episodeIndex, progress->levelIndex);
                        caption->announce = 1;
                        SetScreenElementHoldTime(caption, 0.0f);
                        caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_SHOWN);
                    }
                }
            }
        }
        // Going away takes the announcement and the cycling glyph with it
        if (self->mode != mode && mode == SCREEN_ELEMENT_MODE_HIDDEN) {
            CopiedTextCaption* announcement = &g_copiedTextCaption;
            if (announcement->announce != 0) {
                announcement->vt->setMode(announcement, SCREEN_ELEMENT_MODE_HIDDEN);
            }
            CyclingGlyphElement* cyclingGlyph = &g_cyclingGlyphElement;
            if (cyclingGlyph->flag != 0) {
                cyclingGlyph->vt->setMode(cyclingGlyph, SCREEN_ELEMENT_MODE_HIDDEN);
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
// The logo sprite's tests: alpha test failing every pixel but still writing its colour (the depth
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
    Font* font = self->font;
    // the class's this-adjustment from its vtable, not a field
    self->font = font->vt->clone((Font*)((u8*)font + font->vt->adj1), g_titleFontScaleX, g_titleFontScaleY);
    if (GetFontById(FONT_ID_COUNTER) != 0) {
        self->frame = &g_titleStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->icon = FindAnimRecord(TITLE_LOGO_ANIM_RECORD);
    if (self->icon != 0) {
        SetScreenElementSize(self, TITLE_LOGO_WIDTH, TITLE_LOGO_HEIGHT);
    } else {
        self->vt->setText(self, "Sly Cooper\nand the Thievius Raccoonus");
    }
}

// Draws the title element: the logo as one textured sprite over the element's rectangle when it
// has one, otherwise its text.
void DrawTitleElement(TitleElement* self)
{
    if (self->icon != 0) {
        TextureTable* textures = ((AnimRecord*)self->icon)->elems;
        ImageRecord* image = (ImageRecord*)*textures->p0c;
        u64 tex0 = GetTextureRegisterBits(textures, 0, 0);
        u8 rgba[4];
        BeginGifTag(&g_gsPacketWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_UV, 10,
                    GIF_REGS10(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_AD,
                               GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2));
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, TITLE_LOGO_TEST);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEX0_1, tex0);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEX1_1, GS_TEX1_LINEAR);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_CLAMP_1, GS_CLAMP_BOTH);
        // untinted, opaque (0x80 is the GS's 1.0); held in a byte array (the constant passed
        // straight, or a u32 local, load it at another point)
        *(u32*)rgba = 0x80808080;
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)rgba);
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
const char* g_promptTexts[3] = { "Press START button for New Game", "Press START button to Resume Game", "Press SELECT button for Menu" };
const char* g_noControllerText = "No Controller";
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
    const FontVt* vt;

    SetupScreenElementText(self);
    vt = self->font->vt;
    // the class's this-adjustment from its vtable, not a field
    self->font = vt->clone((Font*)((u8*)self->font + vt->adj1), g_promptFontScaleX, g_promptFontScaleY[0]);
    if (GetFontById(FONT_ID_COUNTER)) {
        self->frame = &g_promptStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    s32 offersResume = 0;
    self->offersResume = 0;
    // stored through an s32 pointer: a plain store of the comparison schedules it elsewhere
    // (tried also with a cast of the value)
    *(s32*)&self->controllerConnected = (g_padConnectionMode == PAD_CONNECTION_READY);
    if (g_resumePromptSource != 0) {
        if (g_resumePromptSource->offersResume != 0.0f) {
            offersResume = 1;
        }
    }
    self->offersResume = offersResume;
    RebuildPromptText(self);
}

// Rebuilds the prompt's text: in grey, "Press START" for a new game or to resume it over "Press
// SELECT button for Menu" when a controller is connected, otherwise "No Controller" in red; then
// sizes the element to the text.
void RebuildPromptText(PromptElement *self)
{
    ColoredText slot;
    f32 height;

    if (self->controllerConnected != 0) {
        slot.col.c[0] = 0x6F;
        slot.col.c[1] = 0x6F;
        slot.col.c[2] = 0x6F;
        slot.col.c[3] = 0xFF;
        self->rgba = slot.col;
        const char* startLine = g_promptTexts[self->offersResume ? PROMPT_TEXT_RESUME_GAME : PROMPT_TEXT_NEW_GAME];
        FormatToString(self->text, "%s\n%s", startLine, g_promptTexts[PROMPT_TEXT_MENU]);
    } else {
        slot.col.c[0] = 0x6F;
        slot.col.c[1] = 0x1F;
        slot.col.c[2] = 0x1F;
        slot.col.c[3] = 0xFF;
        self->rgba = slot.col;
        CopyString(self->text, g_noControllerText);
    }
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(&slot.reader, self->text, self->font);
    {
        f32 width = MeasureTextWidth(&slot.reader);
        height = MeasureTextHeight(&slot.reader, 0.0f);
        SetScreenElementSize(self, width, height);
    }
    PopFontScale(self->font);
}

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

// Per-frame update of the prompt: on the title screen it rebuilds its text when a controller has
// been connected or disconnected or the resume offer has changed, then updates the slide.
void UpdatePromptElement(PromptElement* self)
{
    if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        s32 offersResume = 0;
        s32 controllerConnected = g_padConnectionMode == PAD_CONNECTION_READY;
        if (g_resumePromptSource != 0 && g_resumePromptSource->offersResume != 0.0f) {
            offersResume = 1;
        }
        if ((controllerConnected == 0) != (self->controllerConnected == 0) || (offersResume == 0) != (self->offersResume == 0)) {
            self->controllerConnected = controllerConnected;
            self->offersResume = offersResume;
            RebuildPromptText(self);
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
    TextReader reader;

    f32 pulse = Sine(g_elapsedTime * 3.0f);
    pulsingColor = self->colorWord;
    ((u8*)&pulsingColor)[3] = (u8)(s32)((pulse * 0.5f + 0.5f) * 255.0f);
    f32 shown = g_elementBlendLimit <? self->blend;
    f32 hidden = 1.0f - shown;
    f32 width = self->w;
    f32 height = self->h;
    s32 colorBits = pulsingColor.v;
    layout.Pos(hidden * self->hiddenX + shown * self->shownX, hidden * self->hiddenY + shown * self->shownY);
    layout.Size(width, height);
    color.v = colorBits;
    layout.Color(&color.v);
    layout.SetHorizontalAlign(TEXT_ALIGN_END);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    if (self->frame != 0) {
        StyleDrawerBuilder::Draw(self->frame, &layout, &g_gsPacketWriter);
    }
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(&reader, &self->text[0], self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// A line's tests, in two parts the flag picks separately: with the depth test the alpha test is on
// (failing every pixel, which keeps only the colour: the depth is left as it was) and the depth
// method is nearer only; without it the alpha test is off and the depth always passes.
#define LINE_TEST_FLAGS GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, 0)
#define GS_TEST_ATE 1
#define GS_TEST_ZTST(method) ((method) << 17)

// Draws one line between two points in GS coordinates (x, y, z of each end) in the RGBA colour
// given (its alpha 0 to 255, halved to the GS's 0 to 128), blended when it is not opaque; with
// depthTest, only where it is nearer than what is drawn.
void DrawLineSegment(s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, void* color, s32 depthTest)
{
    u8* rgba = (u8*)color;
    BeginGifTag(&g_gsPacketWriter, rgba[3] < 0xFF ? GS_PRIM_LINE | GS_PRIM_BLEND : GS_PRIM_LINE, 4,
                GIF_REGS4(GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));

    // (one choice of the whole value changes the code)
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

// Draws a Mz. Ruby glyph popping up: since it appeared its size follows a parabola from 0 up to
// g_letterGlyphScale (1.3), then down to 1 g_letterPopDuration later, where it stays; times the
// element's scale. Nothing is drawn at size 0.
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

f32 g_cyclingGlyphElementScale = 0.7f;

// Sets up the completion percent's element: the icons' font at 0.7, slides of 0.25 s with no hold,
// and the current cycling glyph as its text, whose visible flag (its first byte) is then cleared.
void InitCyclingGlyphElement(CyclingGlyphElement* self)
{
    f32 slideTime = 0.25f;
    char glyphText[2];
    s32 glyph;

    SetupScreenElementText(self);
    SetScreenElementSlideInTime(self, slideTime);
    SetScreenElementSlideOutTime(self, slideTime);
    SetScreenElementHoldTime(self, 0.0f);
    Font* font = GetFontById(FONT_ID_ICONS);
    f32 scale = g_cyclingGlyphElementScale;
    self->font = font;
    SetScreenElementScale(self, scale);
    glyph = GetCyclingGlyph();
    glyphText[1] = 0;
    glyphText[0] = glyph;
    self->vt->setText(self, glyphText);
    self->text[0] = 0;
}

// Sets the element's mode; hiding it also clears its flag (shown with the letterbox).
void SetElementModeClearingFlag(CyclingGlyphElement* self, s32 mode)
{
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        self->flag = 0;
    }
    SetScreenElementMode(self, mode);
}

// Draws the completion percent with the cycling glyph in front, dropped with the letterbox's bar
// while its flag is set. Shown with the letterbox it keeps the flag for 2 s; shown on its own it
// hides itself a second after it appeared once the background job (the save) has ended.
void DrawCyclingGlyphElement(CyclingGlyphElement* self)
{
    TextBoxLayout layout;
    s32 color[4];
    char text[0x20];
    TextReader reader;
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
            self->flag = age < 2.0f;
        }
    }
    if (self->flag != 0) {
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
    // the glyph, then the percent in font 1, pale gold, at 0.7 (the format and the text held in
    // locals: passing the literal and the buffer straight changes the order of the .rodata)
    format = "%c&1^07~b2a83d%d%%&.";
    textStart = text;
    glyph = GetCyclingGlyph();
    FormatToString(textStart, format, glyph, ComputeCompletionPercent(g_saveData));
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(&reader, textStart, self->font);
    DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}

GlyphCycleTable g_cyclingGlyphSet = { (s8*)"ab", 0 };

// The glyph of the cycling set ("ab") to show now: the next one every 0.2 s of elapsed time.
GlyphChar GetCyclingGlyph(void)
{
    s32 step = (s32)(g_elapsedTime * 5.0f);
    u32 glyphCount = GetStringLength((const char*)g_cyclingGlyphSet.p);
    return g_cyclingGlyphSet.p[(u32)step % glyphCount];
}

// The static initialiser GCC writes for this file's text styles (three empty array
// constructions, then the five styles), written as a function with the loops and stores it
// compiles to, as its _GLOBAL_$I$ below is, until the styles are built by constructors here; then
// the 16 bytes the linker left of two layout setters.
void ConstructScreenTextStyles(s32 initialize, s32 priority)
{
    if (priority == 0xFFFF && initialize) {
        s32 i;
        // the three arrays' element constructions, empty
        for (i = 0x38; i != -1; i--) {
        }
        for (i = 0x38; i != -1; i--) {
        }
        for (i = 3; i != -1; i--) {
        }
        // Each style: zeroed, its glyph, padding, scale 0.3 and the frame colour (blue 0x4B,
        // green 0x7D, opaque), written out five times: an inline helper or a macro taking the
        // style, glyph and padding takes another saved register and does not match.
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
