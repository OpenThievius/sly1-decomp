// SPDX-License-Identifier: CC0-1.0
// The Binocucom's screen element, g_binocucomScreen (BinocucomScreen, include/screen_element.h):
// the view Sly raises with L1/R1 (the darkened bands around two fused eyepieces along notched
// edges, the rim, the reticle, the compass, the zoom gauge, the vault rewards' markers and
// labels), the text box the step sequences' conversations type their messages into, and the
// turret sight's reticle. At its end, the text layout's setters (text_box_layout.h).
#include "common.h"
#include "game_clock.h"
#include "asm_func.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/object_gatherer.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/text_format.h"

#include "list_iter.h"
#pragma implementation "text_box_layout.h"
#include "text_box_layout.h"
#include "font_frame.h"
#include "screen_element.h"
#include "step_sequence.h"
#include "packet_writer.h"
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
#include "globals.h"
#include "functions/effect.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/warp_menu.h"

// value(u) = constant + u * (linear + u * quadratic), u running 0 to 1 across the screen.
struct Parabola {
    f32 constant;
    f32 linear;
    f32 quadratic;
    f32 unused;
} __attribute__((aligned(16)));

// An edge of the Binocucom's view (or of the reticle's brackets) sampled at `steps` steps across
// the screen: a parabola with a straight V-shaped notch at its middle, where the two eyepieces
// meet (InitNotchedEdge, EvaluateNotchedEdge).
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

// The head of a MarkerCandidate, as the sort comparators read it.
struct MarkerCandidateKey {
    void* target;
    f32 distance;
};

struct TextReaderStorage {
    u8 bytes[0xB0];
};

struct __attribute__((packed)) CaptionAnnounceTail { u8 pad0[0x464]; s32 v; };

// The vault-reward bit of the current episode's blueprints (GetEpisodeBlueprintsReward).
struct EpisodeRewardMask { s32 mask; };

// A RampProfile's first three words, its two speeds read as one doubleword.
struct AimRamp { u64 speeds __attribute__((packed)); u32 rampTime; };
struct __attribute__((aligned(16))) AimVector { f32 x, y, z, w; };

struct __attribute__((aligned(16))) MarkerPosition { s32 x, y, z, w; };
// A clue bottle or breakable as the marker callbacks read it: its position at 0x140.
struct MarkerTarget { char pad[0x140]; MarkerPosition position; };

// An object a marker may be kept for: the object, its distance from the camera less its radius,
// and its position.
struct MarkerCandidate {
    void* target;           // 0x00
    f32 distance;           // 0x04
    f32 radius;             // 0x08
    u8 pad0C[4];
    MarkerPosition position; // 0x10
};

struct AnimationPlayerGroup { u8 pad0[0x6C]; ObjectList players; };

typedef s32 (*SortCompareFn)(void* a, void* b);

extern u8 func_00135E20[];
extern u8 func_00135E40[];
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

// A colour as the GS takes it, one byte a channel.
struct BinocucomColor
{
    u8 r;
    u8 g;
    u8 b;
    u8 a;
    BinocucomColor() {}
    BinocucomColor(const BinocucomColor& other) { *this = other; }
    BinocucomColor(u8 r_, u8 g_, u8 b_, u8 a_) : r(r_), g(g_), b(b_), a(a_) {}
};

// A blend of two colours, channel by channel, rounding toward the second.
struct RimColorMix
{
    static s32 Channel(s32 a, s32 b, f32 t)
    {
        if (a == b)
        {
            return b;
        }
        if (a < b)
        {
            return a + (s32)(t * ((f32)b + 0.999f - (f32)a));
        }
        return b + (s32)((1.0f - t) * ((f32)a + 0.999f - (f32)b));
    }

    static BinocucomColor Mix(BinocucomColor a, BinocucomColor b, f32 t)
    {
        BinocucomColor c;
        c.r = Channel(a.r, b.r, t);
        c.g = Channel(a.g, b.g, t);
        c.b = Channel(a.b, b.b, t);
        c.a = Channel(a.a, b.a, t);
        return c;
    }
};

// The drawing helpers: the colour blend, a cosine wave along x, and screen coordinates to the GS's
// (12.4 fixed point, the screen at 1728 by 1936, y squeezed to 448 lines).
struct ScreenMath {
    static s32 LerpU8(s32 a, s32 b, f32 t)
    {
        if (a == b) {
            return b;
        }
        if (a < b) {
            return a + (s32)(t * ((f32)b + 0.999f - (f32)a));
        }
        return b + (s32)((1.0f - t) * ((f32)a + 0.999f - (f32)b));
    }

    static BinocucomColor Lerp(BinocucomColor a, BinocucomColor b, f32 t)
    {
        BinocucomColor r;
        r.r = LerpU8(a.r, b.r, t);
        r.g = LerpU8(a.g, b.g, t);
        r.b = LerpU8(a.b, b.b, t);
        r.a = LerpU8(a.a, b.a, t);
        return r;
    }

    static f32 Wave(f32 x, f32 period, f32 phase)
    {
        return Cosine(phase + (x / period) * 2.0f * 3.1415927f);
    }

    static s32 ScreenX(f32 x)
    {
        return (s32)((x + 1728.0f) * 16.0f);
    }

    static s32 ScreenY(f32 y)
    {
        return (s32)((y * 0.45454547f + 1936.0f) * 16.0f);
    }
};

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

// The file's .data, in retail's order from 0x261090. The colours and the two frame styles are
// built by the static initialiser (ConstructBinocucomStatics); their bytes are zero until then.
s32 g_binocucomStickLabelOffset[4] = { 75, 0, 0, 0 };
f32 g_binocucomTopEdgeParabola[4] = { 80.0f, -288.0f, 288.0f, 0.0f };
f32 g_binocucomBottomEdgeParabola[4] = { 280.800018f, 376.0f, -376.0f, 0.0f };
f32 g_binocucomReticleParabola[4] = { -8.0f, -40.0f, 40.0f, 0.0f };
BinocucomColor g_binocucomMaskColor(0x00, 0x00, 0x00, 0x80);
BinocucomColor g_binocucomBlue(0x00, 0x52, 0x7E, 0x80);
BinocucomColor g_binocucomDarkBlue(0x19, 0x1E, 0x6E, 0x80);
BinocucomColor g_binocucomReticleOrange(0x7E, 0x28, 0x0A, 0x80);
BinocucomColor g_binocucomReticleDarkRed(0x50, 0x28, 0x28, 0x80);
BinocucomColor g_binocucomReticleYellow(0xF0, 0xF0, 0x00, 0x80);
BinocucomColor g_binocucomReticleDarkYellow(0x28, 0x28, 0x00, 0x80);
BinocucomColor g_binocucomReticleWhite(0xFF, 0xFF, 0xFF, 0x80);
BinocucomColor g_binocucomReticleLightGrey(0xE6, 0xE6, 0xE6, 0x80);
BinocucomColor D_00261118(0x2F, 0x72, 0x3E, 0x80);
s32 g_binocucomMarkerRewardMasks[2] = { -268435456, -268435456 };
// The eight compass points, read by SetupBinocucomScreen and DrawBinocucomCompass.
const char* g_binocucomCompassPoints[8] = { "N", "NW", "W", "SW", "S", "SE", "E", "NE" };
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

// Sets up a notched edge of `steps` steps across the screen from a parabola: the notch is
// notchWidth of the screen wide (half of it, in whole steps, on each side of the middle step
// steps / 2), and its tip is the parabola's middle value plus notchDepth (down the screen when
// positive):
//   notchHalfWidth = (s32)(notchWidth * steps) >> 1
//   notchStart, notchEnd = steps / 2 -+ notchHalfWidth
//   notchEndValue = parabola(notchStart / steps), notchTipValue = parabola(0.5) + notchDepth
void InitNotchedEdge(NotchedEdge* edge, const Parabola* parabola, f32 notchWidth, f32 notchDepth, s32 steps)
{
    f32 stepCount = (f32)steps;
    f32 stepWidth = 1.0f / stepCount;
    s32 middle = steps / 2;
    s32 halfWidth;
    s32 start;
    f32 u;

    edge->parabola = *parabola;
    edge->steps = stepCount;
    edge->notchMiddle = middle;
    halfWidth = (s32)(notchWidth / stepWidth) >> 1;
    edge->notchEnd = middle + halfWidth;
    edge->notchHalfWidth = (f32)halfWidth;
    start = middle - halfWidth;
    edge->notchStart = start;
    u = (f32)start / stepCount;
    edge->notchEndValue = parabola->constant + u * (parabola->linear + u * parabola->quadratic);
    edge->notchTipValue = parabola->constant + 0.5f * (parabola->linear + 0.5f * parabola->quadratic) + notchDepth;
}

