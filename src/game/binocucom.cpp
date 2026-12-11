// SPDX-License-Identifier: CC0-1.0
// The Binocucom's screen element, g_binocucomScreen (BinocucomScreen, include/screen_element.h):
// the view Sly raises with L1/R1 (the darkened bands around two fused eyepieces along notched
// edges, the rim, the reticle, the compass, the zoom gauge, the vault rewards' markers and
// labels), the text box the step sequences' conversations type their messages into, and the
// turret sight's reticle. At its end, the text layout's setters (text_box_layout.h).
// The file runs from 0x130F48 to 0x137290 (its .rodata from 0x249CA0, its .data from 0x261090).
// Evidence: its static initializer's _GLOBAL_$I$ (ConstructBinocucomStaticsAtStartup, in retail's
// constructor list) ends it, and its .rodata starts a file on 16 at 0x249CA0 (the compass's first
// string, aligned to 8, would follow curve_segment.cpp's FLT_MAX at 0x249C98 in one file). By the
// data its start in the code could be any function start from 0x130F48 (after
// FindEarliestTimeWithinCurveLimits, the FLT_MAX's reader) to 0x131198
// (SetupBinocucomScreen, the first reader of its .data); it is at InitNotchedEdge, whose notched
// edges only the Binocucom draws. All of it is the Binocucom screen, and no signal shows a cut.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "asm_func.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/object_gatherer.h"
#include "functions/placed_object.h"
#include "functions/target_vector.h"
#include "functions/step_sequence.h"
#include "functions/packet_writer.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/text_format.h"

#include "list_iter.h"
#pragma implementation "text_box_layout.h"
#include "text_box_layout.h"
#include "text_reader.h"
#include "font_frame.h"
#include "screen_element.h"
#include "step_sequence.h"
#include "packet_writer.h"
#include "gs_registers.h"
#include "font.h"
#include "shapes.h"
#include "pad_record.h"
#include "game_progress.h"
#include "world.h"
#include "vu0.h"
#include "effect.h"
#include "camera.h"
#include "point_object.h"
#include "value_range.h"
#include "clamp_helper.h"
#include "globals.h"
#include "functions/effect.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "math_constants.h"
#include "screen_to_gs.h"
#ifdef VERSION_EU
#include "debug_assert.h"
#include "pal_screen_element.h"

// The functions PAL's code below calls that only PAL has: its text functions (font.cpp's and
// text_format.cpp's PAL definitions, declared here until those files declare them in their
// headers), and the layout's vertical placement, defined at the end of this file. A reader or a
// layout is typed as each caller passes it.
f32 SumTextWidth(PalTextReader* reader);
void BreakTextIntoLines(PalTextReader* reader, PalTextLines* lines, f32 w);
void BreakTextIntoLines(void* buf, void* list, f32 lim);
void DrawWrappedAlignedText(PalTextReader* reader, TextBoxLayout* layout, s32 zero, PacketWriter* gs);
void DrawWrappedAlignedText(void* reader, TextBoxLayout* layout, TextBoxLayout* frame, PacketWriter* gs);
s32 GetTextReaderLength(void* reader);
s32 GetWideStringLength(const char* s);
s32 CopyWideString(void* dst, const char* src);
void AppendStringToWide(u16* dst, const u8* src);
void SetTextLayoutVerticalPlacement(TextBoxLayout* layout, s32 value);
#endif

// A parabola across the screen: At(u) = constant + u * (linear + u * quadratic), u running from 0
// at the left edge to 1 at the right.
struct Parabola {
    f32 constant;
    f32 linear;
    f32 quadratic;
    f32 unused;

    f32 At(f32 u) const { return constant + u * (linear + u * quadratic); }
} __attribute__((aligned(16)));

// An edge of the Binocucom's view (or of the reticle's brackets), sampled at `steps` steps across
// the screen: a parabola with a straight V-shaped notch at its middle, where the two eyepieces
// meet (InitNotchedEdge, EvaluateNotchedEdge). The values are screen y (down is positive).
//
// The top edge, for example: the parabola 80 - 288u + 288u^2 (y 80 at the sides, 8 at the middle)
// at 24 steps, with a notch 0.171875 of the screen wide and 40 deep. 0.171875 of 24 steps is 4.125,
// so the notch spans 2 whole steps on each side of the middle step 12, steps 10 to 14. At its ends
// the parabola gives y 10 (u = 10/24); its tip, at step 12, is the parabola's 8 plus 40, y 48. So
// the edge runs 80, ... (the parabola) ..., 10 at step 10, 29 at step 11, 48 at step 12, 29, 10
// at step 14, then the parabola again up to 80: a dip where the eyepieces' circles meet.
struct NotchedEdge {
    Parabola parabola;
    f32 steps;              // the number of steps across the screen
    f32 notchHalfWidth;     // the steps from the notch's ends to its tip
    s32 notchStart;         // the step of the notch's first end
    s32 notchMiddle;        // the step of its tip, steps / 2
    s32 notchEnd;           // the step of its other end
    f32 notchEndValue;      // the parabola's value at the notch's ends
    f32 notchTipValue;      // the value at its tip: the parabola's at the middle plus the notch's depth
};

// The copied caption's announce flag (CopiedTextCaption::announce), an unaligned word.
#ifdef VERSION_EU
struct __attribute__((packed)) CaptionAnnounceTail { u8 pad0[0x974]; s32 announce; };
#else
struct __attribute__((packed)) CaptionAnnounceTail { u8 pad0[0x464]; s32 announce; };
#endif

// The vault-reward bit of the current episode's blueprints (GetEpisodeBlueprintsReward).
struct EpisodeRewardMask { s32 mask; };

// A RampProfile's first three words, its two speeds read as one doubleword.
struct AimRamp { u64 speeds __attribute__((packed)); u32 rampTime; };
struct __attribute__((aligned(16))) AimVector { f32 x, y, z, w; };

// A clue bottle or breakable as the marker callbacks read it: its position at 0x140.
struct MarkerTarget { char pad[0x140]; Vec4 position; };

// An object a marker may be kept for: the object, its distance from the camera less its radius,
// and its position.
struct MarkerCandidate {
    void* target;           // 0x00
    f32 distance;           // 0x04
    f32 radius;             // 0x08
    u8 pad0C[4];
    Vec4 position;          // 0x10
};

struct AnimationPlayerGroup { u8 pad0[0x6C]; ObjectList players; };

typedef s32 (*SortCompareFn)(void* a, void* b);

extern const AimRamp g_binocucomAimActiveRamp;
extern const AimRamp g_binocucomAimIdleRamp;

extern "C" f32 Cosine(f32 x);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn cmp);

// This file's functions, called before their definitions.
void SetBinocucomState(BinocucomScreen* self, s32 state);
void SetBinocucomSubject(BinocucomScreen* self, BaseObject* subject);
void GetBinocucomReticleCenter(BinocucomScreen* self, f32* x, f32* y);

// A color as the GS takes it, one byte a channel.
struct BinocucomColor
{
    u8 r;
    u8 g;
    u8 b;
    u8 a;
    BinocucomColor() {}
    BinocucomColor(const BinocucomColor& other) { *this = other; }
    BinocucomColor(u8 r_, u8 g_, u8 b_, u8 a_) : r(r_), g(g_), b(b_), a(a_) {}

    // The four channels as one word, as the GS takes it.
    u32 Word() const { return *(const u32*)this; }

    // One channel from `from` (t = 0) to `to` (t = 1), the span widened by 0.999 so that the
    // truncation still reaches the far end.
    static s32 BlendChannel(s32 from, s32 to, f32 t)
    {
        if (from == to) {
            return to;
        }
        if (from < to) {
            return from + (s32)(t * ((f32)to + 0.999f - (f32)from));
        }
        return to + (s32)((1.0f - t) * ((f32)from + 0.999f - (f32)to));
    }

    // A blend of two colors, channel by channel.
    static BinocucomColor Blend(BinocucomColor from, BinocucomColor to, f32 t)
    {
        BinocucomColor blended;
        blended.r = BlendChannel(from.r, to.r, t);
        blended.g = BlendChannel(from.g, to.g, t);
        blended.b = BlendChannel(from.b, to.b, t);
        blended.a = BlendChannel(from.a, to.a, t);
        return blended;
    }
};

// A cosine wave along the screen: its value at x, for a wave `wavelength` long shifted by `phase`
// (radians). The reticle's colors run along it.
struct ColorWave {
    static f32 At(f32 x, f32 wavelength, f32 phase)
    {
        return Cosine(phase + (x / wavelength) * 2.0f * PI);
    }
};

// The light blue the compass's faced point and the stick labels are drawn in.
#define BINOCUCOM_LIGHT_BLUE BinocucomColor(0x32, 0x84, 0xB0, 0x80)

// The depth the lens mask is drawn at, in front of everything.
enum { GS_DEPTH_NEAREST = 0x0FFFFFF0 };

// The GS state most of the binocucom's drawing sets: color only, never depth (the alpha test
// always fails and a failing pixel still writes the frame), and the drawing rectangle over the
// whole field.
#define BINOCUCOM_TEST_COLOR_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define BINOCUCOM_SCISSOR_FULL_SCREEN GS_SCISSOR(0, 639, 0, GS_FIELD_HEIGHT - 1)
// The bottom edge of the lens view at the screen's sides, 212 above the screen's bottom (y 280.8
// in US): where the bottom band and the rim along it end.
#define LENS_BOTTOM_Y (SCREEN_HEIGHT - 212.0f)
// The reticle's window: the field's lines from y 8 down to 120 above the screen's bottom.
#ifdef VERSION_EU
#define BINOCUCOM_SCISSOR_RETICLE GS_SCISSOR(0, 639, 4, 190)
#else
#define BINOCUCOM_SCISSOR_RETICLE GS_SCISSOR(0, 639, 3, 169)
#endif
// The compass's ticks and labels draw only inside its window: color only (the destination's
// alpha kept), where the destination alpha's top bit is set (DrawBinocucomCompass marks it).
#define BINOCUCOM_TEST_COMPASS_WINDOW GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 1, 1, 1, GS_ZTEST_ALWAYS)

// Stores x, clamped to lo to hi, as the screen's target zoom.
struct TargetZoomStore {
    static void Set(BinocucomScreen* self, f32 x, f32 lo, f32 hi) {
        if (x < lo) x = lo;
        else if (hi < x) x = hi;
        self->targetZoom = x;
    }
};