// The edge's value at a step:
//   outside the notch (step < notchStart or step > notchEnd): parabola(step / steps)
//   at its ends: notchEndValue
//   inside it: a straight line from notchEndValue down to notchTipValue at notchMiddle and back
f32 EvaluateNotchedEdge(const NotchedEdge* edge, s32 step)
{
    if (step < edge->notchStart || edge->notchEnd < step) {
        f32 u = (f32)step / edge->steps;
        return edge->parabola.constant + u * (edge->parabola.linear + u * edge->parabola.quadratic);
    }
    if (step == edge->notchStart || step == edge->notchEnd) {
        return edge->notchEndValue;
    }
    if (step < edge->notchMiddle) {
        f32 t = (f32)(step - edge->notchStart) / edge->notchHalfWidth;
        return (1.0f - t) * edge->notchEndValue + t * edge->notchTipValue;
    }
    if (edge->notchMiddle < step) {
        f32 t = (f32)(step - edge->notchMiddle) / edge->notchHalfWidth;
        return (1.0f - t) * edge->notchTipValue + t * edge->notchEndValue;
    }
    return edge->notchTipValue;
}

// Slot 0 (init) of the Binocucom screen: full-screen size (640 by 492.8), typing speed 15
// characters a second and text colour 0x80FFFFFF, then the screen element init.
void InitBinocucomScreen(BinocucomScreen* self, s32 index)
{
    self->w = 640.0f;
    self->h = 492.800018f;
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
// the GS packet of the darkened bands above and below the eyepieces.
void SetupBinocucomScreen(BinocucomScreen* self)
{
    // The compass's smaller clone of the font, the text's, and the frame style when its font is
    // loaded.
    SetupScreenElementText(self);
    ClearBinocucomScreen(self);
    f32 sy = 0.8f;
    Font* small = self->font->Clone(0.7f, sy);
    self->compassFont = small;
    small->useTestWord = 1;
    small->testWord = 0x3F001;
    self->font = self->font->Clone(0.75f, sy);
    if (IsFontLoaded(2) != 0) {
        self->frame = &g_binocucomTextFrameStyle;
        self->frame->font = GetFontById(2);
    }
    g_binocucomCompassLabelWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[0]);
    for (u32 i = 1; i < 8; i++) {
        // The widest compass point sets the compass's label width.
        g_binocucomCompassLabelWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[i]) >? g_binocucomCompassLabelWidth;
    }
    self->state = -1;
    self->sequence = 0;
    SetBinocucomState(self, BINOCUCOM_STATE_OFF);
    // The GS packet of the darkened bands, in the mask colour: one from the top of the screen down
    // to the top notched edge, one from the bottom up to the bottom notched edge.
    PushBackMemoryMark();
    f32 step = 1.0f / 24.0f;
    PacketWriter gs;
    InitGifPacket(&gs);
    UsePacketBufferMemory(&gs, 0x800, AllocateBackMemory(0x8000));
    BeginGifTag(&gs, 0, 3, 0x1EE);
    AddGifRegisterWrite(&gs, 0x47, 0x70000);
    AddGifRegisterWrite(&gs, 0x42, 0x44);
    BinocucomColor c = g_binocucomMaskColor;
    c.a = 0x60;
    AddGifRgbaEntry(&gs, *(u32*)&c);
    BeginGifTag(&gs, 0x44, 1, 4);
    InitNotchedEdge(&g_binocucomTopEdge, (const Parabola*)g_binocucomTopEdgeParabola, 0.171875f, 40.0f, 0x18);
    InitNotchedEdge(&g_binocucomBottomEdge, (const Parabola*)g_binocucomBottomEdgeParabola, 0.171875f, -60.0f, 0x18);
    InitNotchedEdge(&g_binocucomReticleEdge, (const Parabola*)g_binocucomReticleParabola, 0.2857143f, 8.0f, 0x18);
    s32 i;
    f32 t;
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x7900, 0x0FFFFFF0, 0);
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x7B45, 0x0FFFFFF0, 0);
    for (t = step, i = 1; i < 24; i++) {
        f32 u = t * 640.0f;
        f32 y = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        t += step;
        s32 x = (s32)((u + 1728.0f) * 16.0f);
        AddGifXyzfEntry(&gs, x, 0x7900, 0x0FFFFFF0, 0);
        AddGifXyzfEntry(&gs, x, (s32)((y * 0.45454547f + 1936.0f) * 16.0f), 0x0FFFFFF0, 0);
    }
    AddGifXyzfEntry(&gs, 0x9400, 0x7900, 0x0FFFFFF0, 0);
    AddGifXyzfEntry(&gs, 0x9400, 0x7B45, 0x0FFFFFF0, 0);
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x8700, 0x0FFFFFF0, 0);
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x80FA, 0x0FFFFFF0, 0);
    t = 1.0f / 24.0f;
    for (i = 1; i < 24; i++) {
        f32 u = t * 640.0f;
        f32 y = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        t += step;
        s32 x = (s32)((u + 1728.0f) * 16.0f);
        AddGifXyzfEntry(&gs, x, 0x8700, 0x0FFFFFF0, 0);
        AddGifXyzfEntry(&gs, x, (s32)((y * 0.45454547f + 1936.0f) * 16.0f), 0x0FFFFFF0, 0);
    }
    AddGifXyzfEntry(&gs, 0x9400, 0x8700, 0x0FFFFFF0, 0);
    AddGifXyzfEntry(&gs, 0x9400, 0x80FA, 0x0FFFFFF0, 0);
    DetachPacketBufferCopy(&gs, &self->lensMaskQwc, 0, &self->lensMaskPacket, 0x15);
    PopBackMemoryMark();
}

// The compass's font.
struct CompassFont {
    static Font* Of(BinocucomScreen* self) { return self->compassFont; }
};

// Draws the Binocucom's compass at the top of the screen: a dark backdrop, a row of eleven
// scrolling tick marks (shifted by compassScroll), and the names of the three compass points
// nearest the camera's heading (eight points, 45 degrees apart) side by side, the middle one
// coloured by how well centred it is.
void DrawBinocucomCompass(BinocucomScreen* self, PacketWriter* gs)
{
    TextBoxLayout L;
    s32 i;
    f32 left = 273.0f;
    f32 bottom = 42.181820f;
    f32 top = 8.0f;
    f32 span = 94.0f;
    f32 step = 0.1f;
    f32 tick = 7.52000046f;

    // The compass's backdrop: a dark sprite and a triangle pointing down at its middle.
    BeginGifTag(gs, 0x46, 6, 0x441EEE);
    AddGifRegisterWrite(gs, 0x47, 0x31001);
    AddGifRegisterWrite(gs, 0x42, 0x5A);
    AddGifRegisterWrite(gs, 0x40, 0x120003016E0111);
    AddGifRgbaEntry(gs, 0);
    AddGifXyzfEntry(gs, 0x7D10, 0x793A, 0, 0);
    AddGifXyzfEntry(gs, 0x82F0, 0x7A32, 0, 0);
    BeginGifTag(gs, 0x43, 4, 0x4441);
    AddGifRgbaEntry(gs, 0x80000000);
    AddGifXyzfEntry(gs, 0x7D10, 0x793A, 0, 0);
    AddGifXyzfEntry(gs, 0x82F0, 0x793A, 0, 0);
    AddGifXyzfEntry(gs, 0x8000, 0x7A32, 0, 0);
    BeginGifTag(gs, 0, 3, 0x1EE);
    AddGifRegisterWrite(gs, 0x47, 0x3F001);
    AddGifRegisterWrite(gs, 0x42, 0x44);
    AddGifRgbaEntry(gs, *(u32*)&g_binocucomDarkBlue);
    BeginGifTag(gs, 0x84, 1, 4);

    // Eleven tick marks, scrolled by compassScroll.
    for (i = 0; i < 11; i++) {
        f32 x = left + ((f32)i - self->compassScroll) * step * span;
        s32 tickLeft = ScreenMath::ScreenX(x);
        x += tick;
        AddGifXyzfNoDrawEntry(gs, tickLeft, ScreenMath::ScreenY(top), 0, 0);
        s32 tickRight = ScreenMath::ScreenX(x);
        AddGifXyzfNoDrawEntry(gs, tickRight, ScreenMath::ScreenY(top), 0, 0);
        s32 y = ScreenMath::ScreenY(bottom);
        AddGifXyzfEntry(gs, tickLeft, y, 0, 0);
        AddGifXyzfEntry(gs, tickRight, y, 0, 0);
    }

    // The three compass points around the camera's heading, sliding with it; the middle one
    // brightens as it comes to the centre.
    s32 grey = 0xFF808080;
    f32 half = 0.5f;
    f32 row = 6.0f;
    f32 heading = WrapModulo(g_camera->targetController.yaw + 0.39269909f, 6.2831855f);
    f32 slotWidth = g_binocucomCompassLabelWidth + 4.0f;
    s32 cur = (s32)(heading / 0.78539819f);
    s32 prev = (cur + 7) & 7;
    s32 next = (cur + 1) & 7;
    f32 frac = WrapModulo(heading, 0.78539819f) / 0.78539819f;
    Font* font;
    f32 wCur = MeasureFontString(CompassFont::Of(self), g_binocucomCompassPoints[cur]);
    f32 off = frac * slotWidth;
    f32 wPrev = MeasureFontString(CompassFont::Of(self), g_binocucomCompassPoints[prev]);
    f32 wNext = MeasureFontString(CompassFont::Of(self), g_binocucomCompassPoints[next]);
    f32 hPrev = (slotWidth - wPrev) * half;
    f32 hCur = (slotWidth - wCur) * half;
    f32 hNext = (slotWidth - wNext) * half;
    f32 xCur = 320.0f - (off - hCur);
    f32 xPrev = (320.0f - slotWidth) - (off - hPrev);
    f32 xNext = (slotWidth + 320.0f) - (off - hNext);

    L.Pos(0.0f, 0.0f);
    L.Size(640.0f, 492.800018f);
    {
        Quad4 col;
        col.w[0] = grey;
        L.Color(col.w);
    }
    L.SetHorizontalAlign(TEXT_ALIGN_START);
    L.SetVerticalAlign(TEXT_ALIGN_START);

    font = CompassFont::Of(self);
    L.h = (f32)font->height * font->sy;
    L.w = g_binocucomCompassLabelWidth;
    *(BinocucomColor*)&L.color = BinocucomColor(g_binocucomBlue);
    L.x = xPrev;
    L.y = row;
    DrawFontString(CompassFont::Of(self), g_binocucomCompassPoints[prev], &L, 0, gs);
    L.x = xNext;
    L.y = row;
    DrawFontString(CompassFont::Of(self), g_binocucomCompassPoints[next], &L, 0, gs);

    {
        Parabola fadeCurve = { 0.0f, 4.0f, -4.0f };
        f32 t = fadeCurve.constant + frac * (fadeCurve.linear + frac * fadeCurve.quadratic);
        *(BinocucomColor*)&L.color = RimColorMix::Mix(g_binocucomBlue, BinocucomColor(0x32, 0x84, 0xB0, 0x80), t);
    }
    L.x = xCur;
    L.y = row;
    DrawFontString(CompassFont::Of(self), g_binocucomCompassPoints[cur], &L, 0, gs);

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x40, 0xDF0000027F0000);
}

extern const char g_characterFormat[8] = "%c";
extern const char g_moveLabel[8] = "Move";
extern const char g_zoomLabel[8] = "Zoom";

// A text layout over the whole screen, aligned to the top left, in a given colour.
struct ScreenLayout {
    static void Reset(TextBoxLayout* l, s32 color)
    {
        l->Pos(0.0f, 0.0f);
        l->Size(640.0f, 492.800018f);
        s32 c = color;
        l->Color(&c);
        l->SetHorizontalAlign(TEXT_ALIGN_START);
        l->SetVerticalAlign(TEXT_ALIGN_START);
    }

    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    // The same in grey, the colour in a 16-byte local (DrawBinocucomPointLabels).
    static void Reset(TextBoxLayout* l)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(640.0f, 492.800018f);
        col.w[0] = 0xFF808080;
        l->Color(Words(col));
        l->SetHorizontalAlign(TEXT_ALIGN_START);
        l->SetVerticalAlign(TEXT_ALIGN_START);
    }
};

// The Binocucom's zoom gauge: eight bands lit up to the camera's zoom; and in state 1 the two
// stick glyphs (larger while pushed) with "Move" and "Zoom" beside them, its controls.
// The band's step, the gauge's top and the half are variables of the loop body: a variable has a
// life, so loop.c moves its constant out with the literals', and with every saved float register
// taken by the literals used more often, reload forms the three again in the loop
// (docs/toolchain/loops.md, "Named constants that lose their registers").
void DrawBinocucomZoomGaugeAndLabels(BinocucomScreen* self, PacketWriter* gs)
{
    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x47, 0x31001);
    AddGifRegisterWrite(gs, 0x42, 0x44);
    BeginGifTag(gs, 0x84, 5, 0x44441);
    // The zoom gauge: eight bands narrowing upward, lit up to the camera's zoom.
    for (s32 i = 0; i < 8; i++) {
        f32 zoom = g_camera->targetController.zoomFraction;
        const BinocucomColor* const lit = &g_binocucomBlue;
        const BinocucomColor* const dim = &g_binocucomDarkBlue;
        f32 step = 1.0f / 15.0f;
        f32 top = 372.800018f;
        f32 half = 0.5f;
        f32 lo = (f32)i * (1.0f / 9.0f);
        f32 hi = lo + step;
        f32 x0 = (1.0f - lo) * 55.0f - 9.0f;
        f32 x1 = ((1.0f - hi) * 55.0f + 1.0f) - 9.0f;
        f32 y0 = top - lo * 60.0f;
        f32 y1 = top - hi * 60.0f;
        BinocucomColor c = (lo + hi) * half <= zoom ? *lit : *dim;
        AddGifRgbaEntry(gs, *(u32*)&c);
        s32 sx0 = ScreenMath::ScreenX(320.0f - x0);
        s32 sy0 = ScreenMath::ScreenY(y0);
        AddGifXyzfNoDrawEntry(gs, sx0, sy0, 0, 0);
        AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(x0 + 320.0f), sy0, 0, 0);
        s32 sy1 = ScreenMath::ScreenY(y1);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(320.0f - x1), sy1, 0, 0);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(x1 + 320.0f), sy1, 0, 0);
    }
    if (self->state != BINOCUCOM_STATE_LOOK) {
        return;
    }
    // The two stick glyphs (each larger while its stick is pushed), with "Move" and "Zoom" beside
    // them.
    char buf[16];
    TextBoxLayout L;
    f32 row = 390.800018f;
    ScreenLayout::Reset(&L, 0xFF808080);
    PadRecord* pad = (g_padRouting & 2) ? &g_padRecord : &g_blankPadRecord;
    Font* glyphs = GetFontById(1);
    Font* text = GetFontById(0);
    FormatToString(buf, g_characterFormat, 0x28);
    TextBoxLayout* lay = &L;
    lay->horizontalAlign = TEXT_ALIGN_CENTER;
    lay->verticalAlign = TEXT_ALIGN_CENTER;
    L.w = 0.0f;
    L.h = 0.0f;
    f32 s = 0.4f;
    if (self->open != 0 && pad->stickMagnitude != 0.0f) {
        s = 0.5f;
    }
    PushFontScale(glyphs, s, s);
    L.x = 265.0f;
    L.y = row;
    DrawFontString(glyphs, buf, &L, 0, gs);
    PopFontScale(glyphs);
    FormatToString(buf, g_characterFormat, 0x29);
    s = 0.4f;
    if (self->open != 0 && pad->secondStickMagnitude != 0.0f) {
        s = 0.5f;
    }
    PushFontScale(glyphs, s, s);
    L.x = 375.0f;
    L.y = row;
    DrawFontString(glyphs, buf, &L, 0, gs);
    PopFontScale(glyphs);
    *(BinocucomColor*)&L.color = BinocucomColor(0x32, 0x84, 0xB0, 0x80);
    PushFontScale(text, 0.6f, 0.6f);
    TextBoxLayout& move = L;
    move.horizontalAlign = TEXT_ALIGN_END;
    L.x = (f32)(320 - g_binocucomStickLabelOffset[0]);
    L.y = row;
    DrawFontString(text, g_moveLabel, &L, 0, gs);
    L.horizontalAlign = TEXT_ALIGN_START;
    L.x = (f32)(g_binocucomStickLabelOffset[0] + 320);
    L.y = row;
    DrawFontString(text, g_zoomLabel, &L, 0, gs);
    PopFontScale(text);
}