// The next animation player of a list walk.
struct ListWalkNextPlayer {
    static AnimationPlayer* Of(ListFrame* it)
    {
        AnimationPlayer* obj = *(AnimationPlayer**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// a, or b once a reaches b - 1.
struct ClampBelow { static s32 Of(s32 a, s32 b) { if (b - 1 < a) return b; return a; } };

// The file's .data, from 0x261090. The colors and the two frame styles are
// built by the static initializer (ConstructBinocucomStatics); their bytes are zero until then.
s32 g_binocucomStickLabelOffset[4] = { 75, 0, 0, 0 };
Parabola g_binocucomTopEdgeParabola = { 80.0f, -288.0f, 288.0f, 0.0f };          // y 80 at the sides, 8 at the middle
Parabola g_binocucomBottomEdgeParabola = { LENS_BOTTOM_Y, 376.0f, -376.0f, 0.0f };  // y 280.8 at the sides, 374.8 at the middle (US)
Parabola g_binocucomReticleParabola = { -8.0f, -40.0f, 40.0f, 0.0f };             // 8 above the center at the ends, 18 at the middle
BinocucomColor g_binocucomMaskColor(0x00, 0x00, 0x00, 0x80);
BinocucomColor g_binocucomBlue(0x00, 0x52, 0x7E, 0x80);
BinocucomColor g_binocucomDarkBlue(0x19, 0x1E, 0x6E, 0x80);
BinocucomColor g_binocucomReticleOrange(0x7E, 0x28, 0x0A, 0x80);
BinocucomColor g_binocucomReticleDarkRed(0x50, 0x28, 0x28, 0x80);
BinocucomColor g_binocucomReticleYellow(0xF0, 0xF0, 0x00, 0x80);
BinocucomColor g_binocucomReticleDarkYellow(0x28, 0x28, 0x00, 0x80);
BinocucomColor g_binocucomReticleWhite(0xFF, 0xFF, 0xFF, 0x80);
BinocucomColor g_binocucomReticleLightGray(0xE6, 0xE6, 0xE6, 0x80);
BinocucomColor D_00261118(0x2F, 0x72, 0x3E, 0x80);
s32 g_binocucomMarkerRewardMasks[2] = { -268435456, -268435456 };
// The eight compass points, read by SetupBinocucomScreen and DrawBinocucomCompass.
#ifdef VERSION_EU
// PAL: the eight entries are string ids (0x47 to 0x4E), where US has pointers to the strings.
const char* g_binocucomCompassPoints[8] = { (const char*)0x47, (const char*)0x48, (const char*)0x49, (const char*)0x4A, (const char*)0x4B, (const char*)0x4C, (const char*)0x4D, (const char*)0x4E };
#else
const char* g_binocucomCompassPoints[8] = { "N", "NW", "W", "SW", "S", "SE", "E", "NE" };
#endif
BuiltFrameStyle g_binocucomTextFrameStyle(FRAME_LINE_SINGLE, 2, 0.3f);
BuiltFrameStyle g_binocucomPointLabelStyle(FRAME_LINE_SINGLE, 32, 16, 0.3f);
f32 g_pointLabelNearestScale = 1.0f;
f32 g_pointLabelOtherScale = 0.5f;
f32 g_pointLabelFocusPoint[4] = { 0.0f, 0.300000012f, 0.0f, 0.0f };
f32 g_pointLabelAlphaParabola[4] = { 1.5f, -1.5f, 0.0f, 0.0f };
f32 g_pointLabelAlphaRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_pointLabelOtherAlpha = 0.5f;
f32 g_pointLabelScaleRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_pointLabelWidth = 250.0f;
f32 g_pointLabelOffsetX = 40.0f;
f32 g_pointLabelOffsetY = -20.0f;
f32 g_pointLabelLeaderOffsetX = -15.0f;
f32 g_pointLabelLeaderOffsetY = 1.0f;
f32 g_binocucomArrowCornersX[4][4] = {
    { -5.0f, -15.0f, -35.0f, -15.0f },
    { 5.0f, 15.0f, 35.0f, 15.0f },
    { 0.0f, 10.0f, 0.0f, -10.0f },
    { 0.0f, -10.0f, 0.0f, 10.0f },
};
f32 g_binocucomArrowCornersY[4][4] = {
    { 0.0f, -11.0f, 0.0f, 11.0f },
    { 0.0f, 11.0f, 0.0f, -11.0f },
    { -4.4f, -15.4f, -35.2f, -15.4f },
    { 4.4f, 15.4f, 35.2f, 15.4f },
};
f32 g_binocucomArrowPulseRate[2] = { 8.0f, 0.0f };
f32 g_binocucomArrowGlowRamp[3] = { 8.0f, 0.0f, 0.150000006f };
f32 g_binocucomMarkerInterval = 0.25f;
NotchedEdge g_binocucomTopEdge;
NotchedEdge g_binocucomBottomEdge;
NotchedEdge g_binocucomReticleEdge;
f32 g_binocucomCompassLabelWidth;

// Sets up a notched edge of `steps` steps across the screen from a parabola (see NotchedEdge for
// a worked example): the notch is notchWidth of the screen wide, which in whole steps gives
// halfWidth steps on each side of the middle step steps / 2, and its tip lies notchDepth below the
// parabola's middle value (above it when negative).
void InitNotchedEdge(NotchedEdge* edge, const Parabola* parabola, f32 notchWidth, f32 notchDepth, s32 steps)
{
    f32 stepCount = (f32)steps;
    // The width of one step, as a fraction of the screen.
    f32 stepWidth = 1.0f / stepCount;
    s32 middle = steps / 2;
    s32 halfWidth;
    s32 start;

    edge->parabola = *parabola;
    edge->steps = stepCount;
    edge->notchMiddle = middle;
    halfWidth = (s32)(notchWidth / stepWidth) >> 1;
    edge->notchEnd = middle + halfWidth;
    edge->notchHalfWidth = (f32)halfWidth;
    start = middle - halfWidth;
    edge->notchStart = start;
    // The notch's ends sit on the parabola; its tip is the parabola's middle value moved by the
    // depth.
    edge->notchEndValue = parabola->At((f32)start / stepCount);
    edge->notchTipValue = parabola->At(0.5f) + notchDepth;
}

// The edge's value at a step: the parabola's outside the notch; inside it, a straight line from
// the notch's end value at notchStart to its tip value at notchMiddle, and back up to the end
// value at notchEnd.
f32 EvaluateNotchedEdge(const NotchedEdge* edge, s32 step)
{
    if (step < edge->notchStart || edge->notchEnd < step) {
        return edge->parabola.At((f32)step / edge->steps);
    }
    if (step == edge->notchStart || step == edge->notchEnd) {
        return edge->notchEndValue;
    }
    if (step < edge->notchMiddle) {
        // Going down the notch's first side: t runs 0 at its end to 1 at its tip.
        f32 t = (f32)(step - edge->notchStart) / edge->notchHalfWidth;
        return (1.0f - t) * edge->notchEndValue + t * edge->notchTipValue;
    }
    if (edge->notchMiddle < step) {
        // Coming back up its other side: t runs 0 at the tip to 1 at its end.
        f32 t = (f32)(step - edge->notchMiddle) / edge->notchHalfWidth;
        return (1.0f - t) * edge->notchTipValue + t * edge->notchEndValue;
    }
    return edge->notchTipValue;
}

// Slot 0 (init) of the Binocucom screen: the whole screen as its size, typing at 15 characters a
// second in opaque white, then the screen element init.
void InitBinocucomScreen(BinocucomScreen* self, s32 index)
{
    self->w = SCREEN_WIDTH;
    self->h = SCREEN_HEIGHT;
    self->charsPerSecond = 15.0f;
    self->textColor = 0x80FFFFFF;
    InitScreenElement(self, index);
}

// Empties the Binocucom screen: clears its text (slot 8), subject, target zoom and aim, and sets
// the compass scroll to 0.4.
void ClearBinocucomScreen(BinocucomScreen* self)
{
    self->vt->setText(self, 0);
    SetBinocucomSubject(self, 0);
    self->targetZoom = 0;
    self->aimX = 0;
    self->aimY = 0;
    self->compassScroll = 0.4f;
}

// Slot 1 (setUp) of the Binocucom screen: its two fonts, the widest compass point, state 0, and
// the GS packet of the lens mask, the darkened bands above and below the eyepieces.
void SetupBinocucomScreen(BinocucomScreen* self)
{
    // The compass's smaller clone of the font, drawn only inside the compass's window, the text's
    // clone, and the frame style when its font is loaded.
    SetupScreenElementText(self);
    ClearBinocucomScreen(self);
    f32 heightScale = 0.8f;
    Font* compassFont = self->font->Clone(0.7f, heightScale);
    self->compassFont = compassFont;
    compassFont->useTestWord = 1;
    compassFont->testWord = BINOCUCOM_TEST_COMPASS_WINDOW;
    self->font = self->font->Clone(0.75f, heightScale);
    if (IsFontLoaded(2) != 0) {
        self->frame = &g_binocucomTextFrameStyle;
        self->frame->font = GetFontById(2);
    }
    // The widest compass point sets the compass's label width.
#ifdef VERSION_EU
    // PAL's points are text ids, each measured through a text reader.
    g_binocucomCompassLabelWidth = 0.0f;
    for (u32 i = 0; i < 8; i++) {
        PalTextReader reader(((s32*)g_binocucomCompassPoints)[i], self->compassFont, 0);
        g_binocucomCompassLabelWidth = SumTextWidth(&reader) >? g_binocucomCompassLabelWidth;
    }
#else
    g_binocucomCompassLabelWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[0]);
    for (u32 i = 1; i < 8; i++) {
        g_binocucomCompassLabelWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[i]) >? g_binocucomCompassLabelWidth;
    }
#endif
    self->state = -1;
    self->sequence = 0;
    SetBinocucomState(self, BINOCUCOM_STATE_OFF);

    // The lens mask, built once in back memory and kept as a copy: the mask color at alpha 0x60,
    // drawn in front of everything, one band from the top of the screen down to the top notched
    // edge and one from the bottom up to the bottom notched edge. The notched edges (and the
    // reticle's) are set up here too: a notch 0.171875 of the screen wide, 40 down from the top
    // edge and 60 up from the bottom one.
    PushBackMemoryMark();
    f32 stepWidth = 1.0f / 24.0f;
    PacketWriter gs;
    InitGifPacket(&gs);
    UsePacketBufferMemory(&gs, 0x800, AllocateBackMemory(0x8000));
    BeginGifTag(&gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(&gs, GS_TEST_1, GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(&gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    BinocucomColor maskColor = g_binocucomMaskColor;
    maskColor.a = 0x60;
    AddGifRgbaEntry(&gs, maskColor.Word());
    BeginGifTag(&gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 1, GIF_REG_XYZF2);
    InitNotchedEdge(&g_binocucomTopEdge, &g_binocucomTopEdgeParabola, 0.171875f, 40.0f, 24);
    InitNotchedEdge(&g_binocucomBottomEdge, &g_binocucomBottomEdgeParabola, 0.171875f, -60.0f, 24);
    InitNotchedEdge(&g_binocucomReticleEdge, &g_binocucomReticleParabola, 0.2857143f, 8.0f, 24);
    s32 i;
    f32 u;
    // The top band: from the screen's top down to the top edge, a pair of vertices at each of the
    // edge's 25 steps (the edge's ends lie on its parabola's constant, y 80).
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(80.0f), GS_DEPTH_NEAREST, 0);
    for (u = stepWidth, i = 1; i < 24; i++) {
        f32 x = u * SCREEN_WIDTH;
        f32 y = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        u += stepWidth;
        s32 gsX = ScreenToGs::X(x);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(y), GS_DEPTH_NEAREST, 0);
    }
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(80.0f), GS_DEPTH_NEAREST, 0);
    // The bottom band: from the screen's bottom up to the bottom edge (its ends at y 280.8).
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y), GS_DEPTH_NEAREST, 0);
    u = stepWidth;
    for (i = 1; i < 24; i++) {
        f32 x = u * SCREEN_WIDTH;
        f32 y = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        u += stepWidth;
        s32 gsX = ScreenToGs::X(x);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(y), GS_DEPTH_NEAREST, 0);
    }
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y), GS_DEPTH_NEAREST, 0);
    DetachPacketBufferCopy(&gs, &self->lensMaskQwc, 0, &self->lensMaskPacket, 0x15);
    PopBackMemoryMark();
}

// Draws the Binocucom's compass at the top of the screen, in a window shaped as a triangle
// pointing down (x 273 to 367, y 8 to 42.2): a row of eleven tick marks scrolled by compassScroll,
// and the names of the three compass points nearest the camera's heading (eight points, 45
// degrees apart) side by side, sliding with it, the middle one brightening as it comes to the
// center.
#ifdef VERSION_EU
// PAL: the object's small font and tick scroll sit 0x28C later (0x59C, 0x5A0); each compass point
// is a text id, read into a text reader (0xC0 bytes, func_eu_0015DD18) that is measured
// (SumTextWidth) and drawn (func_eu_0015E7E0); the layout has a fourth word to clear
// (func_eu_001374E0) and the screen is PAL's 468.6 units (256 lines a field) high.

// The full-screen layout the compass points are drawn in: the screen's size, a color written into
// a four-word buffer and passed by the buffer's address, and the other words cleared.
struct CompassStripLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static void Reset(TextBoxLayout* l, s32 color)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, SCREEN_HEIGHT);
        col.w[0] = color;
        l->Color(Words(col));
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