// Draws the Binocucom's reticle into the GS packet: two curved brackets above and below its centre
// (along g_binocucomReticleEdge) in colours blended along a travelling wave between the reticle
// palette's two colours (palette 0 differs in state 5) and, in states other than 5, rows of small
// tick strokes to the sides and up and down. It also advances colorPhase, by 3 a second or by 6
// while the right stick zooms.
void DrawBinocucomReticle(BinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor c0;
    BinocucomColor c1;
    f32 k;
    PadRecord* pad;
    u8 alpha;
    f32 posX;
    f32 posY;
    f32 scale;
    f32 offX;
    f32 offY;

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x47, 0x31001);
    AddGifRegisterWrite(gs, 0x42, 0x44);
    AddGifRegisterWrite(gs, 0x40, 0xA90003027F0000);

    // The colour wave turns faster while the right stick is pushed up or down (backward when down).
    pad = (g_padRouting & 2) ? &g_padRecord : &g_blankPadRecord;
    k = 3.0f;
    if (0.0f < pad->secondStickY) {
        k = 6.0f;
    } else if (pad->secondStickY < 0.0f) {
        k = -6.0f;
    }
    self->colorPhase = WrapAngle(self->colorPhase + g_frameDt * k);

    // The reticle palette's two colours, more opaque the more the camera zooms.
    alpha = (s32)(g_camera->targetController.zoomFraction * 24.999f) + 0x30;
    switch (self->reticlePalette) {
    case 0:
        if (self->state == BINOCUCOM_STATE_TURRET_SIGHT) {
            BinocucomColor t = g_binocucomReticleLightGrey;
            t.a = alpha;
            c0 = t;
            t = g_binocucomReticleWhite;
            t.a = alpha;
            c1 = t;
        } else {
            BinocucomColor t = (*(BinocucomColor*)&g_binocucomDarkBlue);
            t.a = alpha;
            c0 = t;
            t = (*(BinocucomColor*)&g_binocucomBlue);
            t.a = alpha;
            c1 = t;
        }
        break;
    case 1: {
        BinocucomColor t = g_binocucomReticleDarkYellow;
        t.a = alpha;
        c0 = t;
        t = g_binocucomReticleYellow;
        t.a = alpha;
        c1 = t;
        break;
    }
    case 2: {
        BinocucomColor t = g_binocucomReticleDarkRed;
        t.a = alpha;
        c0 = t;
        t = g_binocucomReticleOrange;
        t.a = alpha;
        c1 = t;
        break;
    }
    }

    // The reticle grows with the zoom.
    GetBinocucomReticleCenter(self, &posX, &posY);
    scale = g_camera->targetController.zoomFraction + 1.0f;

    {
        f32 step = 1.0f / 24.0f;
        f32 period = 256.0f;
        f32 wide = 512.0f;
        f32 s = ScreenMath::Wave(-8.0f, period, self->colorPhase);
        BinocucomColor colA = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
        s = ScreenMath::Wave(-18.0f, period, self->colorPhase);
        BinocucomColor colB = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
        f32 left = posX - scale * 35.0f;
        f32 right = left + scale * 70.0f;
        f32 u;
        s32 i;

        // The upper bracket, along the reticle's notched edge, in two colours of the wave.
        BeginGifTag(gs, 0x4C, 2, 0x41);

        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(left), ScreenMath::ScreenY(posY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(left), ScreenMath::ScreenY(posY + scale * -3.0f), 0, 0);
        u = step;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 y;
            f32 y2;
            u += step;
            y = posY + scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
            y2 = y + scale * 5.0f;
            AddGifRgbaEntry(gs, *(u32*)&colB);
            AddGifXyzfEntry(gs, ScreenMath::ScreenX(x), ScreenMath::ScreenY(y), 0, 0);
            AddGifRgbaEntry(gs, *(u32*)&colA);
            AddGifXyzfEntry(gs, ScreenMath::ScreenX(x), ScreenMath::ScreenY(y2), 0, 0);
        }
        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(right), ScreenMath::ScreenY(posY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(right), ScreenMath::ScreenY(posY + scale * -4.0f), 0, 0);

        // The lower bracket, mirrored.
        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(left), ScreenMath::ScreenY(posY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(left), ScreenMath::ScreenY(posY - scale * -3.0f), 0, 0);
        u = step;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 y;
            f32 y2;
            u += step;
            y = posY - scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
            y2 = y - scale * 5.0f;
            AddGifRgbaEntry(gs, *(u32*)&colB);
            AddGifXyzfEntry(gs, ScreenMath::ScreenX(x), ScreenMath::ScreenY(y), 0, 0);
            AddGifRgbaEntry(gs, *(u32*)&colA);
            AddGifXyzfEntry(gs, ScreenMath::ScreenX(x), ScreenMath::ScreenY(y2), 0, 0);
        }
        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(right), ScreenMath::ScreenY(posY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(right), ScreenMath::ScreenY(posY - scale * -4.0f), 0, 0);

        // The tick strokes: 64 pairs out to the sides and 32 pairs up and down, each coloured by
        // the wave at its place.
        if (self->state != BINOCUCOM_STATE_TURRET_SIGHT) {
            s32 n;

            offX = 41.0f;
            offY = -5.0f;
            BeginGifTag(gs, 0xC6, 5, 0x44441);
            for (n = 0; n < 64; n++) {
                f32 px, py;
                f32 s = ScreenMath::Wave(offX, wide, self->colorPhase);
                px = posX + scale * offX;
                py = posY + scale * offY;
                BinocucomColor col = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
                AddGifRgbaEntry(gs, *(u32*)&col);
                AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(px), ScreenMath::ScreenY(py), 0, 0);
                AddGifXyzfEntry(gs, ScreenMath::ScreenX(px + scale * 2.0f), ScreenMath::ScreenY(py + scale * 10.0f), 0, 0);
                py = posY + scale * offY;
                px = posX - scale * offX;
                AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(px), ScreenMath::ScreenY(py), 0, 0);
                AddGifXyzfEntry(gs, ScreenMath::ScreenX(px - scale * 2.0f), ScreenMath::ScreenY(py + scale * 10.0f), 0, 0);
                offX += 8.0f;
            }

            offX = -5.0f;
            offY = 24.0f;
            for (n = 0; n < 32; n++) {
                f32 px, py;
                f32 s = ScreenMath::Wave(offY, period, self->colorPhase);
                px = posX + scale * offX;
                py = posY + scale * offY;
                BinocucomColor col = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
                AddGifRgbaEntry(gs, *(u32*)&col);
                AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(px), ScreenMath::ScreenY(py), 0, 0);
                AddGifXyzfEntry(gs, ScreenMath::ScreenX(px + scale * 10.0f), ScreenMath::ScreenY(py + scale * 2.0f), 0, 0);
                py = posY - scale * offY;
                px = posX + scale * offX;
                AddGifXyzfNoDrawEntry(gs, ScreenMath::ScreenX(px), ScreenMath::ScreenY(py), 0, 0);
                AddGifXyzfEntry(gs, ScreenMath::ScreenX(px + scale * 10.0f), ScreenMath::ScreenY(py - scale * 2.0f), 0, 0);
                offY += 8.0f;
            }
        }
    }

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x40, 0xDF0000027F0000);
}

// Draws the Binocucom's rim into the GS packet: four strips, two along the top notched edge and
// two along the bottom one, across the screen at 24 steps, in three blues mixed from
// g_binocucomDarkBlue to g_binocucomBlue a quarter turn apart along colorPhase.
void DrawBinocucomRim(BinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor c0;
    BinocucomColor c1;
    BinocucomColor c2;
    f32 step = 1.0f / 24.0f;
    f32 t;
    // Three colours a quarter turn apart along the colour wave.
    t = 0.5f - Cosine(self->colorPhase) * 0.5f;
    c0 = RimColorMix::Mix(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + 1.5707964f) * 0.5f;
    c1 = RimColorMix::Mix(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + 3.1415927f) * 0.5f;
    c2 = RimColorMix::Mix(g_binocucomDarkBlue, g_binocucomBlue, t);
    s32 i;
    f32 x;

    // The inner strips along the top and bottom notched edges.
    BeginGifTag(gs, 0x8C, 2, 0x41);

    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7B45, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7B62, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 v = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 sx = x * 640.0f;
        f32 shifted = v + 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c2);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c1);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfEntry(gs, 0x9400, 0x7B45, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x7B62, 0, 0);

    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80FA, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80DD, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 v = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 sx = x * 640.0f;
        f32 shifted = v - 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c2);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c1);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfEntry(gs, 0x9400, 0x80FA, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x80DD, 0, 0);

    // The outer strips, 4 further from the centre.
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7B62, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7B80, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 r = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 sx = x * 640.0f;
        f32 v = r + 4.0f;
        f32 shifted = v + 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c1);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c0);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x7B62, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfEntry(gs, 0x9400, 0x7B80, 0, 0);

    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80DD, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80C0, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 r = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 sx = x * 640.0f;
        f32 v = r - 4.0f;
        f32 shifted = v - 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c1);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c0);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.45454547f + 1936.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x80DD, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfEntry(gs, 0x9400, 0x80C0, 0, 0);
}

// Sort comparison of two objects by distance from the camera: 1 when the first one's world
// position is nearer than the second's, else -1, so the farthest sorts first.
s32 CompareObjectsFarthestFirst(void** a, void** b)
{
    Vec4 pa;
    Vec4 pb;
    ConvertPositionToWorld((BaseObject*)*a, &pa);
    ConvertPositionToWorld((BaseObject*)*b, &pb);
    u128 cam = Vu0::Q(g_camera->position);
    u128 da = Vu0::Sub(cam, Vu0::Q(pa));
    u128 db = Vu0::Sub(cam, Vu0::Q(pb));
    s32 c = Vu0::ToFloat(Vu0::Dot(da, da)) < Vu0::ToFloat(Vu0::Dot(db, db));
    return c == 0 ? -1 : 1;
}

struct StyleDrawer {
    static void Draw(FrameStyle* h, TextBoxLayout* out, void* tbl)
    {
        if (h->font != 0) {
            const FontVt* vt = h->font->vt;
            vt->drawBox((Font*)((u8*)h->font + vt->adj9), h, out, tbl);
        }
    }
};

// The Binocucom's labels of the text points (class 0x82) in view, the Computer Hacking reward's
// read-outs [inference: the guards' data cards]: each gathered point the camera sees within 4000
// is labelled at its place on the screen with its text (spaces for underscores), the one nearest
// the focus point larger and opaque; the points out of view are reset (ResetTextPointToHalf).
// The opacity's range is a pointer named beside the coefficient table's, before the projection:
// its life then spans the call, so loop.c moves its address in its first pass, ahead of the
// screen constants, and the second loop's preheader keeps retail's order
// (docs/toolchain/sched1.md, "Spill stores between float constants").
void DrawBinocucomPointLabels(BinocucomScreen* self, PacketWriter* gs)
{
    TextPointObject* objs[32];
    Vec4 pos;
    Vec4 screen;
    s32 i;
    s32 shown = 0;
    TextPointObject* nearest = 0;
    // The text points within 4000 and in view, farthest first; the one nearest the screen's focus
    // point is the main one.
    s32 count = GatherObjectsById(g_currentWorld, 5, 0x82, 0, 0x20, objs);
    SortElements(objs, count, 4, (s32 (*)(const void*, const void*))CompareObjectsFarthestFirst);
    f32 best = 3.4028235e+38f;
    for (i = 0; i < count; i++) {
        TextPointObject* point = objs[i];
        ConvertPositionToWorld(point, &pos);
        Camera* cam = g_camera;
        Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(cam->position));
        if (4000.0f < Vu0::ToFloat(Vu0::Length(d))) {
            continue;
        }
        u128 ones = Vu0::Ones();
        Vu0::Vec r = Vu0::Vec::Scalar(0.0f);
        if ((Vu0::PlaneSigns(Vu0::Vec::Of(cam->planes[0]).q, Vu0::Vec::Of(cam->planes[1]).q, Vu0::Vec::Of(cam->planes[2]).q, d.q, ones, r.q) ^ 0xF0) != 0) {
            ResetTextPointToHalf(point);
        } else {
            objs[shown++] = point;
            ProjectPointToCamera(g_camera, &pos, (f32*)&screen);
            Vu0::Vec e = Vu0::Sub(Vu0::Vec::Of(screen), Vu0::Vec::Of(g_pointLabelFocusPoint));
            f32 c = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(e, e)));
            if (c < best) {
                nearest = point;
                best = c;
            }
        }
    }
    // Each label: its text with spaces for underscores, faded and shrunk away from the screen's
    // centre (the others more), framed, with a leader line down to the point.
    for (i = 0; i < shown; i++) {
        TextPointObject* point = objs[i];
        ConvertPositionToWorld(point, &pos);
        char buf[0x100];
        TextBoxLayout layout;
        const char* s = (const char*)point->text;
        char* t = buf;
        for (; *s != 0; s++) {
            if (*s == '_') {
                *t = ' ';
            } else {
                *t = *s;
            }
            t++;
            if ((u32)(t - buf) >= 0xFF) {
                break;
            }
        }
        *t = 0;
        const f32* k = g_pointLabelAlphaParabola;
        const ValueRange* lim = &g_unitRange;
        ProjectPointToCamera(g_camera, &pos, (f32*)&screen);
        Vu0::Vec e = Vu0::Vec::Of(screen);
        f32 len = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(e.q, e.q)));
        f32 scale = k[0] + len * (k[1] + len * k[2]);
        f32 alpha = lim->Limit(scale);
        if (point != nearest) {
            alpha *= g_pointLabelOtherAlpha;
        }
        point->labelAlpha = ApproachValueWithRamp(point->labelAlpha, alpha, g_gameClock.step, (RampProfile*)g_pointLabelAlphaRamp, 0);
        point->labelScale = ApproachValueWithRamp(point->labelScale, point == nearest ? g_pointLabelNearestScale : g_pointLabelOtherScale, g_gameClock.step, (RampProfile*)g_pointLabelScaleRamp, 0);
        PushFontScale(self->font, point->labelScale, point->labelScale);
        ScreenLayout::Reset(&layout);
        f32 h = MeasureFontStringHeight(self->font, (u8*)buf, g_pointLabelWidth * point->labelScale);
        f32 x = screen.x * 320.0f + 320.0f + g_pointLabelOffsetX * point->labelScale;
        f32 y = screen.y * -246.400009f + 246.400009f + g_pointLabelOffsetY * point->labelScale - h;
        layout.x = x;
        layout.y = y;
        layout.w = g_pointLabelWidth * point->labelScale;
        layout.h = h;
        FrameStyle style(g_binocucomPointLabelStyle);
        Font* font = GetFontById(2);
        style.font = font;
        ((u8*)&style.color)[3] = (s32)(alpha * (f32)((u8*)&style.color)[3]);
        style.paddingX *= point->labelScale;
        style.paddingY *= point->labelScale;
        StyleDrawer::Draw(&style, &layout, gs);
        ((u8*)&layout.color)[3] = (s32)(alpha * (f32)((u8*)&layout.color)[3]);
        DrawFontString(self->font, buf, &layout, 0, gs);
        BeginGifTag(gs, 0xC1, 3, 0x441);
        AddGifRgbaEntry(gs, self->frame->color);
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(x + g_pointLabelLeaderOffsetX * point->labelScale), ScreenMath::ScreenY(y + h + g_pointLabelLeaderOffsetY * point->labelScale), 0, 0);
        y = screen.y * -246.400009f + 246.400009f;
        x = screen.x * 320.0f + 320.0f;
        AddGifXyzfEntry(gs, ScreenMath::ScreenX(x), ScreenMath::ScreenY(y), 0, 0);
        PopFontScale(self->font);
    }
}