// As US's (DrawBinocucomCompass), on PAL's screen: the window at y 8 to 42.2 is lines 4 to 22.
void DrawBinocucomCompass(BinocucomScreen* self, PacketWriter* gs)
{
    s32 i;
    f32 windowLeft = 273.0f;
    f32 tickBottom = 42.181820f;
    f32 tickTop = 8.0f;
    f32 windowWidth = 94.0f;
    f32 tickSpacing = 0.1f;     // of the window's width
    f32 tickWidth = 7.52000046f;

    // The window: the compass's strip, its destination alpha cleared, then set inside a triangle
    // pointing down; what follows is drawn only there.
    BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 6, GIF_REGS6(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_DEST, GS_BLEND_DEST));
    AddGifRegisterWrite(gs, GS_SCISSOR_1, GS_SCISSOR(273, 366, 4, 22));
    AddGifRgbaEntry(gs, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(273.0f), ScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(367.0f), ScreenToGs::Y(42.181820f), 0, 0);
    BeginGifTag(gs, GS_PRIM_TRIANGLE | GS_PRIM_BLEND, 4, GIF_REGS4(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRgbaEntry(gs, 0x80000000);
    AddGifXyzfEntry(gs, ScreenToGs::X(273.0f), ScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(367.0f), ScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_CENTER_X), ScreenToGs::Y(42.181820f), 0, 0);

    // Eleven tick marks in the dark blue, scrolled left by compassScroll spacings.
    BeginGifTag(gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COMPASS_WINDOW);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, *(u32*)&g_binocucomDarkBlue);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 1, GIF_REG_XYZF2);
    for (i = 0; i < 11; i++) {
        f32 x = windowLeft + ((f32)i - self->compassScroll) * tickSpacing * windowWidth;
        s32 tickLeft = ScreenToGs::X(x);
        x += tickWidth;
        AddGifXyzfNoDrawEntry(gs, tickLeft, ScreenToGs::Y(tickTop), 0, 0);
        s32 tickRight = ScreenToGs::X(x);
        AddGifXyzfNoDrawEntry(gs, tickRight, ScreenToGs::Y(tickTop), 0, 0);
        s32 bottomY = ScreenToGs::Y(tickBottom);
        AddGifXyzfEntry(gs, tickLeft, bottomY, 0, 0);
        AddGifXyzfEntry(gs, tickRight, bottomY, 0, 0);
    }

    // The faced compass point and its neighbors, each centered in its slot, sliding with the
    // heading (US's comment).
    s32 gray = 0xFF808080;
    f32 leftShare = 0.5f;
    f32 labelTop = 6.0f;
    f32 heading = WrapModulo(g_camera->targetController.yaw + PI / 8.0f, 2.0f * PI);
    f32 slotWidth = g_binocucomCompassLabelWidth + 4.0f;
    s32 faced = (s32)(heading / (PI / 4.0f));
    s32 previous = (faced + 7) & 7;
    s32 next = (faced + 1) & 7;
    f32 acrossSector = WrapModulo(heading, PI / 4.0f) / (PI / 4.0f);
    PalTextReader facedText(((s32*)g_binocucomCompassPoints)[faced], self->compassFont, 0);
    PalTextReader previousText(((s32*)g_binocucomCompassPoints)[previous], self->compassFont, 0);
    PalTextReader nextText(((s32*)g_binocucomCompassPoints)[next], self->compassFont, 0);
    PalTextBoxLayout layout;
    f32 facedWidth = SumTextWidth(&facedText);
    f32 slide = acrossSector * slotWidth;
    f32 previousWidth = SumTextWidth(&previousText);
    f32 nextWidth = SumTextWidth(&nextText);
    f32 previousMargin = (slotWidth - previousWidth) * leftShare;
    f32 facedMargin = (slotWidth - facedWidth) * leftShare;
    f32 nextMargin = (slotWidth - nextWidth) * leftShare;
    f32 facedX = SCREEN_CENTER_X - (slide - facedMargin);
    f32 previousX = (SCREEN_CENTER_X - slotWidth) - (slide - previousMargin);
    f32 nextX = (slotWidth + SCREEN_CENTER_X) - (slide - nextMargin);

    CompassStripLayout::Reset(&layout, gray);

    // The neighbors in blue.
    layout.h = (f32)self->compassFont->height * self->compassFont->sy;
    layout.w = g_binocucomCompassLabelWidth;
    *(BinocucomColor*)&layout.color = BinocucomColor(g_binocucomBlue);
    layout.x = previousX;
    layout.y = labelTop;
    DrawWrappedAlignedText(&previousText, &layout, 0, gs);
    layout.x = nextX;
    layout.y = labelTop;
    DrawWrappedAlignedText(&nextText, &layout, 0, gs);

    // The faced point from blue toward light blue along 4f - 4f^2 (written out, as US's).
    {
        Parabola brightness = { 0.0f, 4.0f, -4.0f };
        f32 t = brightness.constant + acrossSector * (brightness.linear + acrossSector * brightness.quadratic);
        *(BinocucomColor*)&layout.color = BinocucomColor::Blend(g_binocucomBlue, BINOCUCOM_LIGHT_BLUE, t);
    }
    layout.x = facedX;
    layout.y = labelTop;
    DrawWrappedAlignedText(&facedText, &layout, 0, gs);

    // The drawing rectangle back over PAL's whole field.
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_FULL_SCREEN);
}
#else
void DrawBinocucomCompass(BinocucomScreen* self, PacketWriter* gs)
{
    TextBoxLayout layout;
    s32 i;
    f32 windowLeft = 273.0f;
    f32 tickBottom = 42.181820f;
    f32 tickTop = 8.0f;
    f32 windowWidth = 94.0f;
    f32 tickSpacing = 0.1f;     // of the window's width
    f32 tickWidth = 7.52000046f;

    // The window: only the compass's strip is drawn (the scissor: x 273 to 366, the field's lines 3
    // to 18), the strip's destination alpha cleared by a sprite that keeps its color, then set again
    // (to 0x80) inside a triangle pointing down. What follows is drawn only where that alpha is set.
    BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 6, GIF_REGS6(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_DEST, GS_BLEND_DEST));
    AddGifRegisterWrite(gs, GS_SCISSOR_1, GS_SCISSOR(273, 366, 3, 18));
    AddGifRgbaEntry(gs, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(273.0f), ScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(367.0f), ScreenToGs::Y(42.181820f), 0, 0);
    BeginGifTag(gs, GS_PRIM_TRIANGLE | GS_PRIM_BLEND, 4, GIF_REGS4(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRgbaEntry(gs, 0x80000000);
    AddGifXyzfEntry(gs, ScreenToGs::X(273.0f), ScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(367.0f), ScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_CENTER_X), ScreenToGs::Y(42.181820f), 0, 0);

    // Eleven tick marks in the dark blue, a quad each, spaced a tenth of the window apart and
    // scrolled left by compassScroll spacings.
    BeginGifTag(gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COMPASS_WINDOW);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, g_binocucomDarkBlue.Word());
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 1, GIF_REG_XYZF2);
    for (i = 0; i < 11; i++) {
        f32 x = windowLeft + ((f32)i - self->compassScroll) * tickSpacing * windowWidth;
        s32 tickLeft = ScreenToGs::X(x);
        x += tickWidth;
        AddGifXyzfNoDrawEntry(gs, tickLeft, ScreenToGs::Y(tickTop), 0, 0);
        s32 tickRight = ScreenToGs::X(x);
        AddGifXyzfNoDrawEntry(gs, tickRight, ScreenToGs::Y(tickTop), 0, 0);
        s32 bottomY = ScreenToGs::Y(tickBottom);
        AddGifXyzfEntry(gs, tickLeft, bottomY, 0, 0);
        AddGifXyzfEntry(gs, tickRight, bottomY, 0, 0);
    }

    // The compass points: the heading, turned an eighth of a point on so that each point owns the
    // 45 degrees centered on it, gives the point faced (`faced`), its neighbors, and how far
    // across its sector the heading is (0 to 1). Each name is centered in a slot a little wider
    // than the widest name, the faced one's slot at the screen's center less that fraction of a
    // slot, its neighbors' a slot to either side.
    s32 gray = 0xFF808080;
    f32 leftShare = 0.5f;
    f32 labelTop = 6.0f;
    f32 heading = WrapModulo(g_camera->targetController.yaw + PI / 8.0f, 2.0f * PI);
    f32 slotWidth = g_binocucomCompassLabelWidth + 4.0f;
    s32 faced = (s32)(heading / (PI / 4.0f));
    s32 previous = (faced + 7) & 7;
    s32 next = (faced + 1) & 7;
    f32 acrossSector = WrapModulo(heading, PI / 4.0f) / (PI / 4.0f);
    Font* font;
    f32 facedWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[faced]);
    f32 slide = acrossSector * slotWidth;
    f32 previousWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[previous]);
    f32 nextWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[next]);
    f32 previousMargin = (slotWidth - previousWidth) * leftShare;
    f32 facedMargin = (slotWidth - facedWidth) * leftShare;
    f32 nextMargin = (slotWidth - nextWidth) * leftShare;
    f32 facedX = SCREEN_CENTER_X - (slide - facedMargin);
    f32 previousX = (SCREEN_CENTER_X - slotWidth) - (slide - previousMargin);
    f32 nextX = (slotWidth + SCREEN_CENTER_X) - (slide - nextMargin);

    layout.Pos(0.0f, 0.0f);
    layout.Size(SCREEN_WIDTH, SCREEN_HEIGHT);
    {
        Quad4 color;
        color.w[0] = gray;
        layout.Color(color.w);
    }
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);

    // The neighbors in blue.
    font = self->compassFont;
    layout.h = (f32)font->height * font->sy;
    layout.w = g_binocucomCompassLabelWidth;
    *(BinocucomColor*)&layout.color = BinocucomColor(g_binocucomBlue);
    layout.x = previousX;
    layout.y = labelTop;
    DrawFontString(self->compassFont, g_binocucomCompassPoints[previous], &layout, 0, gs);
    layout.x = nextX;
    layout.y = labelTop;
    DrawFontString(self->compassFont, g_binocucomCompassPoints[next], &layout, 0, gs);

    // The faced point from blue toward light blue along 4f - 4f^2, f across its sector: fully
    // light blue when it is centered.
    {
        Parabola brightness = { 0.0f, 4.0f, -4.0f };
        f32 t = brightness.constant + acrossSector * (brightness.linear + acrossSector * brightness.quadratic);
        *(BinocucomColor*)&layout.color = BinocucomColor::Blend(g_binocucomBlue, BINOCUCOM_LIGHT_BLUE, t);
    }
    layout.x = facedX;
    layout.y = labelTop;
    DrawFontString(self->compassFont, g_binocucomCompassPoints[faced], &layout, 0, gs);

    // The drawing rectangle back over the whole field.
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_FULL_SCREEN);
}
#endif

#ifdef VERSION_EU
// PAL: four bytes; PAL's float literals follow it at 0x24C524 (its label is four bytes long).
extern const char g_characterFormat[4] = "%c";
#else
extern const char g_characterFormat[8] = "%c";
#endif
#ifndef VERSION_EU
// PAL reads Move and Zoom as text ids 0x4F and 0x50.
extern const char g_moveLabel[8] = "Move";
extern const char g_zoomLabel[8] = "Zoom";
#endif

// A text layout over the whole screen, aligned to the top left, in a given color.
struct ScreenLayout {
    static void Reset(TextBoxLayout* l, s32 color)
    {
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, SCREEN_HEIGHT);
        s32 colorWord = color;
        l->Color(&colorWord);
        l->SetHorizontalAlign(TEXT_ALIGN_START);
        l->SetVerticalAlign(TEXT_ALIGN_START);
    }

    // Centers the text on the layout's place, both ways.
    static void Center(TextBoxLayout* l)
    {
        l->horizontalAlign = TEXT_ALIGN_CENTER;
        l->verticalAlign = TEXT_ALIGN_CENTER;
    }

    // The same in gray (DrawBinocucomPointLabels).
    static void Reset(TextBoxLayout* l)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, SCREEN_HEIGHT);
        col.w[0] = 0xFF808080;
        l->Color(col.w);
        l->SetHorizontalAlign(TEXT_ALIGN_START);
        l->SetVerticalAlign(TEXT_ALIGN_START);
    }
};

// The glyphs of font 1 for the left and right sticks.
enum { GLYPH_LEFT_STICK = '(', GLYPH_RIGHT_STICK = ')' };

// The Binocucom's zoom gauge: eight bands lit up to the camera's zoom; and in state 1 the two
// stick glyphs (larger while pushed) with "Move" and "Zoom" beside them, its controls.
#ifdef VERSION_EU
// PAL: the Binocucom screen's open flag and state sit 0x310 later (0x56C, 0x570); the gauge's top and the
// label row are 24.19 less and the screen is PAL's 256-line field (the screen y scale); the layout
// has a fourth word (0x1C, func_eu_001374E0), and the words US writes at 0x14 and 0x18 are at 0x18
// and 0x1C; and "Move" and "Zoom" are text ids (0x4F, 0x50) read into text readers (0xC0 bytes,
// func_eu_0015DD18) and drawn with func_eu_0015E7E0, in the player's language.

// The full-screen layout, its color written into a four-word buffer.
struct ControlLabelsLayout {
    static void Reset(TextBoxLayout* l, s32 color)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, SCREEN_HEIGHT);
        s32* word = col.w;
        *word = color;
        l->Color(word);
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

void DrawBinocucomZoomGaugeAndLabels(BinocucomScreen* self, PacketWriter* gs)
{
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    // The zoom gauge, as US draws it (DrawBinocucomZoomGaugeAndLabels), above PAL's y 348.6.
    for (s32 i = 0; i < 8; i++) {
        f32 zoom = g_camera->targetController.zoomFraction;
        const BinocucomColor* const lit = &g_binocucomBlue;
        const BinocucomColor* const dim = &g_binocucomDarkBlue;
        f32 bandHeight = 1.0f / 15.0f;
        f32 gaugeBottom = 348.610168f;
        f32 meanWeight = 0.5f;
        f32 bandStart = (f32)i * (1.0f / 9.0f);
        f32 bandEnd = bandStart + bandHeight;
        f32 bottomHalfWidth = (1.0f - bandStart) * 55.0f - 9.0f;
        f32 topHalfWidth = ((1.0f - bandEnd) * 55.0f + 1.0f) - 9.0f;
        f32 bottomY = gaugeBottom - bandStart * 60.0f;
        f32 topY = gaugeBottom - bandEnd * 60.0f;
        BinocucomColor color = (bandStart + bandEnd) * meanWeight <= zoom ? *lit : *dim;
        AddGifRgbaEntry(gs, *(u32*)&color);
        s32 bottomLeft = ScreenToGs::X(SCREEN_CENTER_X - bottomHalfWidth);
        s32 gsBottomY = ScreenToGs::Y(bottomY);
        AddGifXyzfNoDrawEntry(gs, bottomLeft, gsBottomY, 0, 0);
        AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(bottomHalfWidth + SCREEN_CENTER_X), gsBottomY, 0, 0);
        s32 gsTopY = ScreenToGs::Y(topY);
        AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_CENTER_X - topHalfWidth), gsTopY, 0, 0);
        AddGifXyzfEntry(gs, ScreenToGs::X(topHalfWidth + SCREEN_CENTER_X), gsTopY, 0, 0);
    }
    if (self->state != BINOCUCOM_STATE_LOOK) {
        return;
    }
    // The two stick glyphs and the "Move" and "Zoom" labels, as US's, the labels read from the
    // text table (ids 0x4F and 0x50).
    char glyph[16];
    PalTextBoxLayout layout;
    f32 rowY = 366.610168f;
    ControlLabelsLayout::Reset(&layout, 0xFF808080);
    PadRecord* pad = (g_padRouting & PAD_ROUTING_PLAYER) ? &g_padRecord : &g_blankPadRecord;
    Font* glyphFont = GetFontById(1);
    Font* textFont = GetFontById(0);
    FormatToString(glyph, g_characterFormat, GLYPH_LEFT_STICK);
    PalTextBoxLayout* centered = &layout;
    centered->verticalAlign = TEXT_ALIGN_CENTER;    // PAL's horizontal alignment (PalTextBoxLayout)
    centered->palVerticalAlign = TEXT_ALIGN_CENTER;
    layout.w = 0.0f;
    layout.h = 0.0f;
    f32 glyphScale = 0.4f;
    if (self->open != 0 && pad->stickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 265.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, (TextBoxLayout*)&layout, 0, gs);
    PopFontScale(glyphFont);
    FormatToString(glyph, g_characterFormat, GLYPH_RIGHT_STICK);
    glyphScale = 0.4f;
    if (self->open != 0 && pad->secondStickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 375.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, (TextBoxLayout*)&layout, 0, gs);
    PopFontScale(glyphFont);
    *(BinocucomColor*)&layout.color = BINOCUCOM_LIGHT_BLUE;
    PushFontScale(textFont, 0.6f, 0.6f);
    PalTextBoxLayout& moveLabel = layout;
    moveLabel.verticalAlign = TEXT_ALIGN_END;       // right-aligned, ending at its x
    layout.x = (f32)(320 - g_binocucomStickLabelOffset[0]);
    layout.y = rowY;
    PalTextReader moveText(0x4F, textFont, 0);
    DrawWrappedAlignedText(&moveText, &layout, 0, gs);
    layout.verticalAlign = TEXT_ALIGN_START;
    layout.x = (f32)(g_binocucomStickLabelOffset[0] + 320);
    layout.y = rowY;
    PalTextReader zoomText(0x50, textFont, 0);
    DrawWrappedAlignedText(&zoomText, &layout, 0, gs);
    PopFontScale(textFont);
}
#else
void DrawBinocucomZoomGaugeAndLabels(BinocucomScreen* self, PacketWriter* gs)
{
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    // The zoom gauge, a stack of eight bands 60 high above y 372.8, centered on the screen and
    // narrowing upward: band i starts i/9 of the way up and is 1/15 high, its half-width 55 less
    // the part of the way up, less 9 (a unit more at its top). A band is lit (blue) once the
    // camera's zoom reaches its middle, else dark blue.
    for (s32 i = 0; i < 8; i++) {
        f32 zoom = g_camera->targetController.zoomFraction;
        const BinocucomColor* const lit = &g_binocucomBlue;
        const BinocucomColor* const dim = &g_binocucomDarkBlue;
        f32 bandHeight = 1.0f / 15.0f;
        f32 gaugeBottom = 372.800018f;
        f32 meanWeight = 0.5f;
        f32 bandStart = (f32)i * (1.0f / 9.0f);
        f32 bandEnd = bandStart + bandHeight;
        f32 bottomHalfWidth = (1.0f - bandStart) * 55.0f - 9.0f;
        f32 topHalfWidth = ((1.0f - bandEnd) * 55.0f + 1.0f) - 9.0f;
        f32 bottomY = gaugeBottom - bandStart * 60.0f;
        f32 topY = gaugeBottom - bandEnd * 60.0f;
        BinocucomColor color = (bandStart + bandEnd) * meanWeight <= zoom ? *lit : *dim;
        AddGifRgbaEntry(gs, *(u32*)&color);
        s32 bottomLeft = ScreenToGs::X(SCREEN_CENTER_X - bottomHalfWidth);
        s32 gsBottomY = ScreenToGs::Y(bottomY);
        AddGifXyzfNoDrawEntry(gs, bottomLeft, gsBottomY, 0, 0);
        AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(bottomHalfWidth + SCREEN_CENTER_X), gsBottomY, 0, 0);
        s32 gsTopY = ScreenToGs::Y(topY);
        AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_CENTER_X - topHalfWidth), gsTopY, 0, 0);
        AddGifXyzfEntry(gs, ScreenToGs::X(topHalfWidth + SCREEN_CENTER_X), gsTopY, 0, 0);
    }
    if (self->state != BINOCUCOM_STATE_LOOK) {
        return;
    }
    // The two stick glyphs at x 265 and 375 (each larger, 0.5 rather than 0.4, while the open
    // view's stick is pushed), then "Move" ending and "Zoom" starting g_binocucomStickLabelOffset
    // from the center, in light blue.
    char glyph[16];
    TextBoxLayout layout;
    f32 rowY = 390.800018f;
    ScreenLayout::Reset(&layout, 0xFF808080);
    PadRecord* pad = (g_padRouting & PAD_ROUTING_PLAYER) ? &g_padRecord : &g_blankPadRecord;
    Font* glyphFont = GetFontById(1);
    Font* textFont = GetFontById(0);
    FormatToString(glyph, g_characterFormat, GLYPH_LEFT_STICK);
    ScreenLayout::Center(&layout);
    layout.w = 0.0f;
    layout.h = 0.0f;
    f32 glyphScale = 0.4f;
    if (self->open != 0 && pad->stickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 265.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, &layout, 0, gs);
    PopFontScale(glyphFont);
    FormatToString(glyph, g_characterFormat, GLYPH_RIGHT_STICK);
    glyphScale = 0.4f;
    if (self->open != 0 && pad->secondStickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 375.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, &layout, 0, gs);
    PopFontScale(glyphFont);
    *(BinocucomColor*)&layout.color = BINOCUCOM_LIGHT_BLUE;
    PushFontScale(textFont, 0.6f, 0.6f);
    TextBoxLayout& moveLabel = layout;
    moveLabel.horizontalAlign = TEXT_ALIGN_END;
    layout.x = (f32)(320 - g_binocucomStickLabelOffset[0]);
    layout.y = rowY;
    DrawFontString(textFont, g_moveLabel, &layout, 0, gs);
    layout.horizontalAlign = TEXT_ALIGN_START;
    layout.x = (f32)(g_binocucomStickLabelOffset[0] + 320);
    layout.y = rowY;
    DrawFontString(textFont, g_zoomLabel, &layout, 0, gs);
    PopFontScale(textFont);
}
#endif