// Draws, in state 1, what the vault rewards add to the Binocucom's view: with the Computer Hacking
// reward the text points' labels, and with the episode's blueprints the four arrows (left, right,
// up, down) below the reticle, each one's glow ramped toward 1 while a wanted clue bottle or
// breakable lies off screen that way (arrowWanted, set by UpdateBinocucomMarkersOfKind), its colour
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
            u8 c0[4];
            u8 c1[4];
            u8 c2[4];
            u8 out[4];
            // Each arrow ramps toward full while something wanted lies off screen that way; its
            // colour runs from dark grey to a pulse between two olive tones, at half alpha.
            *(u32*)c0 = 0xFF408080;
            *(u32*)c1 = 0xFF406060;
            *(u32*)c2 = 0xFF404040;
            f32 t = Cosine(g_gameClock.time * g_binocucomArrowPulseRate[0]) * 0.5f + 0.5f;
            for (u32 i = 0; i < 4; i++)
            {
                f32 r = ApproachValueWithRamp(self->arrowGlow[i], self->arrowWanted[i] ? 1.0f : 0.0f, g_gameClock.dt, (RampProfile*)&g_binocucomArrowPulseRate[2], 0);
                self->arrowGlow[i] = r;
                for (s32 j = 0; j < 4; j++)
                {
                    out[j] = (s32)((1.0f - r) * (f32)c2[j] + r * t * (f32)c1[j] + r * (1.0f - t) * (f32)c0[j]);
                }
                out[3] = (out[3] + 1) >> 1;
                BeginGifTag(gs, 0x4D, 5, 0x44441);
                AddGifRgbaEntry(gs, *(u32*)out);
                for (s32 k = 0; k < 4; k++)
                {
                    s32 xi = (s32)(((g_binocucomArrowCornersX[i][k] + 320.0f) + 1728.0f) * 16.0f);
                    s32 yi = (s32)(((g_binocucomArrowCornersY[i][k] + 415.8000183f) * 0.45454547f + 1936.0f) * 16.0f);
                    AddGifXyzfEntry(gs, xi, yi, 0, 0);
                }
            }
        }
    }
}

// Slot 16 (setMode) of the Binocucom screen. Leaving mode 0 stops every animation player of the
// object 0x495's list (speed 0) and entering mode 0 sets them all running again (speed 1).
void SetBinocucomScreenMode(BinocucomScreen* self, s32 value)
{
    if (value == self->mode) {
        return;
    }
    if (self->mode == 0) {
        AnimationPlayerGroup* g = (AnimationPlayerGroup*)FindFirstObjectById(g_currentWorld, 0x105, 0x495, 0);
        if (g != 0) {
            ListFrame it;
            ListWalkBegin::Of(&it, &g->players);
            AnimationPlayer* player;
            while ((player = ListWalkNextPlayer::Of(&it)) != 0) {
                SetAnimationPlayerSpeed(player, 0.0f);
            }
            g_activeListFrames = (ListFrame*)it.prev;
        }
    }
    if (value == 0) {
        AnimationPlayerGroup* g = (AnimationPlayerGroup*)FindFirstObjectById(g_currentWorld, 0x105, 0x495, 0);
        if (g != 0) {
            ListFrame it;
            ListWalkBegin::Of(&it, &g->players);
            AnimationPlayer* player;
            while ((player = ListWalkNextPlayer::Of(&it)) != 0) {
                SetAnimationPlayerSpeed(player, 1.0f);
            }
            g_activeListFrames = (ListFrame*)it.prev;
        }
    }
    SetScreenElementMode(self, value);
}

// Changes the Binocucom screen's state and stamps the time. Leaving state 0 clears the text,
// leaving state 1 plays sound 0x8F and entering it 0x8E (the Binocucom lowered and raised), and
// entering state 4 hides the copied caption.
void SetBinocucomState(BinocucomScreen* self, s32 state)
{
    if (state != self->state) {
        if (self->state != BINOCUCOM_STATE_LOOK) {
            if (self->state < BINOCUCOM_STATE_CONVERSATION) {
                if (self->state == BINOCUCOM_STATE_OFF) {
                    ClearBinocucomScreen(self);
                }
            }
        } else {
            StartSoundEffect(0x8F, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        switch (state) {
        case BINOCUCOM_STATE_LOOK:
            StartSoundEffect(0x8E, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            self->state = state;
            break;
        case BINOCUCOM_STATE_CUTSCENE_CAPTION:
            ((CaptionAnnounceTail*)&g_copiedTextCaption)->v = 0;
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            self->state = state;
            break;
        default:
            self->state = state;
            break;
        }
        self->stateSince = g_gameTime;
    }
}

// Sort comparison of two marker candidates: a detached object sorts last, otherwise the nearer
// first.
s32 CompareMarkerCandidates(MarkerCandidateKey* a, MarkerCandidateKey* b)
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
s32 CompareClueBottleCandidates(MarkerCandidateKey* a, MarkerCandidateKey* b)
{
    s32 flag;

    GetClueBottleFound((ClueBottle*)a->target, &flag);
    if (flag != 0) {
        return 1;
    }
    GetClueBottleFound((ClueBottle*)b->target, &flag);
    if (flag != 0) {
        return -1;
    }
    if (a->distance < b->distance) {
        return -1;
    }
    return 1;
}

// Keeps the Binocucom's markers for the objects of one kind (the clue bottles 0x2E, the breakables
// 0x21): gathers up to 0x80 of them, sorts them by distance from the camera and, for each wanted
// one (state 1, among the nearest `limit`, within `range`, a clue bottle not yet found), lights the
// arrow of the side it is off screen on, or starts a marker effect (kind 0x12, its points from
// `effectPoints`) on it when in view. Markers of objects no longer wanted end.
void UpdateBinocucomMarkersOfKind(BinocucomScreen* self, s32 kind, void* readPosition, void* effectPoints, s32 limit, BaseObject* effectObject, f32 range)
{
    MarkerCandidate entries[0x80];
    void* objs[0x80];
    Vec4 d;
    s32 want;
    s32 i = 0;
    // Each object's place and its distance from the camera (less its radius); found clue bottles,
    // or detached objects, sort last.
    s32 n = GatherObjectsById(g_currentWorld, 0x105, kind, 0, 0x80, objs);
    MarkerCandidate* e;
    for (; i < n; i++) {
        e = &entries[i];
        e->target = objs[i];
        ((void (*)(void*, MarkerPosition*, f32*))readPosition)(e->target, &e->position, &e->radius);
        e->distance = Vu0::Distance(e->position, *(MarkerPosition*)g_camera->position) - e->radius;
    }
    HeapSortRecords(entries, n, 0x20, (s32 (*)(void*, void*))(kind == 0x2E ? CompareClueBottleCandidates : CompareMarkerCandidates));
    // A new marker may start only a quarter second after the last.
    s32 mayStart = 1;
    FillMemory(self->arrowWanted, 0, 0x10);
    if (!(g_binocucomMarkerInterval < g_gameClock.time - *(f32*)&self->lastMarkerTime)) {
        mayStart = 0;
    }
    for (i = 0; i < n;) {
        e = &entries[i];
        // Wanted: in state 1, among the nearest limit, within range and (a clue bottle) not found
        // yet. One off screen lights the arrow toward it.
        if (kind == 0x2E) {
            GetClueBottleFound((ClueBottle*)e->target, &want);
            want = want == 0 && self->state == BINOCUCOM_STATE_LOOK && i < limit && e->distance < range;
        } else {
            want = self->state == BINOCUCOM_STATE_LOOK && IsObjectAttached((BaseObject*)e->target) && i < limit && e->distance < range;
        }
        Camera* cam = g_camera;
        u128 ones = Vu0::Ones();
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(e->position), Vu0::Q(cam->position));
        u32 signs = Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), Vu0::Q(d), ones, Vu0::ScalarAt(e->radius)) ^ 0xF0;
        s32 visible = signs == 0;
        if (want && !visible) {
            f32 yaw = ArctangentOfRatio(d.y, d.x);
            u128 v = Vu0::Q(d);
            f32 rise = ArctangentOfRatio(d.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(v, v))));
            yaw = WrapAngle(yaw - g_camera->targetController.yaw);
            f32 pitch = WrapAngle(rise - g_camera->targetController.pitch);
            if (g_camera->zoom * (g_camera->aspectScale * 0.45f) < yaw) {
                self->arrowWanted[0] = 1;
            } else if (yaw < g_camera->zoom * (g_camera->aspectScale * -0.45f)) {
                self->arrowWanted[1] = 1;
            } else if (g_camera->zoom * 0.45f < pitch) {
                self->arrowWanted[2] = 1;
            } else if (pitch < g_camera->zoom * -0.45f) {
                self->arrowWanted[3] = 1;
            }
        }
        // A wanted object in view gets a marker effect; one no longer wanted ends its marker.
        s32 next = i + 1;
        void* effect = 0;
        s32 j;
        for (j = 0; j < self->markerCount; j++) {
            if (self->markers[j].target == e->target) {
                effect = self->markers[j].effect;
                break;
            }
        }
        if (effect != 0) {
            if (!want) {
                SetEffectPhase((Effect*)effect, 2);
                CopyMemory(&self->markers[j], &self->markers[j + 1], (self->markerCount - j - 1) * 8);
                self->markerCount--;
            }
        } else if (want && mayStart && visible) {
            Effect* fx = CreateEffect(0x12, 0);
            if (fx != 0) {
                mayStart = 0;
                (*(void (**)(void*, MarkerPosition*, s32, f32))*(void**)fx)(fx, &e->position, 0, 1.0f);
                fx->object = effectObject;
                fx->params = (const T219C_Params*)effectPoints;
                fx->source = e->target;
                SetEffectPhase(fx, 0);
                *(f32*)&self->lastMarkerTime = g_gameClock.time;
                self->markers[self->markerCount].target = e->target;
                self->markers[self->markerCount].effect = fx;
                self->markerCount++;
            }
        }
        i = next;
    }
}