// Draws the Binocucom's reticle into the GS packet: two curved brackets above and below its center
// (along g_binocucomReticleEdge) in colors blended along a traveling wave between the reticle
// palette's two colors (palette 0 differs in state 5) and, in states other than 5, rows of small
// tick strokes to the sides and up and down. It also advances colorPhase, by 3 a second or by 6
// while the right stick zooms.
void DrawBinocucomReticle(BinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor darkColor;
    BinocucomColor brightColor;
    f32 phaseSpeed;
    PadRecord* pad;
    u8 alpha;
    f32 centerX;
    f32 centerY;
    f32 scale;
    f32 tickX;
    f32 tickY;

    // Color only, the drawing rectangle the field's lines 3 to 169 (screen y 6.6 to 374, above the
    // text box).
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_RETICLE);

    // The color wave turns faster while the right stick is pushed up or down (backward when down).
    pad = (g_padRouting & PAD_ROUTING_PLAYER) ? &g_padRecord : &g_blankPadRecord;
    phaseSpeed = 3.0f;
    if (0.0f < pad->secondStickY) {
        phaseSpeed = 6.0f;
    } else if (pad->secondStickY < 0.0f) {
        phaseSpeed = -6.0f;
    }
    self->colorPhase = WrapAngle(self->colorPhase + g_frameDt * phaseSpeed);

    // The reticle palette's two colors, alpha 0x30 to 0x48 as the camera zooms in: blue (gray and
    // white on the turret sight), yellow or red.
    alpha = (s32)(g_camera->targetController.zoomFraction * 24.999f) + 0x30;
    switch (self->reticlePalette) {
    case 0:
        if (self->state == BINOCUCOM_STATE_TURRET_SIGHT) {
            BinocucomColor color = g_binocucomReticleLightGray;
            color.a = alpha;
            darkColor = color;
            color = g_binocucomReticleWhite;
            color.a = alpha;
            brightColor = color;
        } else {
            BinocucomColor color = g_binocucomDarkBlue;
            color.a = alpha;
            darkColor = color;
            color = g_binocucomBlue;
            color.a = alpha;
            brightColor = color;
        }
        break;
    case 1: {
        BinocucomColor color = g_binocucomReticleDarkYellow;
        color.a = alpha;
        darkColor = color;
        color = g_binocucomReticleYellow;
        color.a = alpha;
        brightColor = color;
        break;
    }
    case 2: {
        BinocucomColor color = g_binocucomReticleDarkRed;
        color.a = alpha;
        darkColor = color;
        color = g_binocucomReticleOrange;
        color.a = alpha;
        brightColor = color;
        break;
    }
    }

    // The reticle grows with the zoom, to twice its size.
    GetBinocucomReticleCenter(self, &centerX, &centerY);
    scale = g_camera->targetController.zoomFraction + 1.0f;

    {
        // A color of the wave is the blend from the dark color to the bright one by
        // (1 - cos) / 2, the wave 256 long (512 for the side ticks).
        f32 stepWidth = 1.0f / 24.0f;
        f32 wavelength = 256.0f;
        f32 sideWavelength = 512.0f;
        f32 wave = ColorWave::At(-8.0f, wavelength, self->colorPhase);
        BinocucomColor innerColor = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
        wave = ColorWave::At(-18.0f, wavelength, self->colorPhase);
        BinocucomColor outerColor = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
        f32 left = centerX - scale * 35.0f;
        f32 right = left + scale * 70.0f;
        f32 u;
        s32 i;

        // The upper bracket: a strip 70 wide (scaled) along the reticle's notched edge above the
        // center, 5 thick, its outer side in one color of the wave and its inner side in
        // another. Its ends sit at the edge's value at the sides, -8.
        BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));

        AddGifRgbaEntry(gs, outerColor.Word());
        AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, innerColor.Word());
        AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY + scale * -3.0f), 0, 0);
        u = stepWidth;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 outerY;
            f32 innerY;
            u += stepWidth;
            outerY = centerY + scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
            innerY = outerY + scale * 5.0f;
            AddGifRgbaEntry(gs, outerColor.Word());
            AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(outerY), 0, 0);
            AddGifRgbaEntry(gs, innerColor.Word());
            AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(innerY), 0, 0);
        }
        AddGifRgbaEntry(gs, outerColor.Word());
        AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, innerColor.Word());
        AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY + scale * -4.0f), 0, 0);

        // The lower bracket, the upper one mirrored below the center.
        AddGifRgbaEntry(gs, outerColor.Word());
        AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, innerColor.Word());
        AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY - scale * -3.0f), 0, 0);
        u = stepWidth;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 outerY;
            f32 innerY;
            u += stepWidth;
            outerY = centerY - scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
            innerY = outerY - scale * 5.0f;
            AddGifRgbaEntry(gs, outerColor.Word());
            AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(outerY), 0, 0);
            AddGifRgbaEntry(gs, innerColor.Word());
            AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(innerY), 0, 0);
        }
        AddGifRgbaEntry(gs, outerColor.Word());
        AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, innerColor.Word());
        AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY - scale * -4.0f), 0, 0);

        // The tick strokes, small sprites (scaled) each in the wave's color at its place: 64
        // pairs 2 by 10, from 41 out to either side every 8, then 32 pairs 10 by 2, from 24 up
        // and down every 8.
        if (self->state != BINOCUCOM_STATE_TURRET_SIGHT) {
            s32 n;

            tickX = 41.0f;
            tickY = -5.0f;
            BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
            for (n = 0; n < 64; n++) {
                f32 x, y;
                f32 wave = ColorWave::At(tickX, sideWavelength, self->colorPhase);
                x = centerX + scale * tickX;
                y = centerY + scale * tickY;
                BinocucomColor color = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
                AddGifRgbaEntry(gs, color.Word());
                // Right of the center, then its mirror to the left.
                AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, ScreenToGs::X(x + scale * 2.0f), ScreenToGs::Y(y + scale * 10.0f), 0, 0);
                y = centerY + scale * tickY;
                x = centerX - scale * tickX;
                AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, ScreenToGs::X(x - scale * 2.0f), ScreenToGs::Y(y + scale * 10.0f), 0, 0);
                tickX += 8.0f;
            }

            tickX = -5.0f;
            tickY = 24.0f;
            for (n = 0; n < 32; n++) {
                f32 x, y;
                f32 wave = ColorWave::At(tickY, wavelength, self->colorPhase);
                x = centerX + scale * tickX;
                y = centerY + scale * tickY;
                BinocucomColor color = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
                AddGifRgbaEntry(gs, color.Word());
                // Below the center, then its mirror above.
                AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, ScreenToGs::X(x + scale * 10.0f), ScreenToGs::Y(y + scale * 2.0f), 0, 0);
                y = centerY - scale * tickY;
                x = centerX + scale * tickX;
                AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, ScreenToGs::X(x + scale * 10.0f), ScreenToGs::Y(y - scale * 2.0f), 0, 0);
                tickY += 8.0f;
            }
        }
    }

    // The drawing rectangle back over the whole field.
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_FULL_SCREEN);
}

// Draws the Binocucom's rim into the GS packet: the eyepieces' glowing edge, two strips 4 wide
// along each notched edge (inner, then outer; top, then bottom) across the screen at 24 steps,
// shaded across their width between three blues a quarter turn apart along colorPhase.
void DrawBinocucomRim(BinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor outerColor;
    BinocucomColor middleColor;
    BinocucomColor edgeColor;
    f32 stepWidth = 1.0f / 24.0f;
    f32 t;
    // Three colors from the dark blue to the blue, a quarter turn apart along the color wave.
    t = 0.5f - Cosine(self->colorPhase) * 0.5f;
    outerColor = BinocucomColor::Blend(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + PI / 2.0f) * 0.5f;
    middleColor = BinocucomColor::Blend(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + PI) * 0.5f;
    edgeColor = BinocucomColor::Blend(g_binocucomDarkBlue, g_binocucomBlue, t);
    s32 i;
    f32 u;

    // The inner strips, from each notched edge 4 toward the center (the edges end at y 80 and
    // 280.8), edgeColor to middleColor.
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_ANTIALIAS, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));

    AddGifRgbaEntry(gs, edgeColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(80.0f), 0, 0);
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(84.0f), 0, 0);
    u = stepWidth;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY + 4.0f;
        AddGifRgbaEntry(gs, edgeColor.Word());
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(edgeY), 0, 0);
        AddGifRgbaEntry(gs, middleColor.Word());
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, edgeColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(80.0f), 0, 0);
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(84.0f), 0, 0);

    AddGifRgbaEntry(gs, edgeColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y), 0, 0);
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);
    u = stepWidth;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY - 4.0f;
        AddGifRgbaEntry(gs, edgeColor.Word());
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(edgeY), 0, 0);
        AddGifRgbaEntry(gs, middleColor.Word());
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, edgeColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y), 0, 0);
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);

    // The outer strips, the next 4 toward the center, middleColor to outerColor.
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(84.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(88.0f), 0, 0);
    u = stepWidth;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY + 4.0f;
        f32 outerY = innerY + 4.0f;
        AddGifRgbaEntry(gs, middleColor.Word());
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
        AddGifRgbaEntry(gs, outerColor.Word());
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(outerY), 0, 0);
    }
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(84.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(88.0f), 0, 0);

    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.Word());
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y - 8.0f), 0, 0);
    u = stepWidth;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY - 4.0f;
        f32 outerY = innerY - 4.0f;
        AddGifRgbaEntry(gs, middleColor.Word());
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
        AddGifRgbaEntry(gs, outerColor.Word());
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(outerY), 0, 0);
    }
    AddGifRgbaEntry(gs, middleColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.Word());
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y - 8.0f), 0, 0);
}

// Sort comparison of two objects by distance from the camera: 1 when the first one's world
// position is nearer than the second's, else -1, so the farthest sorts first.
s32 CompareObjectsFarthestFirst(void** a, void** b)
{
    Vec4 positionA;
    Vec4 positionB;
    ConvertPositionToWorld((BaseObject*)*a, &positionA);
    ConvertPositionToWorld((BaseObject*)*b, &positionB);
    u128 camera = Vu0::Q(g_camera->position);
    u128 toA = Vu0::Sub(camera, Vu0::Q(positionA));
    u128 toB = Vu0::Sub(camera, Vu0::Q(positionB));
    s32 aIsNearer = Vu0::ToFloat(Vu0::Dot(toA, toA)) < Vu0::ToFloat(Vu0::Dot(toB, toB));
    return aIsNearer == 0 ? -1 : 1;
}

// Draws a frame style's box around a layout with its font's DrawFrame, when it has a font.
struct StyleDrawer {
    static void Draw(FrameStyle* style, TextBoxLayout* layout, PacketWriter* gs)
    {
        if (style->font != 0) {
            style->font->DrawFrame(style, layout, gs);
        }
    }
};

// A slot of the font's vtable as g++ lays it out: the adjustment to `this`, the slot's index and
// the method (DrawFrame's in slot 9). The vtable pointer is FontBase's last word.
struct FontVtableSlot {
    s16 delta;
    s16 index;
    void (*drawFrame)(Font* self, FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer);
};

// StyleDrawer::Draw as the point labels call it, reading DrawFrame from the font's vtable.
struct LabelFrameDrawer {
    static void Draw(FrameStyle* style, TextBoxLayout* layout, PacketWriter* gs)
    {
        if (style->font != 0) {
            const FontVtableSlot* vtable =
                *(const FontVtableSlot**)((u8*)style->font + sizeof(FontBase) - sizeof(void*));
            vtable[9].drawFrame((Font*)((u8*)style->font + vtable[9].delta), style, layout, gs);
        }
    }
};

// The Binocucom's labels of the text points (class 0x82) in view, the Computer Hacking reward's
// read-outs [inference: the guards' data cards]: each gathered point the camera sees within 4000
// is labeled at its place on the screen with its text (spaces for underscores), the one nearest
// the focus point larger and opaque; the points out of view are reset (ResetTextPointToHalf).
#ifdef VERSION_EU
// PAL's own definition: a label's name is read into a text reader (0xC0 bytes, func_eu_0015DCB8)
// and laid out into the Binocucom screen's line record at 0x408 (func_eu_0015E4A8), whose height (0x410)
// places and sizes the label; the layout carries that record in its word at 0x14 and has a fourth
// word to clear (func_eu_001374E0); the reader is drawn (func_eu_0015E7E0), and the screen is PAL's
// 468.6 units (256 lines a field) high.

struct MarkerLabelLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static void Reset(TextBoxLayout* l)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, SCREEN_HEIGHT);
        Words(col)[0] = 0xFF808080;
        l->Color(Words(col));
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

void DrawBinocucomPointLabels(BinocucomScreen* self, PacketWriter* gs)
{
    TextPointObject* points[32];
    Vec4 position;
    Vec4 projected;
    s32 i;
    s32 shown = 0;
    TextPointObject* nearest = 0;
    // The text points within 4000 and in view, farthest first; the one nearest the projected's focus
    // projected nearest the focus point the main one.
    s32 count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_WORLD, 0x82, 0, 0x20, points);
    SortElements(points, count, 4, (s32 (*)(const void*, const void*))CompareObjectsFarthestFirst);
    f32 nearestDistance = F32_MAX;
    for (i = 0; i < count; i++) {
        TextPointObject* point = points[i];
        ConvertPositionToWorld(point, &position);
        Camera* camera = g_camera;
        Vu0::Vec fromCamera = Vu0::Sub(Vu0::Vec::Of(position), Vu0::Vec::Of(camera->position));
        if (4000.0f < Vu0::ToFloat(Vu0::Length(fromCamera))) {
            continue;
        }
        u128 ones = Vu0::Ones();
        Vu0::Vec zero = Vu0::Vec::Scalar(0.0f);
        if ((Vu0::PlaneSigns(Vu0::Vec::Of(camera->planes[0]).q, Vu0::Vec::Of(camera->planes[1]).q, Vu0::Vec::Of(camera->planes[2]).q, fromCamera.q, ones, zero.q) ^ 0xF0) != 0) {
            ResetTextPointToHalf(point);
        } else {
            points[shown++] = point;
            ProjectPointToCamera(g_camera, &position, (f32*)&projected);
            Vu0::Vec fromFocus = Vu0::Sub(Vu0::Vec::Of(projected), Vu0::Vec::Of(g_pointLabelFocusPoint));
            f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromFocus, fromFocus)));
            if (distance < nearestDistance) {
                nearest = point;
                nearestDistance = distance;
            }
        }
    }
    // Each label: its text with spaces for underscores, faded and shrunk away from the projected's
    // center (the others more), framed, with a pointer line down to the point.
    for (i = 0; i < shown; i++) {
        TextPointObject* point = points[i];
        ConvertPositionToWorld(point, &position);
        PalTextBoxLayout layout;
        FrameStyle style;
        const f32* alphaCurve = g_pointLabelAlphaParabola;
        const ValueRange* unitRange = &g_unitRange;
        ProjectPointToCamera(g_camera, &position, (f32*)&projected);
        Vu0::Vec fromCenter = Vu0::Vec::Of(projected);
        f32 distance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(fromCenter.q, fromCenter.q)));
        f32 curve = alphaCurve[0] + distance * (alphaCurve[1] + distance * alphaCurve[2]);
        f32 alpha = unitRange->Limit(curve);
        if (point != nearest) {
            alpha *= g_pointLabelOtherAlpha;
        }
        point->labelAlpha = ApproachValueWithRamp(point->labelAlpha, alpha, g_gameClock.step, (RampProfile*)g_pointLabelAlphaRamp, 0);
        point->labelScale = ApproachValueWithRamp(point->labelScale, point == nearest ? g_pointLabelNearestScale : g_pointLabelOtherScale, g_gameClock.step, (RampProfile*)g_pointLabelScaleRamp, 0);
        PushFontScale(self->font, point->labelScale, point->labelScale);
        MarkerLabelLayout::Reset(&layout);
        PalTextReader reader((u16*)point->text, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, g_pointLabelWidth * point->labelScale);
        f32 height = self->lines.height;
        f32 x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X + g_pointLabelOffsetX * point->labelScale;
        f32 y = projected.y * -234.305084f + 234.305084f + g_pointLabelOffsetY * point->labelScale - height;
        layout.x = x;
        layout.y = y;
        layout.w = g_pointLabelWidth * point->labelScale;
        layout.h = height;
        layout.horizontalAlign = (s32)&self->lines;  // PAL's line record (text_box_layout.h)
        style = g_binocucomPointLabelStyle;
        Font* frameFont = GetFontById(2);
        style.font = frameFont;
        ColorAlpha(&style.color) = (s32)(alpha * (f32)ColorAlpha(&style.color));
        style.paddingX *= point->labelScale;
        style.paddingY *= point->labelScale;
        StyleDrawer::Draw(&style, &layout, gs);
        ColorAlpha(&layout.color) = (s32)(alpha * (f32)ColorAlpha(&layout.color));
        DrawWrappedAlignedText(&reader, &layout, 0, gs);
        BeginGifTag(gs, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 3, GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRgbaEntry(gs, self->frame->color);
        AddGifXyzfEntry(gs, ScreenToGs::X(x + g_pointLabelLeaderOffsetX * point->labelScale), ScreenToGs::Y(y + self->lines.height + g_pointLabelLeaderOffsetY * point->labelScale), 0, 0);
        y = projected.y * -234.305084f + 234.305084f;
        x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X;
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
        PopFontScale(self->font);
    }
}
#else
void DrawBinocucomPointLabels(BinocucomScreen* self, PacketWriter* gs)
{
    TextPointObject* points[32];
    Vec4 position;
    Vec4 projected;
    s32 i;
    s32 shown = 0;
    TextPointObject* nearest = 0;
    // The text points, farthest first; those within 4000 and in front of the camera's three side
    // planes are kept (at the front of the array), the others reset. The one projected nearest
    // the screen's focus point is the main one.
    s32 count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_WORLD, 0x82, 0, 0x20, points);
    SortElements(points, count, 4, (s32 (*)(const void*, const void*))CompareObjectsFarthestFirst);
    f32 nearestDistance = F32_MAX;
    for (i = 0; i < count; i++) {
        TextPointObject* point = points[i];
        ConvertPositionToWorld(point, &position);
        Camera* camera = g_camera;
        Vu0::Vec fromCamera = Vu0::Sub(Vu0::Vec::Of(position), Vu0::Vec::Of(camera->position));
        if (4000.0f < Vu0::ToFloat(Vu0::Length(fromCamera))) {
            continue;
        }
        u128 ones = Vu0::Ones();
        Vu0::Vec zero = Vu0::Vec::Scalar(0.0f);
        if ((Vu0::PlaneSigns(Vu0::Vec::Of(camera->planes[0]).q, Vu0::Vec::Of(camera->planes[1]).q, Vu0::Vec::Of(camera->planes[2]).q, fromCamera.q, ones, zero.q) ^ 0xF0) != 0) {
            ResetTextPointToHalf(point);
        } else {
            points[shown++] = point;
            ProjectPointToCamera(g_camera, &position, (f32*)&projected);
            Vu0::Vec fromFocus = Vu0::Sub(Vu0::Vec::Of(projected), Vu0::Vec::Of(g_pointLabelFocusPoint));
            f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromFocus, fromFocus)));
            if (distance < nearestDistance) {
                nearest = point;
                nearestDistance = distance;
            }
        }
    }
    // Each label: its text with spaces for underscores, faded away from the screen's center (the
    // others to half), its opacity and size ramped toward their targets, framed, with a leader
    // line from the frame's bottom left down to the point.
    for (i = 0; i < shown; i++) {
        TextPointObject* point = points[i];
        ConvertPositionToWorld(point, &position);
        char text[0x100];
        TextBoxLayout layout;
        const char* source = (const char*)point->text;
        char* dest = text;
        for (; *source != 0; source++) {
            if (*source == '_') {
                *dest = ' ';
            } else {
                *dest = *source;
            }
            dest++;
            if ((u32)(dest - text) >= 0xFF) {
                break;
            }
        }
        *dest = 0;
        // The opacity: g_pointLabelAlphaParabola of the projected distance from the center (1.5
        // at the center down to 0 at the screen's edge), limited to 0 to 1.
        const f32* alphaCurve = g_pointLabelAlphaParabola;
        const ValueRange* unitRange = &g_unitRange;
        ProjectPointToCamera(g_camera, &position, (f32*)&projected);
        Vu0::Vec fromCenter = Vu0::Vec::Of(projected);
        f32 distance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(fromCenter.q, fromCenter.q)));
        f32 curve = alphaCurve[0] + distance * (alphaCurve[1] + distance * alphaCurve[2]);
        f32 alpha = unitRange->Limit(curve);
        if (point != nearest) {
            alpha *= g_pointLabelOtherAlpha;
        }
        point->labelAlpha = ApproachValueWithRamp(point->labelAlpha, alpha, g_gameClock.step, (RampProfile*)g_pointLabelAlphaRamp, 0);
        point->labelScale = ApproachValueWithRamp(point->labelScale, point == nearest ? g_pointLabelNearestScale : g_pointLabelOtherScale, g_gameClock.step, (RampProfile*)g_pointLabelScaleRamp, 0);
        // The label sits up and to the right of the point's place on the screen (the projection's
        // -1 to 1 across and up), its text wrapped to g_pointLabelWidth, all scaled.
        PushFontScale(self->font, point->labelScale, point->labelScale);
        ScreenLayout::Reset(&layout);
        f32 height = MeasureFontStringHeight(self->font, (u8*)text, g_pointLabelWidth * point->labelScale);
        f32 x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X + g_pointLabelOffsetX * point->labelScale;
        f32 y = projected.y * -SCREEN_CENTER_Y + SCREEN_CENTER_Y + g_pointLabelOffsetY * point->labelScale - height;
        layout.x = x;
        layout.y = y;
        layout.w = g_pointLabelWidth * point->labelScale;
        layout.h = height;
        // The frame, in font 2, its alpha (the color's top byte) and padding scaled.
        FrameStyle style(g_binocucomPointLabelStyle);
        Font* frameFont = GetFontById(2);
        style.font = frameFont;
        ColorAlpha(&style.color) = (s32)(alpha * (f32)ColorAlpha(&style.color));
        style.paddingX *= point->labelScale;
        style.paddingY *= point->labelScale;
        LabelFrameDrawer::Draw(&style, &layout, gs);
        ColorAlpha(&layout.color) = (s32)(alpha * (f32)ColorAlpha(&layout.color));
        DrawFontString(self->font, text, &layout, 0, gs);
        // The leader line, in the text frame's color.
        BeginGifTag(gs, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 3, GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRgbaEntry(gs, self->frame->color);
        AddGifXyzfEntry(gs, ScreenToGs::X(x + g_pointLabelLeaderOffsetX * point->labelScale), ScreenToGs::Y(y + height + g_pointLabelLeaderOffsetY * point->labelScale), 0, 0);
        y = projected.y * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
        x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X;
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
        PopFontScale(self->font);
    }
}
#endif