LINKER_REMNANT(func_00135E20);

// The position callback of the Binocucom's markers: the object's position, and a radius of 0.
void ReadMarkerTargetPosition(MarkerTarget* self, MarkerPosition* out, s32* radius)
{
    *out = self->position;
    *radius = 0;
}

LINKER_REMNANT(func_00135E40);

// The points callback of a marker's effect (kind 0x12): its one point, the object's position,
// seen from the camera (ComputeHullSeenFromCamera).
void ReadMarkerEffectPoint(MarkerTarget* self, s32 maxPoints, MarkerPosition* out)
{
    *out = self->position;
    // The record is the one point of the hull: retail's caller leaves out in the third register.
    ComputeHullSeenFromCamera((Vec4*)out, 1, (HullPoint*)out);
}

LINKER_REMNANT(func_00135E70);

// When markersOn changes, ends every marker's effect (removing it at once and clearing the arrows'
// glow, or letting it fade with phase 2), clears the marker count, the last marker's time and the
// wanted arrows, and stores the new value.
void ReleaseBinocucomMarkers(BinocucomScreen* self, s32 markersOn, s32 removeNow)
{
    if (markersOn == self->markersOn) return;
    s32 i = 0;
    void* arrows = self->arrowWanted;
    if (self->markerCount > 0) {
        BinocucomMarkerEffect* e = self->effectView.slots;
        do {
            if (removeNow != 0) {
                RemoveEffect((Effect*)e->effect);
                FillMemory(self->arrowGlow, 0, 16);
            } else {
                SetEffectPhase((Effect*)e->effect, 2);
            }
            i++;
            e++;
        } while (i < self->markerCount);
    }
    self->markerCount = 0;
    self->lastMarkerTime = 0;
    FillMemory(arrows, 0, 16);
    self->markersOn = markersOn;
}

// Updates the Binocucom's markers: ends them all when the episode's blueprints reward is not
// usable, and otherwise keeps them on and updates the markers of the clue bottles (0x2E) and the
// breakables (0x21), the nearest five of each.
void UpdateBinocucomMarkers(BinocucomScreen* self, PadRecord* pad)
{
    EpisodeRewardMask flag;
    GetEpisodeBlueprintsReward((u32*)&flag);
    if ((GetUsableVaultRewards() & flag.mask) == 0) {
        ReleaseBinocucomMarkers(self, 0, 1);
        return;
    }
    ReleaseBinocucomMarkers(self, 1, 0);
    if (self->markersOn == 1) {
        f32 k = 3.4028235e38f;
        World* world = g_currentWorld;
        UpdateBinocucomMarkersOfKind(self, 0x2E, func_00135E20 + 0x10, func_00135E40 + 8, 5, world->keyedObjects[23], k);
        UpdateBinocucomMarkersOfKind(self, 0x21, func_00135E20 + 0x10, func_00135E40 + 8, 5, (g_currentWorld)->keyedObjects[27], k);
    }
}

// Slot 4 (handlePad) of the Binocucom screen: in state 1 eases the reticle's aim (aimX, aimY, up
// to 50 each way) toward the sticks (the sum of the two sticks' x, the left stick's y flipped by
// the save option bit 0x200) and scrolls the compass with the sideways push; in state 5 it holds
// the aim 50 below the centre. Then it updates the markers.
void HandleBinocucomPad(BinocucomScreen* self, PadRecord* p)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK: {
        AimVector va;
        AimVector vb;
        AimVector r;
        f32 lo = -1.0f;
        f32 hi = 1.0f;
        // The sticks' sum, each axis limited to -1 to 1, y flipped by the invert option.
        f32 sum = p->stickX + p->secondStickX;
        AimRamp activeRamp = g_binocucomAimActiveRamp;
        AimRamp idleRamp = g_binocucomAimIdleRamp;
        f32 u = (sum < lo) ? lo : ((hi < sum) ? hi : sum);
        f32 v = p->stickY;
        f32 lo2 = -1.0f;
        f32 hi2 = 1.0f;
        if (v < lo2) {
            v = lo2;
        } else if (hi2 < v) {
            v = hi2;
        }
        if (g_saveData->optionBits & 0x200) v = -v;
        // Ease the aim toward it (faster while a stick is pushed) and scroll the compass with the
        // sideways push.
        va.x = self->aimX;
        va.y = self->aimY;
        va.z = 0;
        vb.x = u * 50.0f;
        vb.y = v * 50.0f;
        vb.z = 0;
        GameClock* g = &g_gameClock;
        *(u128*)&r = ApproachPointWithRamp(*(u128*)&va, *(u128*)&vb, g->dt, (RampProfile*)((0.0001f < p->stickMagnitude + p->secondStickMagnitude) ? &activeRamp : &idleRamp), 0);
        self->compassScroll += u * -0.08f;
        self->aimX = r.x;
        self->aimY = r.y;
        self->compassScroll = WrapModulo(self->compassScroll, 1.0f);
        break;
    }
    case BINOCUCOM_STATE_TURRET_SIGHT:
        self->aimY = 50.0f;
        break;
    }
    UpdateBinocucomMarkers(self, p);
}
extern const AimRamp g_binocucomAimActiveRamp = { 0x4248000042A00000ULL, 0x3F000000 };
extern const AimRamp g_binocucomAimIdleRamp = { 0x43480000437A0000ULL, 0x3DCCCCCD };

// Slot 3 (setTopOfStack) of the Binocucom screen: opens it as it becomes the top of the element
// stack and closes it as it stops being so (nothing when it is already so). Resumes or pauses the
// stream voice of its sequence, sets reticle palette 0 and, on opening, mode 2, brings the markers
// back as they were (savedMarkersOn) when the episode's blueprints reward is usable and, with the
// Computer Hacking reward, resets the text points; on closing, mode 0, saves markersOn and ends
// the markers.
void SetBinocucomScreenOpen(BinocucomScreen* self, s32 on)
{
    EpisodeRewardMask in;
    void* arr[0x100];
    s32 n;
    if ((on != 0) != (self->open == 0)) return;
    if (self->sequence != 0 && ((StepSequence*)self->sequence)->state == 3) {
        if (on != 0) ResumeStreamVoice();
        else PauseStreamVoice();
    }
    self->open = on;
    self->reticlePalette = 0;
    if (on != 0) {
        self->vt->setMode(self, 2);
        GetEpisodeBlueprintsReward((u32*)&in);
        if (GetUsableVaultRewards() & in.mask) {
            if (GetUsableVaultRewards() & g_binocucomMarkerRewardMasks[self->savedMarkersOn]) ReleaseBinocucomMarkers(self, self->savedMarkersOn, 1);
        }
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            n = GatherObjectsById(g_currentWorld, 0x205, 0x82, 0, 0x100, arr);
            n = ClampBelow::Of(n, 0x100);
            if (n > 0) {
                void** p = arr;
                s32 i = n;
                do { i--; ResetTextPointToHalf((TextPointObject*)*p); p++; } while (i != 0);
            }
        }
    } else {
        self->vt->setMode(self, 0);
        self->savedMarkersOn = self->markersOn;
        ReleaseBinocucomMarkers(self, 0, 1);
    }
}

// Slot 5 (reset) of the Binocucom screen: resets the screen element and puts its sequence into
// state 2.
void ResetBinocucomScreen(BinocucomScreen* self)
{
    ResetScreenElement(self);
    if (self->sequence != 0) {
        SetStepSequenceState((StepSequence*)self->sequence, 2);
    }
}