// Draws, in state 1, what the vault rewards add to the Binocucom's view: with the Computer Hacking
// reward the text points' labels, and with the episode's blueprints the four arrows (left, right,
// up, down) below the reticle, each one's glow ramped toward 1 while a wanted clue bottle or
// breakable lies off screen that way (arrowWanted, set by UpdateBinocucomMarkersOfKind), its color
// pulsing.
void DrawBinocucomRewardOverlays(BinocucomScreen* self, PacketWriter* gs)
{
    if (self->state == BINOCUCOM_STATE_LOOK)
    {
        if ((u32)GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING)
        {
            DrawBinocucomPointLabels(self, gs);
        }
        u32 mask;
        GetEpisodeBlueprintsReward(&mask);
        if ((u32)GetUsableVaultRewards() & mask)
        {
            u8 paleOlive[4];
            u8 darkOlive[4];
            u8 gray[4];
            u8 color[4];
            // Each arrow's color runs from gray (glow 0) to a pulse between pale and dark olive
            // (glow 1), channel by channel, its alpha halved (0xFF to 0x80, opaque).
            *(u32*)paleOlive = 0xFF408080;
            *(u32*)darkOlive = 0xFF406060;
            *(u32*)gray = 0xFF404040;
            f32 pulse = Cosine(g_gameClock.time * g_binocucomArrowPulseRate[0]) * 0.5f + 0.5f;
            for (u32 i = 0; i < 4; i++)
            {
                f32 glow = ApproachValueWithRamp(self->arrowGlow[i], self->arrowWanted[i] ? 1.0f : 0.0f, g_gameClock.dt, (RampProfile*)g_binocucomArrowGlowRamp, 0);
                self->arrowGlow[i] = glow;
                for (s32 channel = 0; channel < 4; channel++)
                {
                    color[channel] = (s32)((1.0f - glow) * (f32)gray[channel] + glow * pulse * (f32)darkOlive[channel] + glow * (1.0f - pulse) * (f32)paleOlive[channel]);
                }
                color[3] = (color[3] + 1) >> 1;
                // The arrow, a quadrilateral fan of its four corners, around the point 415.8 down
                // the screen's middle.
                BeginGifTag(gs, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
                AddGifRgbaEntry(gs, *(u32*)color);
                for (s32 corner = 0; corner < 4; corner++)
                {
                    s32 gsX = ScreenToGs::X(g_binocucomArrowCornersX[i][corner] + SCREEN_CENTER_X);
                    s32 gsY = ScreenToGs::Y(g_binocucomArrowCornersY[i][corner] + (SCREEN_HEIGHT - 77.0f));
                    AddGifXyzfEntry(gs, gsX, gsY, 0, 0);
                }
            }
        }
    }
}

// The world object (id 0x495) whose animation players run only while no Binocucom screen is up,
// as FindFirstObjectById finds it (search flags 0x105).
enum {
    FROZEN_ANIMATIONS_ID = 0x495,
};

// Sets every animation player of that object's list running at `speed` (0 stops them).
struct FrozenAnimations {
    static void SetSpeed(f32 speed)
    {
        AnimationPlayerGroup* group = (AnimationPlayerGroup*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, FROZEN_ANIMATIONS_ID, 0);
        if (group != 0) {
            ListFrame frame;
            ListWalkBegin::Of(&frame, &group->players);
            AnimationPlayer* player;
            while ((player = ListWalkNextPlayer::Of(&frame)) != 0) {
                SetAnimationPlayerSpeed(player, speed);
            }
            g_activeListFrames = (ListFrame*)frame.prev;
        }
    }
};

// Slot 16 (setMode) of the Binocucom screen: as it leaves mode 0 (hidden) the world's frozen
// animations stop, and as it returns to mode 0 they run again.
void SetBinocucomScreenMode(BinocucomScreen* self, s32 mode)
{
    if (mode == self->mode) {
        return;
    }
    if (self->mode == 0) {
        FrozenAnimations::SetSpeed(0.0f);
    }
    if (mode == 0) {
        FrozenAnimations::SetSpeed(1.0f);
    }
    SetScreenElementMode(self, mode);
}

// The sounds of the Binocucom being raised and lowered.
enum {
    SOUND_BINOCUCOM_RAISE = 0x8E,
    SOUND_BINOCUCOM_LOWER = 0x8F,
};

// Plays one of them, not placed in the world (heard within 300 at full volume, fading out to 3000).
struct BinocucomSound {
    static void Play(s32 sound)
    {
        StartSoundEffect(sound, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
};

// Changes the Binocucom screen's state and stamps the time. Leaving state 0 clears the screen,
// leaving state 1 plays the lowering sound and entering it the raising one, and entering state 4
// hides the copied caption.
void SetBinocucomState(BinocucomScreen* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    // What leaving the old state does.
    if (self->state != BINOCUCOM_STATE_LOOK) {
        if (self->state < BINOCUCOM_STATE_CONVERSATION) {
            if (self->state == BINOCUCOM_STATE_OFF) {
                ClearBinocucomScreen(self);
            }
        }
    } else {
        BinocucomSound::Play(SOUND_BINOCUCOM_LOWER);
    }
    // What entering the new one does.
    switch (state) {
    case BINOCUCOM_STATE_LOOK:
        BinocucomSound::Play(SOUND_BINOCUCOM_RAISE);
        self->state = state;
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        // The caption no longer announces itself.
        ((CaptionAnnounceTail*)&g_copiedTextCaption)->announce = 0;
        g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
        self->state = state;
        break;
    default:
        self->state = state;
        break;
    }
    self->stateSince = g_gameTime;
}

enum {
    MAX_MARKER_CANDIDATES = 0x80,   // the objects of a kind considered
    MARKER_EFFECT_KIND = 18,        // the phased effect a marker is (effect.h)
    EFFECT_PHASE_FADE_IN = 0,       // SetEffectPhase's phases
    EFFECT_PHASE_FADE_OUT = 2,
};

// The sides of the view an arrow points off screen toward (BinocucomScreen::arrowWanted).
enum BinocucomArrow {
    ARROW_LEFT = 0,
    ARROW_RIGHT = 1,
    ARROW_UP = 2,
    ARROW_DOWN = 3,
};

// The callbacks a kind's markers read their object through: its position and radius for the
// candidates, and the points of its marker effect (Effect::points).
typedef void (*MarkerPositionReader)(void* target, Vec4* position, f32* radius);
typedef s32 (*MarkerPointsReader)(void* target, s32 maxPoints, void* points);

// Sort comparison of two marker candidates: a detached object sorts last, otherwise the nearer
// first.
s32 CompareMarkerCandidates(MarkerCandidate* a, MarkerCandidate* b)
{
    if (IsObjectAttached((BaseObject*)a->target) == 0) {
        return 1;
    }
    if (IsObjectAttached((BaseObject*)b->target) == 0) {
        return -1;
    }
    if (a->distance < b->distance) {
        return -1;
    }
    return 1;
}

// Sort comparison of two clue-bottle marker candidates: a bottle already found sorts last,
// otherwise the nearer first.
s32 CompareClueBottleCandidates(MarkerCandidate* a, MarkerCandidate* b)
{
    s32 found;

    GetClueBottleFound((ClueBottle*)a->target, &found);
    if (found != 0) {
        return 1;
    }
    GetClueBottleFound((ClueBottle*)b->target, &found);
    if (found != 0) {
        return -1;
    }
    if (a->distance < b->distance) {
        return -1;
    }
    return 1;
}

// Keeps the Binocucom's markers for the objects of one kind (clue bottles or breakables): gathers
// up to 0x80 of them, sorts them by distance from the camera and, for each wanted one (state 1,
// among the nearest `limit`, within `range`, attached or, a clue bottle, not yet found), lights the
// arrow of the side it is off screen on, or starts a marker effect showing `markerObject` on it
// when in view. Markers of objects no longer wanted fade out.
void UpdateBinocucomMarkersOfKind(BinocucomScreen* self, s32 kind, MarkerPositionReader readPosition, MarkerPointsReader readPoints, s32 limit, BaseObject* markerObject, f32 range)
{
    MarkerCandidate candidates[MAX_MARKER_CANDIDATES];
    void* objects[MAX_MARKER_CANDIDATES];
    Vec4 offset;
    s32 wanted;
    s32 i;
    // Each object's place and its distance from the camera (less its radius), sorted nearest
    // first; found clue bottles, or detached objects, sort last.
    s32 count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, kind, 0, MAX_MARKER_CANDIDATES, objects);
    MarkerCandidate* candidate;
    for (i = 0; i < count; i++) {
        candidate = &candidates[i];
        candidate->target = objects[i];
        readPosition(candidate->target, &candidate->position, &candidate->radius);
        candidate->distance = Vu0::Distance(candidate->position, g_camera->position) - candidate->radius;
    }
    HeapSortRecords(candidates, count, sizeof(MarkerCandidate), (SortCompareFn)(kind == CLASS_CLUE_BOTTLE ? CompareClueBottleCandidates : CompareMarkerCandidates));
    // A new marker may start only g_binocucomMarkerInterval (a quarter second) after the last.
    s32 mayStart = 1;
    FillMemory(self->arrowWanted, 0, sizeof(self->arrowWanted));
    if (!(g_binocucomMarkerInterval < g_gameClock.time - self->lastMarkerTime)) {
        mayStart = 0;
    }
    for (i = 0; i < count; i++) {
        candidate = &candidates[i];
        // Wanted: in state 1, among the nearest `limit`, within range and still to be dealt with.
        if (kind == CLASS_CLUE_BOTTLE) {
            GetClueBottleFound((ClueBottle*)candidate->target, &wanted);
            wanted = wanted == 0 && self->state == BINOCUCOM_STATE_LOOK && i < limit && candidate->distance < range;
        } else {
            wanted = self->state == BINOCUCOM_STATE_LOOK && IsObjectAttached((BaseObject*)candidate->target) && i < limit && candidate->distance < range;
        }
        // In view when its sphere is inside the camera's side planes.
        Camera* camera = g_camera;
        u128 ones = Vu0::Ones();
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(candidate->position), Vu0::Q(camera->position));
        u32 outside = Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), Vu0::Q(offset), ones, Vu0::ScalarAt(candidate->radius)) ^ 0xF0;
        s32 inView = outside == 0;
        // A wanted object off screen lights the arrow of the side it lies on: its heading and
        // elevation from the camera's, against the view's half width (0.45 of the zoom, times the
        // aspect) and half height.
        if (wanted && !inView) {
            f32 heading = ArctangentOfRatio(offset.y, offset.x);
            u128 flat = Vu0::Q(offset);
            f32 worldElevation = ArctangentOfRatio(offset.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(flat, flat))));
            heading = WrapAngle(heading - g_camera->targetController.yaw);
            f32 elevation = WrapAngle(worldElevation - g_camera->targetController.pitch);
            if (g_camera->zoom * (g_camera->aspectScale * 0.45f) < heading) {
                self->arrowWanted[ARROW_LEFT] = 1;
            } else if (heading < g_camera->zoom * (g_camera->aspectScale * -0.45f)) {
                self->arrowWanted[ARROW_RIGHT] = 1;
            } else if (g_camera->zoom * 0.45f < elevation) {
                self->arrowWanted[ARROW_UP] = 1;
            } else if (elevation < g_camera->zoom * -0.45f) {
                self->arrowWanted[ARROW_DOWN] = 1;
            }
        }
        // The object's marker, if it has one.
        void* effect = 0;
        s32 slot;
        for (slot = 0; slot < self->markerCount; slot++) {
            if (self->markers[slot].target == candidate->target) {
                effect = self->markers[slot].effect;
                break;
            }
        }
        if (effect != 0) {
            // One no longer wanted fades out and leaves the list.
            if (!wanted) {
                SetEffectPhase((Effect*)effect, EFFECT_PHASE_FADE_OUT);
                CopyMemory(&self->markers[slot], &self->markers[slot + 1], (self->markerCount - slot - 1) * sizeof(BinocucomMarker));
                self->markerCount--;
            }
        } else if (wanted && mayStart && inView) {
            // A wanted object in view gets a marker, fading in.
            Effect* marker = CreateEffect(MARKER_EFFECT_KIND, 0);
            if (marker != 0) {
                mayStart = 0;
                marker->vt->init(marker, &candidate->position, 1.0f, 0);
                marker->object = markerObject;
                marker->points = readPoints;
                marker->source = (BaseObject*)candidate->target;
                SetEffectPhase(marker, EFFECT_PHASE_FADE_IN);
                self->lastMarkerTime = g_gameClock.time;
                self->markers[self->markerCount].target = candidate->target;
                self->markers[self->markerCount].effect = marker;
                self->markerCount++;
            }
        }
    }
}

LINKER_REMNANT(func_00135E20);

// The position callback of the Binocucom's markers: the object's position, and a radius of 0.
void ReadMarkerTargetPosition(MarkerTarget* self, Vec4* position, f32* radius)
{
    *position = self->position;
    *radius = 0.0f;
}

LINKER_REMNANT(func_00135E40);

// The points callback of a marker's effect: its one point, the object's position, seen from the
// camera (ComputeHullSeenFromCamera); returns their count.
s32 ReadMarkerEffectPoint(MarkerTarget* self, s32 maxPoints, Vec4* points)
{
    *points = self->position;
    return ComputeHullSeenFromCamera((Vec4*)points, 1, (HullPoint*)points);
}

LINKER_REMNANT(func_00135E70);

// When markersOn changes, ends every marker (removing its effect at once and clearing the arrows'
// glow, or letting it fade out), clears the marker count, the last marker's time and the wanted
// arrows, and stores the new value.
void ReleaseBinocucomMarkers(BinocucomScreen* self, s32 markersOn, s32 removeNow)
{
    if (markersOn == self->markersOn) return;
    for (s32 i = 0; i < self->markerCount; i++) {
        if (removeNow != 0) {
            RemoveEffect(self->markers[i].effect);
            FillMemory(self->arrowGlow, 0, sizeof(self->arrowGlow));
        } else {
            SetEffectPhase(self->markers[i].effect, EFFECT_PHASE_FADE_OUT);
        }
    }
    self->markerCount = 0;
    self->lastMarkerTime = 0.0f;
    FillMemory(self->arrowWanted, 0, sizeof(self->arrowWanted));
    self->markersOn = markersOn;
}

enum {
    MARKERS_PER_KIND = 5,           // the nearest objects of each kind that get a marker
    KEYED_CLUE_BOTTLE_MARKER = 23,  // the world's keyed objects a clue bottle's marker and a
    KEYED_BREAKABLE_MARKER = 27,    // breakable's show (World::keyedObjects)
};

// Updates the Binocucom's markers: ends them all when the episode's blueprints are not usable,
// and otherwise keeps them on and updates the markers of the nearest five clue bottles and the
// nearest five breakables, at any distance.
void UpdateBinocucomMarkers(BinocucomScreen* self, PadRecord* pad)
{
    EpisodeRewardMask blueprints;
    GetEpisodeBlueprintsReward((u32*)&blueprints);
    if ((GetUsableVaultRewards() & blueprints.mask) == 0) {
        ReleaseBinocucomMarkers(self, 0, 1);
        return;
    }
    ReleaseBinocucomMarkers(self, 1, 0);
    if (self->markersOn == 1) {
        UpdateBinocucomMarkersOfKind(self, CLASS_CLUE_BOTTLE, (MarkerPositionReader)ReadMarkerTargetPosition, (MarkerPointsReader)ReadMarkerEffectPoint,
                                     MARKERS_PER_KIND, g_currentWorld->keyedObjects[KEYED_CLUE_BOTTLE_MARKER], F32_MAX);
        UpdateBinocucomMarkersOfKind(self, CLASS_PLAYER_FLAGGED_COLLIDER, (MarkerPositionReader)ReadMarkerTargetPosition, (MarkerPointsReader)ReadMarkerEffectPoint,
                                     MARKERS_PER_KIND, g_currentWorld->keyedObjects[KEYED_BREAKABLE_MARKER], F32_MAX);
    }
}

enum {
    OPTION_INVERT_AIM = 0x200,  // GameProgress::optionBits: the vertical aim inverted
    AIM_REACH = 50,             // how far the aim goes from the screen's center each way
};

// Slot 4 (handlePad) of the Binocucom screen: in state 1 eases the reticle's aim toward where the
// sticks push it and scrolls the compass with the sideways push; in state 5 it holds the aim 50
// below the center. Then it updates the markers.
void HandleBinocucomPad(BinocucomScreen* self, PadRecord* pad)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK: {
        AimVector aim;
        AimVector target;
        AimVector eased;
        // The push: the two sticks' sideways pushes added, and the left stick's vertical one
        // (flipped by the invert option), each limited to -1 .. 1.
        AimRamp activeRamp = g_binocucomAimActiveRamp;
        AimRamp idleRamp = g_binocucomAimIdleRamp;
        f32 sideways = ClampHelper::Of(pad->stickX + pad->secondStickX, -1.0f, 1.0f);
        f32 vertical = ClampHelper::Of(pad->stickY, -1.0f, 1.0f);
        if (g_saveData->optionBits & OPTION_INVERT_AIM) {
            vertical = -vertical;
        }
        // Ease the aim toward the point the push asks for, faster while a stick is pushed.
        aim.x = self->aimX;
        aim.y = self->aimY;
        aim.z = 0;
        target.x = sideways * AIM_REACH;
        target.y = vertical * AIM_REACH;
        target.z = 0;
        Vu0::Q(eased) = ApproachPointWithRamp(Vu0::Q(aim), Vu0::Q(target), g_gameClock.dt,
                                       (RampProfile*)((0.0001f < pad->stickMagnitude + pad->secondStickMagnitude) ? &activeRamp : &idleRamp), 0);
        // The compass turns with the sideways push.
        self->compassScroll += sideways * -0.08f;
        self->aimX = eased.x;
        self->aimY = eased.y;
        self->compassScroll = WrapModulo(self->compassScroll, 1.0f);
        break;
    }
    case BINOCUCOM_STATE_TURRET_SIGHT:
        self->aimY = AIM_REACH;
        break;
    }
    UpdateBinocucomMarkers(self, pad);
}
// The aim's ramps (RampProfile's first three words: its top speed, its speed at the target and the
// seconds between): 80, 50 and 0.5 while a stick is pushed, 250, 200 and 0.1 once released.
extern const AimRamp g_binocucomAimActiveRamp = { 0x4248000042A00000ULL, 0x3F000000 };
extern const AimRamp g_binocucomAimIdleRamp = { 0x43480000437A0000ULL, 0x3DCCCCCD };

enum {
    MAX_TEXT_POINTS = 0x100,
};

// Slot 3 (setTopOfStack) of the Binocucom screen: opens it as it becomes the top of the element
// stack and closes it as it stops being so (nothing when it is already so). Resumes or pauses the
// voice of its running sequence and resets the reticle's colors. Opening shows it (mode 2),
// brings the markers back as they were when it closed (when the episode's blueprints are usable)
// and, with the Computer Hacking reward, resets the text points; closing hides it (mode 0), saves
// whether the markers were on and ends them.
void SetBinocucomScreenOpen(BinocucomScreen* self, s32 open)
{
    EpisodeRewardMask blueprints;
    void* textPoints[MAX_TEXT_POINTS];
    s32 count;
    if ((open != 0) != (self->open == 0)) return;
    if (self->sequence != 0 && self->sequence->state == SEQUENCE_STATE_RUNNING) {
        if (open != 0) ResumeStreamVoice();
        else PauseStreamVoice();
    }
    self->open = open;
    self->reticlePalette = 0;
    if (open != 0) {
        self->vt->setMode(self, 2);
        GetEpisodeBlueprintsReward((u32*)&blueprints);
        if (GetUsableVaultRewards() & blueprints.mask) {
            if (GetUsableVaultRewards() & g_binocucomMarkerRewardMasks[self->savedMarkersOn]) {
                ReleaseBinocucomMarkers(self, self->savedMarkersOn, 1);
            }
        }
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_WORLD, CLASS_TEXT_POINT_OBJECT, 0, MAX_TEXT_POINTS, textPoints);
            count = ClampBelow::Of(count, MAX_TEXT_POINTS);
            for (s32 i = 0; i < count; i++) {
                ResetTextPointToHalf((TextPointObject*)textPoints[i]);
            }
        }
    } else {
        self->vt->setMode(self, 0);
        self->savedMarkersOn = self->markersOn;
        ReleaseBinocucomMarkers(self, 0, 1);
    }
}

// Slot 5 (reset) of the Binocucom screen: resets the screen element and stops its sequence.
void ResetBinocucomScreen(BinocucomScreen* self)
{
    ResetScreenElement(self);
    if (self->sequence != 0) {
        SetStepSequenceState(self->sequence, SEQUENCE_STATE_STOPPED);
    }
}

// The text box's lines: 280 wide at the font's own size, or 380 wide at 0.8 of it in state 4.
#define TEXT_WIDTH 280.0f
#define TEXT_WIDTH_CUTSCENE 380.0f
#define TEXT_SCALE_CUTSCENE 0.8f

// Slot 8 (setText) of the Binocucom screen: copies the text (empty when null or empty), wraps it
// to the text box's width, records the character index of each line break in lineBreaks and
// stamps the time the text was set (the typing starts there).
#ifdef VERSION_EU
// PAL: 16-bit text (func_eu_001E3018/001E3050), the line record at 0x408, state and textSince at
// 0x570/0x578, line breaks laid out by func_eu_0015E4A8, no line-start scan.

void SetBinocucomText(BinocucomScreen* self, const char* text)
{
    f32 scale;
    f32 width;

    if (text != 0 && GetWideStringLength(text) != 0) {
        CopyWideString(self->wideText, text);
        // Wrap it at the size it is drawn at, into the line record.
        scale = 1.0f;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) scale = TEXT_SCALE_CUTSCENE;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        width = TEXT_WIDTH;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) width = TEXT_WIDTH_CUTSCENE;
        BreakTextIntoLines(&reader, &self->lines, width);
        PopFontScale(self->font);
    } else {
        self->wideText[0] = 0;
    }
    self->textSince = g_gameClock.time;
}
#else
void SetBinocucomText(BinocucomScreen* self, const char* text)
{
    s32 index;
    s32 c;
    f32 scale;
    f32 width;

    self->lineCount = 0;
    if (text != 0 && GetStringLength(text) != 0) {
        CopyString(self->text, text);
        // Wrap it at the size it is drawn at.
        scale = 1.0f;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) scale = TEXT_SCALE_CUTSCENE;
        PushFontScale(self->font, scale, scale);
        TextReader reader(self->text, self->font);
        width = TEXT_WIDTH;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) width = TEXT_WIDTH_CUTSCENE;
        WrapTextLines(&reader, width);
        PopFontScale(self->font);
        // Note where each line ends.
        RewindTextReader(&reader);
        index = 0;
        while ((c = ReadTextChar(&reader)) != 0) {
            if (c == '\n') {
                self->lineBreaks[self->lineCount++] = index;
            }
            index++;
        }
    } else {
        self->text[0] = 0;
    }
    self->textSince = g_gameClock.time;
}
#endif

// True when the text is empty or the typing (the time since it was set times the characters per
// second) has reached its last character.
s32 IsBinocucomTextTyped(BinocucomScreen* self)
{
#ifdef VERSION_EU
    // PAL's text is 16-bit, read by a text reader of its own.
    if (self->wideText[0] == 0) {
        return 1;
    }
    PalTextReader reader(self->wideText, self->font, 0);
    s32 length = CountTextChars((TextReader*)&reader);
#else
    if (self->text[0] == 0) {
        return 1;
    }
    TextReader reader(self->text, self->font);
    s32 length = CountTextChars(&reader);
#endif
    s32 typed = (s32)((g_gameTime - self->textSince) * self->charsPerSecond);
    return typed >= length;
}

// Sets the object the current message names as its subject.
void SetBinocucomSubject(BinocucomScreen* self, BaseObject* subject) { self->subject = subject; }

// Sets the zoom a step waits for, from a percentage (a hundredth of it, limited to 0 .. 1).
void SetBinocucomTargetZoomPercent(BinocucomScreen* self, f32 percent)
{
    TargetZoomStore::Set(self, percent * 0.01f, 0.0f, 1.0f);
}

// Slot 11 (slideInTime) of the Binocucom screen: 0 in states 1, 2 and 5 (the view and the sight
// appear at once), otherwise the element's usual slide-in time.
f32 GetBinocucomSlideInTime(BinocucomScreen* self)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
    case BINOCUCOM_STATE_TURRET_SIGHT:
        return 0.0f;
    case BINOCUCOM_STATE_FRAMED_CAPTION:
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
    default:
        return GetScreenElementSlideInTime(self);
    }
}

// Slot 13 (slideOutTime), the slide-out twin of GetBinocucomSlideInTime: 0 in states 1, 2 and 5,
// otherwise the element's usual slide-out time.
f32 GetBinocucomSlideOutTime(BinocucomScreen* self)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
    case BINOCUCOM_STATE_TURRET_SIGHT:
        return 0.0f;
    case BINOCUCOM_STATE_FRAMED_CAPTION:
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
    default:
        return GetScreenElementSlideOutTime(self);
    }
}

// An alpha faded from a toward b by t, as the text box fades out (BinocucomColor::BlendChannel's
// rounding, the difference taken as an integer).
struct ByteLerp {
    static u8 Of(u8 a, u8 b, f32 t)
    {
        if (a == b) {
            return b;
        }
        if (a < b) {
            return a + (s32)(t * ((f32)(b - a) + 0.999f));
        }
        return b + (s32)((1.0f - t) * (0.999f - (f32)(b - a)));
    }
};

// A layout placed and sized, in a color, aligned to its top left.
struct PlacedLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static TextBoxLayout* Set(TextBoxLayout* l, f32 x, f32 y, f32 w, f32 h, s32 color)
    {
        Quad4 col;
        l->Pos(x, y);
        l->Size(w, h);
        col.w[0] = color;
        l->Color(Words(col));
        l->SetHorizontalAlign(TEXT_ALIGN_START);
        l->SetVerticalAlign(TEXT_ALIGN_START);
        return l;
    }
};

// The text box's place on the 640 by 492.8 screen: its top left at (180, 386.8), three lines
// high; 8 higher in state 3, and 50 to the left and 40 lower (two lines) in state 4. The button
// glyph is centered at (482, 472.8), shifted as the box, or at (532, 472.8) in state 4.
#define TEXT_BOX_LEFT 180.0f
#define TEXT_BOX_TOP (SCREEN_HEIGHT - 106.0f)
#define GLYPH_X 482.0f
#define GLYPH_X_CUTSCENE 532.0f
#define GLYPH_Y (SCREEN_HEIGHT - 20.0f)
#define TEXT_BOX_GRAY 0xFF808080            // the layouts' color: gray, opaque
#define TEXT_CURSOR "&.~ffffff|"            // a white bar, in the text's markup

// Slot 9 (draw) of the Binocucom screen, called each frame while it is not hidden
// (DrawScreenElements, after the letterbox and before the other elements, the portrait arcs among
// them). Everything goes into g_gsPacketWriter: the view or the reticle by state, then the text
// box, the text typed so far (a cursor blinking at its end) scrolled to the line being typed, and
// the pulsing button glyph.
#ifdef VERSION_EU
// PAL's own definition: the Binocucom screen's fields sit later (state 0x570, frame 0x520, color 0x580, glyph
// 0x584, bands 0x5A4); its text is 16-bit (a reader of 0xC0 bytes, func_eu_0015DCB8, and PAL's copy
// and append, func_eu_001E3050, func_eu_001E3178); the line breaks are a record of their own (0x408,
// laid out by func_eu_0015E4A8 in SetBinocucomText), copied whole and cut at the line being typed
// when the box is shorter than the Binocucom screen element (h, 0x548), as every state's box is;
// the layout has a fourth word (func_eu_001374E0), the text's layout takes the copied record in
// its first word, and the screen is PAL's 468.6 units (256 lines a field) high.
//
// The record is copied first and its address taken after, before the cut: retail sets the pointer
// from the block move's own destination register (`addiu a2,sp,0x520 ... move s5,a2`), the copy
// PRE makes of a frame address computed again after the move. That needs the first CSE to see the
// pointer's set and the walk in different paths, or it folds the walk's base into the frame
// (`addiu a0,sp,0x538`) and nothing is left for PRE. Retail's code holds no label there; the
// compiled-out assertion before the walk ends the path with its loop notes (matching/docs/toolchain/gcse.md,
// "A frame address computed after a block move").

struct PalPlacedLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static TextBoxLayout* Set(TextBoxLayout* l, f32 x, f32 y, f32 w, f32 h, s32 color, s32 lineRecord)
    {
        Quad4 col;
        l->Pos(x, y);
        l->Size(w, h);
        col.w[0] = color;
        l->Color(Words(col));
        l->SetHorizontalAlign(lineRecord);  // PAL's line record, in the US horizontal alignment's word
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
        return l;
    }
};

// State 4's box is 54 lower (US 40).