// Slot 8 (setText) of the Binocucom screen: copies the text (empty when null or empty), wraps it
// in lines 280 units wide (380 and a 0.8 font scale in state 4), records the index of each line
// break in lineBreaks and stamps the time the text was set.
void SetBinocucomText(BinocucomScreen* self, const char* name)
{
    TextReaderStorage buf;
    s32 counter;
    s32 r;
    s32 idx;
    f32 scale;
    f32 lim;
    GameClock* tab;

    self->lineCount = 0;
    if (name == 0) goto fail;
    if (GetStringLength(name) == 0) goto fail;
    CopyString(self->text, name);
    counter = 4;
    scale = 1.0f;
    if ((r = self->state) == counter) scale = 0.8f;
    PushFontScale(self->font, scale, scale);
    InitTextReader((TextReader*)&buf, self->text, self->font);
    lim = 280.0f;
    if ((r = self->state) == counter) lim = 380.0f;
    counter = 0;
    WrapTextLines((TextReader*)&buf, lim);
    PopFontScale(self->font);
    RewindTextReader((TextReader*)&buf);
    while ((r = ReadTextChar((TextReader*)&buf)) != 0) {
        if (r == 10) {
            idx = self->lineCount;
            self->lineBreaks[idx] = counter;
            self->lineCount = idx + 1;
        }
        counter++;
    }
    goto tail;
fail:
    self->text[0] = 0;
tail:
    tab = &g_gameClock;
    self->textSince = tab->time;
}

// True when the text is empty or the typing effect (elapsed time times characters per second) has
// revealed all its characters.
s32 IsBinocucomTextTyped(BinocucomScreen* self)
{
    u8 buf[0xB0];

    if (self->text[0] == 0) {
        return 1;
    }
    InitTextReader((TextReader*)buf, &self->text[0], self->font);
    s32 n = CountTextChars(buf);
    s32 v = (s32)((g_gameTime - self->textSince) * self->charsPerSecond);
    return v >= n;
}

// Sets the object the current message names as its subject.
void SetBinocucomSubject(BinocucomScreen* self, BaseObject* subject) { self->subject = subject; }

// Sets the zoom a step waits for, from a percentage (divided by 100 and limited to 0..1).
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

// A byte from a toward b by t, as the text box fades its alpha (the difference taken as an
// integer).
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

// A layout placed and sized, in a colour, its other words cleared.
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

// Slot 9 (draw) of the Binocucom screen: the view or the reticle by state, then the text box, the
// text typed so far (a cursor blinking at its end) scrolled to the line being typed, and the
// pulsing button glyph.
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
    // The text box: three lines 280 wide, two lines 380 wide in state 4, and faded out while the
    // portrait windows blend in.
    f32 scale = 1.0f;
    if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        scale = 0.8f;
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
    f32 offY = 0.0f;
    f32 offX = offY;
    f32 line = (f32)self->font->height * self->font->sy;
    f32 width = 280.0f;
    f32 height = line * 3.0f;
    switch (self->state) {
    case BINOCUCOM_STATE_FRAMED_CAPTION:
        offY = -8.0f;
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        height = line + line;
        width = 380.0f;
        offX = -50.0f;
        offY = 40.0f;
        break;
    }
    s32 grey = 0xFF808080;
    TextBoxLayout box;
    PlacedLayout::Set(&box, offX + 180.0f, offY + 386.800018f, width, height, grey);
    f32 fade = 1.0f;
    if (g_leftArcElement.target != 0) {
        fade = g_leftArcElement.blend <? fade;
    }
    if (g_rightArcElement.target != 0) {
        fade = g_rightArcElement.blend <? fade;
    }
    if (fade < 1.0f) {
        u8 a = ByteLerp::Of(0, color.a, fade);
        Rgba4 t = color;
        t.a = a;
        color = t;
        a = ByteLerp::Of(0, frameColor.a, fade);
        Rgba4 u = frameColor;
        u.a = a;
        frameColor = u;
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
    if (self->text[0] != 0) {
        TextReaderStorage all;
        InitTextReader((TextReader*)&all, self->text, self->font);
        s32 total = CountTextChars(&all);
        s32 shown = (s32)((g_gameClock.time - self->textSince) * self->charsPerSecond);
        if (!(shown < total)) {
            shown = total;
        }
        s32 row;
        for (row = 0; row < self->lineCount; row++) {
            if (shown < self->lineBreaks[row]) {
                break;
            }
        }
        f32 scroll;
        if (row > 0 && row < self->lineCount) {
            f32 start = (f32)self->lineBreaks[row - 1] / self->charsPerSecond;
            f32 end = (f32)self->lineBreaks[row] / self->charsPerSecond;
            scroll = ((g_gameClock.time - self->textSince) - start) / (end - start);
        } else {
            scroll = 0.0f;
        }
        char text[0x200];
        CopyString(text, self->text);
        row++;
        TextReaderStorage typed;
        InitTextReader((TextReader*)&typed, text, self->font);
        SeekTextReader((TextReader*)&typed, shown);
        s32 cursor;
        if (shown < total) {
            cursor = 1;
        } else {
            cursor = (s32)(g_gameClock.time * 4.0f) & 1;
        }
        if (cursor != 0) {
            AppendString(text, "&.~ffffff|");
        }
        f32 y = ((f32)row + scroll) * ((f32)self->font->height * self->font->sy);
        TextBoxLayout lines;
        f32 noScroll = 0.0f;
        PlacedLayout::Set(&lines, offX + 180.0f, (offY + 386.800018f) - (noScroll >? (y - height)), width, y,
                         *(s32*)&color);
        DrawAlignedText((TextReader*)&typed, &lines, (Vec4U*)&box, &g_gsPacketWriter);
    }
    PopFontScale(self->font);
    // The button glyph, pulsing in size.
    if (self->buttonGlyph != 0) {
        char glyph[2] = { self->buttonGlyph, 0 };
        f32 s = Cosine(WrapAngle(g_gameTime * 10.0f)) * 0.5f + 0.5f;
        f32 size = (1.0f - s) * 0.3f + s * 0.4f;
        Font* font = GetFontById(1);
        f32 x;
        f32 y;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            x = 532.0f;
            y = 472.800018f;
        } else {
            x = offX + 482.0f;
            y = offY + 472.800018f;
        }
        PushFontScale(font, size, size);
        s32 glyphColor = 0xFF808080;
        TextBoxLayout at;
        TextBoxLayout* l = PlacedLayout::Set(&at, x, y, 0.0f, 0.0f, glyphColor);
        l->horizontalAlign = TEXT_ALIGN_CENTER;
        l->verticalAlign = TEXT_ALIGN_CENTER;
        DrawFontString(font, glyph, l, 0, &g_gsPacketWriter);
        PopFontScale(font);
    }
}

// The reticle's centre on screen: (320, 180.4) plus the aim.
void GetBinocucomReticleCenter(BinocucomScreen* self, f32* x, f32* y)
{
    *x = self->aimX + 320.0f;
    *y = self->aimY + 180.4000091552734375f;
}

// Slot 6 (pushed) of the Binocucom screen: with a step sequence, takes state 2, 3 or 4 by the
// sequence's mode 0, 1 or 2 and puts the sequence into state 3; without one Sly looks through the
// Binocucom (state 1).
void StartBinocucomScreen(BinocucomScreen* self)
{
    if (self->sequence != 0) {
        switch (((StepSequence*)self->sequence)->mode) {
        case 0:
            SetBinocucomState(self, BINOCUCOM_STATE_CONVERSATION);
            break;
        case 1:
            SetBinocucomState(self, BINOCUCOM_STATE_FRAMED_CAPTION);
            break;
        case 2:
            SetBinocucomState(self, BINOCUCOM_STATE_CUTSCENE_CAPTION);
            break;
        }
        SetStepSequenceState((StepSequence*)self->sequence, 3);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_LOOK);
    }
}

// Slot 7 (popped) of the Binocucom screen, after StartBinocucomScreen: puts the sequence into
// state 4 (whose end then turns the screen off), or turns the screen off when it has none.
void EndBinocucomScreen(BinocucomScreen* self)
{
    if (self->sequence != 0) {
        SetStepSequenceState((StepSequence*)self->sequence, 4);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_OFF);
    }
}

// The text layout's setters (text_box_layout.h): defined after their callers, which call them,
// and written out here at the end of the file, after the static initialiser.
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

// Sets the layout's colour from a word.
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