void DrawBinocucomScreen(BinocucomScreen* self)
{
    if (AreMenusClosed() == 0) {
        return;
    }
    // The view: everything in states 1 and 2, the reticle alone in state 5.
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        // The lens mask, sent by reference after the reticle, as US's.
        AddDmaRefTag(&g_gsPacketWriter, self->lensMaskQwc, self->lensMaskPacket);
        DrawBinocucomCompass(self, &g_gsPacketWriter);
        DrawBinocucomZoomGaugeAndLabels(self, &g_gsPacketWriter);
        DrawBinocucomRim(self, &g_gsPacketWriter);
        DrawBinocucomRewardOverlays(self, &g_gsPacketWriter);
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        break;
    case BINOCUCOM_STATE_TURRET_SIGHT:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        break;
    }
    // The text box, at the text's size (state 3 draws nothing without a text).
    f32 scale = 1.0f;
    if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        scale = TEXT_SCALE_CUTSCENE;
    }
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->wideText[0] == 0) {
        return;
    }
    PushFontScale(self->font, scale, scale);
    Rgba4 color = *(Rgba4*)&self->textColor;
    Rgba4 frameColor;
    if (self->frame != 0) {
        frameColor = *(Rgba4*)&self->frame->color;
    } else {
        *(u32*)&frameColor = 0;
    }
    f32 shiftY = 0.0f;
    f32 shiftX = 0.0f;
    f32 lineHeight = (f32)self->font->height * self->font->sy;
    f32 width = TEXT_WIDTH;
    f32 height = lineHeight * 3.0f;
    switch (self->state) {
    case BINOCUCOM_STATE_FRAMED_CAPTION:
        shiftY = -8.0f;
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        height = lineHeight + lineHeight;
        width = TEXT_WIDTH_CUTSCENE;
        shiftX = -50.0f;
        shiftY = 54.0f;
        break;
    }
    s32 boxColor = TEXT_BOX_GRAY;
    PalTextBoxLayout box;
    PalPlacedLayout::Set(&box, shiftX + TEXT_BOX_LEFT, shiftY + TEXT_BOX_TOP, width, height, boxColor, 0);
    // Faded out as far as the speakers' portrait windows are not yet blended in.
    f32 fade = 1.0f;
    if (g_leftArcElement.target != 0) {
        fade = g_leftArcElement.blend <? fade;
    }
    if (g_rightArcElement.target != 0) {
        fade = g_rightArcElement.blend <? fade;
    }
    if (fade < 1.0f) {
        u8 alpha = ByteLerp::Of(0, color.a, fade);
        Rgba4 faded = color;
        faded.a = alpha;
        color = faded;
        alpha = ByteLerp::Of(0, frameColor.a, fade);
        Rgba4 fadedFrame = frameColor;
        fadedFrame.a = alpha;
        frameColor = fadedFrame;
    }
    // State 3 frames the box.
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->frame != 0) {
        FrameStyle* style = self->frame;
        Rgba4 saved = *(Rgba4*)&style->color;
        *(Rgba4*)&style->color = frameColor;
        StyleDrawer::Draw(self->frame, &box, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = saved;
    }
    // The text typed so far, scrolling up a line as each new line is typed, with a cursor at its
    // end (blinking once all is typed).
    if (self->wideText[0] != 0) {
        PalTextReader all(self->wideText, self->font, 0);
        s32 total = CountTextChars((TextReader*)&all);
        s32 shown = (s32)((g_gameClock.time - self->textSince) * self->charsPerSecond);
        u16 text[0x200];
        PalTextLines lines = self->lines;
        if (!(shown < total)) {
            shown = total;
        }
        f32 lineTyped = 0.0f;
        CopyWideString(text, (const char*)self->wideText);
        PalTextReader typed(text, self->font, 0);
        SeekTextReader((TextReader*)&typed, shown);
        if (height < self->h) {
            s32 typedLength = GetTextReaderLength(&typed);
            PalTextLines* p = &lines;
            // The walk reads at most the record's 32 lines. Retail's code keeps the compiled-out
            // macro's loop notes (matching/docs/toolchain/gcse.md, "A frame address computed after a block move").
            ASSERT(p->count <= 32);
            s32 i = 1;
            for (s32* start = &p->lines[1].start; i < lines.count; i++, start += 2) {
                if (typedLength < *start) {
                    lines.count = i;
                    lines.height = (f32)i * ((f32)self->font->height * self->font->sy);
                    break;
                }
            }
            s32 row = lines.count;
            if (row > 0 && row < self->lines.count) {
                f32 start = (f32)self->lines.lines[row - 1].start / self->charsPerSecond;
                f32 end = (f32)self->lines.lines[row].start / self->charsPerSecond;
                lineTyped = ((g_gameClock.time - self->textSince) - start) / (end - start);
            }
        }
        s32 cursor;
        if (shown < total) {
            cursor = 1;
        } else {
            cursor = (s32)(g_gameClock.time * 4.0f) & 1;
        }
        if (cursor != 0) {
            AppendStringToWide(text, (const u8*)TEXT_CURSOR);
        }
        f32 textHeight = ((f32)lines.count + lineTyped) * ((f32)self->font->height * self->font->sy);
        PalTextBoxLayout layout;
        f32 noScroll = 0.0f;
        PalPlacedLayout::Set(&layout, shiftX + TEXT_BOX_LEFT, (shiftY + TEXT_BOX_TOP) - (noScroll >? (textHeight - height)),
                                   width, textHeight, *(s32*)&color, (s32)&lines);
        DrawWrappedAlignedText(&typed, &layout, &box, &g_gsPacketWriter);
    }
    PopFontScale(self->font);
    // The button glyph, pulsing in size.
    if (self->buttonGlyph != 0) {
        char glyph[2] = { self->buttonGlyph, 0 };
        f32 pulse = Cosine(WrapAngle(g_gameTime * 10.0f)) * 0.5f + 0.5f;
        f32 size = (1.0f - pulse) * 0.3f + pulse * 0.4f;
        Font* font = GetFontById(1);
        f32 x;
        f32 y;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            x = GLYPH_X_CUTSCENE;
            y = GLYPH_Y;
        } else {
            x = shiftX + GLYPH_X;
            y = shiftY + GLYPH_Y;
        }
        PushFontScale(font, size, size);
        s32 glyphColor = TEXT_BOX_GRAY;
        PalTextBoxLayout at;
        PalTextBoxLayout* l = (PalTextBoxLayout*)PalPlacedLayout::Set(&at, x, y, 0.0f, 0.0f, glyphColor, 0);
        l->verticalAlign = TEXT_ALIGN_CENTER;
        l->palVerticalAlign = TEXT_ALIGN_CENTER;
        DrawFontString(font, glyph, (TextBoxLayout*)l, 0, &g_gsPacketWriter);
        PopFontScale(font);
    }
}
#else
void DrawBinocucomScreen(BinocucomScreen* self)
{
    if (AreMenusClosed() == 0) {
        return;
    }
    // The view: everything in states 1 and 2, the reticle alone in state 5.
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        // The lens mask, the packet SetupBinocucomScreen built once, sent by reference: after the
        // reticle, so the darkened bands lie over any part of it that reaches them.
        AddDmaRefTag(&g_gsPacketWriter, self->lensMaskQwc, self->lensMaskPacket);
        DrawBinocucomCompass(self, &g_gsPacketWriter);
        DrawBinocucomZoomGaugeAndLabels(self, &g_gsPacketWriter);
        DrawBinocucomRim(self, &g_gsPacketWriter);
        DrawBinocucomRewardOverlays(self, &g_gsPacketWriter);
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        break;
    case BINOCUCOM_STATE_TURRET_SIGHT:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        break;
    }
    // The text box, at the text's size (state 3 draws nothing without a text).
    f32 scale = 1.0f;
    if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        scale = TEXT_SCALE_CUTSCENE;
    }
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->text[0] == 0) {
        return;
    }
    PushFontScale(self->font, scale, scale);
    Rgba4 color = *(Rgba4*)&self->textColor;
    Rgba4 frameColor;
    if (self->frame != 0) {
        frameColor = *(Rgba4*)&self->frame->color;
    } else {
        *(u32*)&frameColor = 0;
    }
    f32 shiftY = 0.0f;
    f32 shiftX = 0.0f;
    f32 lineHeight = (f32)self->font->height * self->font->sy;
    f32 width = TEXT_WIDTH;
    f32 height = lineHeight * 3.0f;
    switch (self->state) {
    case BINOCUCOM_STATE_FRAMED_CAPTION:
        shiftY = -8.0f;
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        height = lineHeight + lineHeight;
        width = TEXT_WIDTH_CUTSCENE;
        shiftX = -50.0f;
        shiftY = 40.0f;
        break;
    }
    s32 boxColor = TEXT_BOX_GRAY;
    TextBoxLayout box;
    PlacedLayout::Set(&box, shiftX + TEXT_BOX_LEFT, shiftY + TEXT_BOX_TOP, width, height, boxColor);
    // Faded out as far as the speakers' portrait windows are not yet blended in.
    f32 fade = 1.0f;
    if (g_leftArcElement.target != 0) {
        fade = g_leftArcElement.blend <? fade;
    }
    if (g_rightArcElement.target != 0) {
        fade = g_rightArcElement.blend <? fade;
    }
    if (fade < 1.0f) {
        u8 alpha = ByteLerp::Of(0, color.a, fade);
        Rgba4 faded = color;
        faded.a = alpha;
        color = faded;
        alpha = ByteLerp::Of(0, frameColor.a, fade);
        Rgba4 fadedFrame = frameColor;
        fadedFrame.a = alpha;
        frameColor = fadedFrame;
    }
    // State 3 frames the box, in the faded frame color.
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->frame != 0) {
        FrameStyle* style = self->frame;
        Rgba4 saved = *(Rgba4*)&style->color;
        *(Rgba4*)&style->color = frameColor;
        StyleDrawer::Draw(self->frame, &box, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = saved;
    }
    // The text typed so far: its first `typed` characters, the time since it was set times the
    // characters per second.
    if (self->text[0] != 0) {
        TextReader whole(self->text, self->font);
        s32 length = CountTextChars(&whole);
        s32 typed = (s32)((g_gameClock.time - self->textSince) * self->charsPerSecond);
        if (!(typed < length)) {
            typed = length;
        }
        // The line being typed, and how far its typing has gone (0 to 1), which scrolls the text
        // up smoothly as the line fills.
        s32 line;
        for (line = 0; line < self->lineCount; line++) {
            if (typed < self->lineBreaks[line]) {
                break;
            }
        }
        f32 lineTyped;
        if (line > 0 && line < self->lineCount) {
            f32 start = (f32)self->lineBreaks[line - 1] / self->charsPerSecond;
            f32 end = (f32)self->lineBreaks[line] / self->charsPerSecond;
            lineTyped = ((g_gameClock.time - self->textSince) - start) / (end - start);
        } else {
            lineTyped = 0.0f;
        }
        // A copy cut at the typed length, the cursor appended: shown while typing, and blinking
        // four times a second once all is typed.
        char text[0x200];
        CopyString(text, self->text);
        line++;     // the lines shown: those typed and the one being typed
        TextReader reader(text, self->font);
        SeekTextReader(&reader, typed);
        s32 cursor;
        if (typed < length) {
            cursor = 1;
        } else {
            cursor = (s32)(g_gameClock.time * 4.0f) & 1;
        }
        if (cursor != 0) {
            AppendString(text, TEXT_CURSOR);
        }
        // Drawn as tall as the lines typed so far, its bottom kept in the box once it is taller,
        // and clipped to the box.
        f32 textHeight = ((f32)line + lineTyped) * ((f32)self->font->height * self->font->sy);
        TextBoxLayout layout;
        f32 noScroll = 0.0f;
        PlacedLayout::Set(&layout, shiftX + TEXT_BOX_LEFT, (shiftY + TEXT_BOX_TOP) - (noScroll >? (textHeight - height)), width, textHeight,
                          *(s32*)&color);
        DrawAlignedText(&reader, &layout, (Vec4U*)&box, &g_gsPacketWriter);
    }
    PopFontScale(self->font);
    // The glyph of the button a step waits for, its size pulsing between 0.3 and 0.4 (a cosine
    // of the time, 10 radians a second).
    if (self->buttonGlyph != 0) {
        char glyph[2] = { self->buttonGlyph, 0 };
        f32 pulse = Cosine(WrapAngle(g_gameTime * 10.0f)) * 0.5f + 0.5f;
        f32 size = (1.0f - pulse) * 0.3f + pulse * 0.4f;
        Font* font = GetFontById(1);
        f32 x;
        f32 y;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            x = GLYPH_X_CUTSCENE;
            y = GLYPH_Y;
        } else {
            x = shiftX + GLYPH_X;
            y = shiftY + GLYPH_Y;
        }
        PushFontScale(font, size, size);
        s32 glyphColor = TEXT_BOX_GRAY;
        TextBoxLayout at;
        TextBoxLayout* layout = PlacedLayout::Set(&at, x, y, 0.0f, 0.0f, glyphColor);
        layout->horizontalAlign = TEXT_ALIGN_CENTER;
        layout->verticalAlign = TEXT_ALIGN_CENTER;
        DrawFontString(font, glyph, layout, 0, &g_gsPacketWriter);
        PopFontScale(font);
    }
}
#endif

// The reticle's resting center: the middle of the screen across, and 180.4 down, 66 above the
// screen's middle.
#define RETICLE_CENTER_Y (SCREEN_HEIGHT / 2 - 66.0f)

// The reticle's center on screen: its resting center plus the aim.
void GetBinocucomReticleCenter(BinocucomScreen* self, f32* x, f32* y)
{
    *x = self->aimX + SCREEN_CENTER_X;
    *y = self->aimY + RETICLE_CENTER_Y;
}

// Slot 6 (pushed) of the Binocucom screen: with a step sequence, takes the state that shows the
// sequence's text as its mode (step_sequence.h) asks and starts the sequence running; without one
// Sly looks through the Binocucom.
void StartBinocucomScreen(BinocucomScreen* self)
{
    if (self->sequence != 0) {
        switch (self->sequence->mode) {
        case SEQUENCE_MODE_CONVERSATION:
            SetBinocucomState(self, BINOCUCOM_STATE_CONVERSATION);
            break;
        case SEQUENCE_MODE_FRAMED_CAPTION:
            SetBinocucomState(self, BINOCUCOM_STATE_FRAMED_CAPTION);
            break;
        case SEQUENCE_MODE_CUTSCENE:
            SetBinocucomState(self, BINOCUCOM_STATE_CUTSCENE_CAPTION);
            break;
        }
        SetStepSequenceState(self->sequence, SEQUENCE_STATE_RUNNING);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_LOOK);
    }
}

// Slot 7 (popped) of the Binocucom screen, after StartBinocucomScreen: closes the sequence (whose
// end then turns the screen off), or turns the screen off when it has none.
void EndBinocucomScreen(BinocucomScreen* self)
{
    if (self->sequence != 0) {
        SetStepSequenceState(self->sequence, SEQUENCE_STATE_CLOSING);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_OFF);
    }
}

// The text layout's setters (text_box_layout.h), which PlacedLayout calls: inline functions of the
// header the `#pragma implementation` at the top names, written out here at the end of the file.
inline void TextBoxLayout::Pos(f32 x_, f32 y_)
{
    x = x_;
    y = y_;
}

// Sets the layout's size.
inline void TextBoxLayout::Size(f32 w_, f32 h_)
{
    w = w_;
    h = h_;
}

// Sets the layout's color from a word.
inline void TextBoxLayout::Color(s32* value)
{
    color = *(LayoutRgba*)value;
}

inline void TextBoxLayout::SetHorizontalAlign(s32 value) { horizontalAlign = value; }

// Sets the layout's vertical alignment.
inline void TextBoxLayout::SetVerticalAlign(s32 value)
{
    verticalAlign = value;
}

#ifdef VERSION_EU
// Only in PAL: sets the vertical alignment of PAL's text layout, the word it adds at 0x1C
// (text_box_layout.h). Inline, as the layout's setters are: retail has it after them, past the
// file's static initializer, where GCC writes out the inline functions a file still calls
// (its callers come before it, so none can inline it).
inline void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 v)
{
    ((PalTextBoxLayout*)self)->palVerticalAlign = v;
}
#endif
