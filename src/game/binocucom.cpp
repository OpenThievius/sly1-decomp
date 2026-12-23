// SPDX-License-Identifier: CC0-1.0
// The Binocucom's screen element, g_binocucomScreen (BinocucomScreen, screen_element.h): the view
// Sly raises to look around (the lens mask, the rim, the reticle, the compass, the zoom gauge, and
// what the vault rewards add to it), the text box the step sequences' conversations are typed into,
// and the turret's sight. At its end, the text layout's setters (text_box_layout.h).
#pragma implementation "text_box_layout.h"
#include "common.h"
#include "animation.h"
#include "camera.h"
#include "class_id.h"
#include "collider.h"
#include "effect.h"
#include "font.h"
#include "font_frame.h"
#include "frame_style_box.h"
#include "game_clock.h"
#include "game_progress.h"
#include "gs_color.h"
#include "gs_registers.h"
#include "level_data_ids.h"
#include "list_iter.h"
#include "list_walk.h"
#include "math_constants.h"
#include "menu_text.h"
#include "object_finder.h"
#include "packet_writer.h"
#include "pad_record.h"
#include "point_object.h"
#include "scalar_math.h"
#include "screen_element.h"
#include "screen_to_gs.h"
#include "shapes.h"
#include "sort_compare_fn.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "step_sequence.h"
#include "unaligned_word.h"
#include "value_range.h"
#include "vu0.h"
#include "world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/climbable.h"
#include "functions/collectible.h"
#include "functions/collider.h"
#include "functions/cosine.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/element_stack.h"
#include "functions/font.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/memory_set.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/sort.h"
#include "functions/sound_system.h"
#include "functions/step_sequence.h"
#include "functions/text_format.h"
#include "functions/world.h"
#ifdef VERSION_EU
#include "debug_assert.h"
#include "pal_text.h"
#endif

// An edge of the Binocucom's view, or of the reticle's brackets, sampled at `steps` steps across the
// screen: a parabola with a straight V-shaped notch at its middle, where the two eyepieces meet. The
// values are screen y, down.
struct NotchedEdge {
    PaddedQuadratic parabola;
    f32 steps;              // the number of steps across the screen
    f32 notchHalfWidth;     // the steps from the notch's ends to its tip
    s32 notchStart;         // the step of the notch's first end
    s32 notchMiddle;        // the step of its tip, steps / 2
    s32 notchEnd;           // the step of its other end
    f32 notchEndValue;      // the parabola's value at the notch's ends
    f32 notchTipValue;      // the value at its tip
};

// An object that may get a marker.
struct MarkerCandidate {
    Collider* target;       // a clue bottle or a breakable
    f32 distance;           // from the camera, less the radius
    f32 radius;
    Vec4 position;
};

extern const RampProfileHead g_binocucomAimActiveRamp;
extern const RampProfileHead g_binocucomAimIdleRamp;

void SetBinocucomState(BinocucomScreen* self, s32 state);
void SetBinocucomSubject(BinocucomScreen* self, PlacedObject* subject);
void GetBinocucomReticleCenter(BinocucomScreen* self, f32* x, f32* y);

// Returns the cosine wave the colors of the reticle run along, at x.
static inline f32 ColorWaveAt(f32 x, f32 wavelength, f32 phase)
{
    return Cosine(phase + (x / wavelength) * 2.0f * PI);
}

// The color of the stick hints and of the compass point faced.
#define BINOCUCOM_LIGHT_BLUE GsColor(0x32, 0x84, 0xB0, 0x80)

// Writes the color and never the depth: the alpha test always fails, and a failing pixel still
// writes the frame.
#define BINOCUCOM_TEST_COLOR_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define BINOCUCOM_SCISSOR_FULL_SCREEN GS_SCISSOR(0, 639, 0, GS_FIELD_HEIGHT - 1)
// The edges of the lens view at the screen's sides, where the bands above and below it end.
#define LENS_TOP_Y 80.0f
#define LENS_BOTTOM_Y (SCREEN_HEIGHT - 212.0f)
// The reticle's window, above the text box.
#ifdef VERSION_EU
#define BINOCUCOM_SCISSOR_RETICLE GS_SCISSOR(0, 639, 4, 190)
#define BINOCUCOM_SCISSOR_COMPASS GS_SCISSOR(273, 366, 4, 22)
#else
#define BINOCUCOM_SCISSOR_RETICLE GS_SCISSOR(0, 639, 3, 169)
#define BINOCUCOM_SCISSOR_COMPASS GS_SCISSOR(273, 366, 3, 18)
#endif
// Draws only where the destination alpha's top bit is set: inside the compass's window.
#define BINOCUCOM_TEST_COMPASS_WINDOW GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 1, 1, 1, GS_ZTEST_ALWAYS)
// Black that sets the destination alpha's top bit.
#define COMPASS_WINDOW_MARK 0x80000000
// The compass's window, a triangle pointing down.
#define COMPASS_WINDOW_LEFT 273.0f
#define COMPASS_WINDOW_RIGHT 367.0f
#define COMPASS_WINDOW_TOP 8.0f
#define COMPASS_WINDOW_BOTTOM 42.181820f
#define COMPASS_POINT_COUNT 8
#define COMPASS_TICK_COUNT 11
#define ZOOM_GAUGE_BANDS 8
#define ZOOM_GAUGE_BOTTOM (SCREEN_HEIGHT - 120.0f)
#define STICK_HINTS_Y (SCREEN_HEIGHT - 102.0f)
// The steps the notched edges are sampled at.
#define NOTCHED_EDGE_STEPS 24
#define LENS_MASK_PACKET_QWORDS 2048
#define BINOCUCOM_LABEL_RANGE 4000.0f       // how far from the camera the labels are shown
#define MAX_SHOWN_LABELS 32
#define MAX_BINOCUCOM_LABELS 0x100
#define MAX_MARKER_CANDIDATES 0x80          // the objects of a kind considered for a marker
#define MARKERS_PER_KIND 5                  // the nearest of them that get one
#define AIM_REACH 50                        // how far the aim goes from its resting place each way

s32 g_binocucomStickHintOffset = 75;        // of the stick hints' texts from the screen's center
PaddedQuadratic g_binocucomTopEdgeParabola = { LENS_TOP_Y, -288.0f, 288.0f };          // 8 at the middle
PaddedQuadratic g_binocucomBottomEdgeParabola = { LENS_BOTTOM_Y, 376.0f, -376.0f };  // 94 lower at the middle
PaddedQuadratic g_binocucomReticleParabola = { -8.0f, -40.0f, 40.0f };             // -18 at the middle
GsColor g_binocucomMaskColor(0x00, 0x00, 0x00, 0x80);
GsColor g_binocucomBlueColor(0x00, 0x52, 0x7E, 0x80);
GsColor g_binocucomDarkBlue(0x19, 0x1E, 0x6E, 0x80);
GsColor g_binocucomReticleOrange(0x7E, 0x28, 0x0A, 0x80);
GsColor g_binocucomReticleDarkRed(0x50, 0x28, 0x28, 0x80);
GsColor g_binocucomReticleYellow(0xF0, 0xF0, 0x00, 0x80);
GsColor g_binocucomReticleDarkYellow(0x28, 0x28, 0x00, 0x80);
GsColor g_binocucomReticleWhite(0xFF, 0xFF, 0xFF, 0x80);
GsColor g_binocucomReticleLightGray(0xE6, 0xE6, 0xE6, 0x80);
GsColor g_binocucomGreen(0x2F, 0x72, 0x3E, 0x80);

// The vault rewards that bring the markers back when the view opens, by whether they were on when
// it closed: any episode's blueprints, either way.
s32 g_binocucomMarkerRewardMasks[] = {
    VAULT_REWARD_BLUEPRINTS_1 | VAULT_REWARD_BLUEPRINTS_2 | VAULT_REWARD_BLUEPRINTS_3 | VAULT_REWARD_BLUEPRINTS_4,
    VAULT_REWARD_BLUEPRINTS_1 | VAULT_REWARD_BLUEPRINTS_2 | VAULT_REWARD_BLUEPRINTS_3 | VAULT_REWARD_BLUEPRINTS_4,
};

// From north, counterclockwise.
#ifdef VERSION_EU
const char* g_binocucomCompassPoints[] = {
    (const char*)PAL_TEXT_COMPASS_N, (const char*)PAL_TEXT_COMPASS_NW, (const char*)PAL_TEXT_COMPASS_W,
    (const char*)PAL_TEXT_COMPASS_SW,
    (const char*)PAL_TEXT_COMPASS_S, (const char*)PAL_TEXT_COMPASS_SE, (const char*)PAL_TEXT_COMPASS_E,
    (const char*)PAL_TEXT_COMPASS_NE
};
#else
const char* g_binocucomCompassPoints[] = { "N", "NW", "W", "SW", "S", "SE", "E", "NE" };
#endif

BuiltFrameStyle g_binocucomTextBoxStyle(FRAME_BOX_OUTLINED, 2, 0.3f);
BuiltFrameStyle g_binocucomLabelStyle(FRAME_BOX_OUTLINED, 32, 16, 0.3f);

// The Binocucom's labels (DrawBinocucomLabels): the one nearest the focus point, and the others.
f32 g_binocucomLabelFocusedScale = 1.0f;
f32 g_binocucomLabelUnfocusedScale = 0.5f;
Vec4 g_binocucomLabelFocusPoint = { 0.0f, 0.3f, 0.0f, 0.0f };   // of the projection, -1 to 1
PaddedQuadratic g_binocucomLabelAlphaCurve = { 1.5f, -1.5f, 0.0f };    // by the distance from the center
RampProfileHead g_binocucomLabelAlphaRamp = { 5.0f, 0.0f, 0.1f };
f32 g_binocucomLabelUnfocusedAlpha = 0.5f;
RampProfileHead g_binocucomLabelScaleRamp = { 5.0f, 0.0f, 0.1f };
f32 g_binocucomLabelWidth = 250.0f;
f32 g_binocucomLabelOffsetX = 40.0f;
f32 g_binocucomLabelOffsetY = -20.0f;
f32 g_binocucomLabelLeaderOffsetX = -15.0f;
f32 g_binocucomLabelLeaderOffsetY = 1.0f;

// The corners of the four arrows, by BinocucomArrow.
f32 g_binocucomArrowCornersX[BINOCUCOM_ARROW_COUNT][4] = {
    { -5.0f, -15.0f, -35.0f, -15.0f },
    { 5.0f, 15.0f, 35.0f, 15.0f },
    { 0.0f, 10.0f, 0.0f, -10.0f },
    { 0.0f, -10.0f, 0.0f, 10.0f },
};
f32 g_binocucomArrowCornersY[BINOCUCOM_ARROW_COUNT][4] = {
    { 0.0f, -11.0f, 0.0f, 11.0f },
    { 0.0f, 11.0f, 0.0f, -11.0f },
    { -4.4f, -15.4f, -35.2f, -15.4f },
    { 4.4f, 15.4f, 35.2f, 15.4f },
};
f32 g_binocucomArrowPulseRate = 8.0f;      // radians a second
RampProfileHead g_binocucomArrowGlowRamp = { 8.0f, 0.0f, 0.15f };

f32 g_binocucomMarkerInterval = 0.25f;     // seconds between two new markers

// Built from the parabolas above (SetupBinocucomScreen).
NotchedEdge g_binocucomTopEdge;
NotchedEdge g_binocucomBottomEdge;
NotchedEdge g_binocucomReticleEdge;
f32 g_binocucomCompassLabelWidth;

// Sets up an edge of `steps` steps across the screen, with a notch notchWidth of the screen wide and
// notchDepth deep (up when negative).
void InitNotchedEdge(NotchedEdge* edge, const PaddedQuadratic* parabola, f32 notchWidth, f32 notchDepth, s32 steps)
{
    f32 stepCount = (f32)steps;
    f32 stepWidth = 1.0f / stepCount;
    s32 middle = steps / 2;

    edge->parabola = *parabola;
    edge->steps = stepCount;
    edge->notchMiddle = middle;
    s32 halfWidth = (s32)(notchWidth / stepWidth) >> 1;
    edge->notchEnd = middle + halfWidth;
    edge->notchHalfWidth = (f32)halfWidth;
    s32 start = middle - halfWidth;
    edge->notchStart = start;
    edge->notchEndValue = parabola->Eval((f32)start / stepCount);
    edge->notchTipValue = parabola->Eval(0.5f) + notchDepth;
}

// Returns the edge's y at a step.
f32 EvaluateNotchedEdge(const NotchedEdge* edge, s32 step)
{
    if (step < edge->notchStart || edge->notchEnd < step) {
        return edge->parabola.Eval((f32)step / edge->steps);
    }
    if (step == edge->notchStart || step == edge->notchEnd) {
        return edge->notchEndValue;
    }
    if (step < edge->notchMiddle) {
        return Lerp((f32)(step - edge->notchStart) / edge->notchHalfWidth, edge->notchEndValue, edge->notchTipValue);
    }
    if (edge->notchMiddle < step) {
        return Lerp((f32)(step - edge->notchMiddle) / edge->notchHalfWidth, edge->notchTipValue, edge->notchEndValue);
    }
    return edge->notchTipValue;
}

// The screen's init method: it covers the whole screen and types 15 characters a second.
void InitBinocucomScreen(BinocucomScreen* self, s32 index)
{
    self->w = SCREEN_WIDTH;
    self->h = SCREEN_HEIGHT;
    self->charsPerSecond = 15.0f;
    self->textColor.word = 0x80FFFFFF;
    InitScreenElement(self, index);
}

// Clears what the screen showed: its text and subject, and the reticle's and the compass's movement.
void ClearBinocucomScreen(BinocucomScreen* self)
{
    self->vt->setText(self, NULL);
    SetBinocucomSubject(self, NULL);
    self->targetZoom = 0.0f;
    self->aimX = 0.0f;
    self->aimY = 0.0f;
    self->compassScroll = 0.4f;
}

// The screen's set-up method: makes its two fonts and builds the packet of the lens mask.
void SetupBinocucomScreen(BinocucomScreen* self)
{
    SetupScreenElementText(self);
    ClearBinocucomScreen(self);
    // The compass's font draws only inside the compass's window.
    Font* compassFont = self->font->Clone(0.7f, 0.8f);
    self->compassFont = compassFont;
    compassFont->useTestWord = 1;
    compassFont->testWord = BINOCUCOM_TEST_COMPASS_WINDOW;
    self->font = self->font->Clone(0.75f, 0.8f);
    if (IsFontLoaded(FONT_ID_COUNTER)) {
        self->frame = &g_binocucomTextBoxStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
#ifdef VERSION_EU
    g_binocucomCompassLabelWidth = 0.0f;
    for (u32 i = 0; i < COMPASS_POINT_COUNT; i++) {
        PalTextReader reader(((s32*)g_binocucomCompassPoints)[i], self->compassFont, 0);
        g_binocucomCompassLabelWidth = MaxF(SumTextWidth(&reader), g_binocucomCompassLabelWidth);
    }
#else
    g_binocucomCompassLabelWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[0]);
    for (u32 i = 1; i < COMPASS_POINT_COUNT; i++) {
        g_binocucomCompassLabelWidth = MaxF(MeasureFontString(self->compassFont, g_binocucomCompassPoints[i]),
                                            g_binocucomCompassLabelWidth);
    }
#endif
    self->state = BINOCUCOM_STATE_NONE;
    self->sequence = NULL;
    SetBinocucomState(self, BINOCUCOM_STATE_OFF);

    // The lens mask, built once: a band from the top of the screen down to the top edge, and one from
    // the bottom up to the bottom edge.
    PushBackMemoryMark();
    f32 stepWidth = 1.0f / NOTCHED_EDGE_STEPS;
    GifWriter gs;
    UsePacketBufferMemory(&gs, LENS_MASK_PACKET_QWORDS, AllocateBackMemory(LENS_MASK_PACKET_QWORDS * 16));
    BeginGifTag(&gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(&gs, GS_TEST_1, GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(&gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    GsColor maskColor = g_binocucomMaskColor;
    maskColor.a = 0x60;
    AddGifRgbaEntry(&gs, maskColor.word);
    BeginGifTag(&gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 1, GIF_REG_XYZF2);
    InitNotchedEdge(&g_binocucomTopEdge, &g_binocucomTopEdgeParabola, 0.171875f, 40.0f, NOTCHED_EDGE_STEPS);
    InitNotchedEdge(&g_binocucomBottomEdge, &g_binocucomBottomEdgeParabola, 0.171875f, -60.0f, NOTCHED_EDGE_STEPS);
    InitNotchedEdge(&g_binocucomReticleEdge, &g_binocucomReticleParabola, 0.2857143f, 8.0f, NOTCHED_EDGE_STEPS);
    s32 i;
    f32 u;
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_TOP_Y), GS_DEPTH_NEAREST, 0);
    for (u = stepWidth, i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 x = u * SCREEN_WIDTH;
        f32 y = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        u += stepWidth;
        s32 gsX = ScreenToGs::X(x);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(y), GS_DEPTH_NEAREST, 0);
    }
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_TOP_Y), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y), GS_DEPTH_NEAREST, 0);
    u = stepWidth;
    for (i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 x = u * SCREEN_WIDTH;
        f32 y = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        u += stepWidth;
        s32 gsX = ScreenToGs::X(x);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(&gs, gsX, ScreenToGs::Y(y), GS_DEPTH_NEAREST, 0);
    }
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y), GS_DEPTH_NEAREST, 0);
    DetachPacketBufferCopy(&gs, &self->lensMaskQwc, NULL, &self->lensMaskPacket, PACKET_MEMORY_SCREEN);
    PopBackMemoryMark();
}

// Draws the compass: tick marks, and the names of the point the camera faces and of its neighbors,
// sliding with the heading inside a window shaped as a triangle.
void DrawBinocucomCompass(BinocucomScreen* self, GifWriter* gs)
{
    f32 windowLeft = COMPASS_WINDOW_LEFT;
    f32 tickBottom = COMPASS_WINDOW_BOTTOM;
    f32 tickTop = COMPASS_WINDOW_TOP;
    f32 windowWidth = COMPASS_WINDOW_RIGHT - COMPASS_WINDOW_LEFT;
    f32 tickSpacing = 0.1f;     // of the window's width
    f32 tickWidth = 7.5200005f;

    // Marks the window: clears the destination alpha of the compass's strip, then sets it inside the
    // triangle.
    BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 6,
                GIF_REGS6(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_DEST, GS_BLEND_DEST));
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_COMPASS);
    AddGifRgbaEntry(gs, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(COMPASS_WINDOW_LEFT), ScreenToGs::Y(COMPASS_WINDOW_TOP), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(COMPASS_WINDOW_RIGHT), ScreenToGs::Y(COMPASS_WINDOW_BOTTOM), 0, 0);
    BeginGifTag(gs, GS_PRIM_TRIANGLE | GS_PRIM_BLEND, 4,
                GIF_REGS4(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRgbaEntry(gs, COMPASS_WINDOW_MARK);
    AddGifXyzfEntry(gs, ScreenToGs::X(COMPASS_WINDOW_LEFT), ScreenToGs::Y(COMPASS_WINDOW_TOP), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(COMPASS_WINDOW_RIGHT), ScreenToGs::Y(COMPASS_WINDOW_TOP), 0, 0);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_CENTER_X), ScreenToGs::Y(COMPASS_WINDOW_BOTTOM), 0, 0);

    BeginGifTag(gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COMPASS_WINDOW);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, *(const u32*)&g_binocucomDarkBlue);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 1, GIF_REG_XYZF2);
    for (s32 i = 0; i < COMPASS_TICK_COUNT; i++) {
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

    // Each point owns the 45 degrees centered on it. The names stand centered in slots of one width,
    // the faced point's slot passing the screen's center as the camera turns across its sector.
    f32 leftShare = 0.5f;
    f32 labelTop = 6.0f;
    f32 heading = WrapModulo(g_camera->targetController.yaw + PI / 8.0f, 2.0f * PI);
    f32 slotWidth = g_binocucomCompassLabelWidth + 4.0f;
    s32 faced = (s32)(heading / (PI / 4.0f));
    s32 previous = (faced + COMPASS_POINT_COUNT - 1) & (COMPASS_POINT_COUNT - 1);
    s32 next = (faced + 1) & (COMPASS_POINT_COUNT - 1);
    f32 acrossSector = WrapModulo(heading, PI / 4.0f) / (PI / 4.0f);
#ifdef VERSION_EU
    PalTextReader facedText(((s32*)g_binocucomCompassPoints)[faced], self->compassFont, 0);
    PalTextReader previousText(((s32*)g_binocucomCompassPoints)[previous], self->compassFont, 0);
    PalTextReader nextText(((s32*)g_binocucomCompassPoints)[next], self->compassFont, 0);
    f32 facedWidth = SumTextWidth(&facedText);
    f32 slide = acrossSector * slotWidth;
    f32 previousWidth = SumTextWidth(&previousText);
    f32 nextWidth = SumTextWidth(&nextText);
#else
    f32 facedWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[faced]);
    f32 slide = acrossSector * slotWidth;
    f32 previousWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[previous]);
    f32 nextWidth = MeasureFontString(self->compassFont, g_binocucomCompassPoints[next]);
#endif
    f32 previousMargin = (slotWidth - previousWidth) * 0.5f;
    f32 facedMargin = (slotWidth - facedWidth) * leftShare;
    f32 nextMargin = (slotWidth - nextWidth) * leftShare;
    f32 facedX = SCREEN_CENTER_X - (slide - facedMargin);
    f32 previousX = (SCREEN_CENTER_X - slotWidth) - (slide - previousMargin);
    f32 nextX = (slotWidth + SCREEN_CENTER_X) - (slide - nextMargin);

    MenuLayout layout(0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, TEXT_COLOR_NO_TINT, TEXT_ALIGN_START, TEXT_ALIGN_START);
    layout.h = (f32)self->compassFont->height * self->compassFont->sy;
    layout.w = g_binocucomCompassLabelWidth;
    layout.color = GsColor(g_binocucomBlueColor);
    layout.x = previousX;
    layout.y = labelTop;
#ifdef VERSION_EU
    DrawWrappedAlignedText(&previousText, &layout, NULL, gs);
#else
    DrawFontString(self->compassFont, g_binocucomCompassPoints[previous], &layout, NULL, gs);
#endif
    layout.x = nextX;
    layout.y = labelTop;
#ifdef VERSION_EU
    DrawWrappedAlignedText(&nextText, &layout, NULL, gs);
#else
    DrawFontString(self->compassFont, g_binocucomCompassPoints[next], &layout, NULL, gs);
#endif

    // The faced point brightens as it comes to the center.
    PaddedQuadratic brightness = { 0.0f, 4.0f, -4.0f };
    f32 t = brightness.Eval(acrossSector);
    layout.color = GsColor::Blend(g_binocucomBlueColor, BINOCUCOM_LIGHT_BLUE, t);
    layout.x = facedX;
    layout.y = labelTop;
#ifdef VERSION_EU
    DrawWrappedAlignedText(&facedText, &layout, NULL, gs);
#else
    DrawFontString(self->compassFont, g_binocucomCompassPoints[faced], &layout, NULL, gs);
#endif

    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_FULL_SCREEN);
}

// The glyphs of the button icons' font for the two sticks.
enum { GLYPH_LEFT_STICK = '(', GLYPH_RIGHT_STICK = ')' };

// Fills in a layout for text of one line or for a box, aligned to its top left, and returns it.
static inline TextBoxLayout* SetPlacedLayout(LayoutBuilder* layout, f32 x, f32 y, f32 w, f32 h, s32 colorWord)
{
    layout->Pos(x, y);
    layout->Size(w, h);
    ConstructedRgba color(colorWord);
    layout->Color(&color);
#ifdef VERSION_EU
    layout->SetLines(NULL);
    layout->SetVerticalAlign(TEXT_ALIGN_START);
    layout->SetVerticalPlacement(TEXT_ALIGN_START);
#else
    layout->SetHorizontalAlign(TEXT_ALIGN_START);
    layout->SetVerticalAlign(TEXT_ALIGN_START);
#endif
    return layout;
}

static inline void AlignText(TextBoxLayout* layout, s32 horizontal, s32 vertical)
{
    layout->horizontalAlign = horizontal;
    layout->verticalAlign = vertical;
}

static inline void AlignText(TextBoxLayout* layout, s32 horizontal)
{
    layout->horizontalAlign = horizontal;
}

// Draws the zoom gauge, a stack of bands narrowing upward and lit up to the camera's zoom, and,
// while Sly looks, what the two sticks do.
void DrawBinocucomZoomGaugeAndStickHints(BinocucomScreen* self, GifWriter* gs)
{
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 5,
                GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    for (s32 i = 0; i < ZOOM_GAUGE_BANDS; i++) {
        f32 zoom = g_camera->targetController.zoomFraction;
        const GsColor* const lit = &g_binocucomBlueColor;
        const GsColor* const dim = &g_binocucomDarkBlue;
        f32 bandHeight = 1.0f / 15.0f;
        f32 gaugeBottom = ZOOM_GAUGE_BOTTOM;
        f32 meanWeight = 0.5f;
        f32 bandStart = (f32)i * (1.0f / 9.0f);
        f32 bandEnd = bandStart + bandHeight;
        f32 bottomHalfWidth = (1.0f - bandStart) * 55.0f - 9.0f;
        f32 topHalfWidth = ((1.0f - bandEnd) * 55.0f + 1.0f) - 9.0f;
        f32 bottomY = gaugeBottom - bandStart * 60.0f;
        f32 topY = gaugeBottom - bandEnd * 60.0f;
        GsColor color = (bandStart + bandEnd) * meanWeight <= zoom ? *lit : *dim;
        AddGifRgbaEntry(gs, color.word);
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
    // The glyph of each stick, larger while it is pushed, with "Move" and "Zoom" outside them.
    char glyph[16];
    LayoutBuilder layout;
    f32 rowY = STICK_HINTS_Y;
    SetPlacedLayout(&layout, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, TEXT_COLOR_NO_TINT);
    PadRecord* pad = (g_padRouting & PAD_ROUTING_PLAYER) ? &g_padRecord : &g_blankPadRecord;
    Font* glyphFont = GetFontById(FONT_ID_BUTTON_ICONS);
    Font* textFont = GetFontById(FONT_ID_DEFAULT);
    FormatToString(glyph, "%c", GLYPH_LEFT_STICK);
    AlignText(&layout, TEXT_ALIGN_CENTER, TEXT_ALIGN_CENTER);
    layout.w = 0.0f;
    layout.h = 0.0f;
    f32 glyphScale = 0.4f;
    if (self->open != 0 && pad->stickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 265.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, &layout, NULL, gs);
    PopFontScale(glyphFont);
    FormatToString(glyph, "%c", GLYPH_RIGHT_STICK);
    glyphScale = 0.4f;
    if (self->open != 0 && pad->secondStickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 375.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, &layout, NULL, gs);
    PopFontScale(glyphFont);
    layout.color = BINOCUCOM_LIGHT_BLUE;
    PushFontScale(textFont, 0.6f, 0.6f);
    AlignText(&layout, TEXT_ALIGN_END);
    layout.x = (f32)((s32)SCREEN_CENTER_X - g_binocucomStickHintOffset);
    layout.y = rowY;
#ifdef VERSION_EU
    PalTextReader moveText(PAL_TEXT_BINOCUCOM_MOVE, textFont, 0);
    DrawWrappedAlignedText(&moveText, &layout, NULL, gs);
#else
    DrawFontString(textFont, "Move", &layout, NULL, gs);
#endif
    AlignText(&layout, TEXT_ALIGN_START);
    layout.x = (f32)(g_binocucomStickHintOffset + (s32)SCREEN_CENTER_X);
    layout.y = rowY;
#ifdef VERSION_EU
    PalTextReader zoomText(PAL_TEXT_BINOCUCOM_ZOOM, textFont, 0);
    DrawWrappedAlignedText(&zoomText, &layout, NULL, gs);
#else
    DrawFontString(textFont, "Zoom", &layout, NULL, gs);
#endif
    PopFontScale(textFont);
}

// Draws the reticle, larger as the camera zooms in: two brackets, and rows of ticks (which the
// turret's sight does without), in colors that run along it as a wave.
void DrawBinocucomReticle(BinocucomScreen* self, GifWriter* gs)
{
    GsColor darkColor;
    GsColor brightColor;
    f32 centerX;
    f32 centerY;
    f32 tickX;
    f32 tickY;

    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_RETICLE);

    // The colors run faster while the right stick zooms, backward when it is pulled down.
    PadRecord* pad = (g_padRouting & PAD_ROUTING_PLAYER) ? &g_padRecord : &g_blankPadRecord;
    f32 phaseSpeed = 3.0f;
    if (pad->secondStickY > 0.0f) {
        phaseSpeed = 6.0f;
    } else if (pad->secondStickY < 0.0f) {
        phaseSpeed = -6.0f;
    }
    self->colorPhase = WrapAngle(self->colorPhase + g_gameClock.dt * phaseSpeed);

    u8 alpha = (s32)(g_camera->targetController.zoomFraction * 24.999f) + 0x30;
    switch (self->reticlePalette) {
    case RETICLE_PALETTE_BLUE:
        if (self->state == BINOCUCOM_STATE_TURRET_SIGHT) {
            GsColor color = g_binocucomReticleLightGray;
            color.a = alpha;
            darkColor = color;
            color = g_binocucomReticleWhite;
            color.a = alpha;
            brightColor = color;
        } else {
            GsColor color = g_binocucomDarkBlue;
            color.a = alpha;
            darkColor = color;
            color = g_binocucomBlueColor;
            color.a = alpha;
            brightColor = color;
        }
        break;
    case RETICLE_PALETTE_YELLOW: {
        GsColor color = g_binocucomReticleDarkYellow;
        color.a = alpha;
        darkColor = color;
        color = g_binocucomReticleYellow;
        color.a = alpha;
        brightColor = color;
        break;
    }
    case RETICLE_PALETTE_RED: {
        GsColor color = g_binocucomReticleDarkRed;
        color.a = alpha;
        darkColor = color;
        color = g_binocucomReticleOrange;
        color.a = alpha;
        brightColor = color;
        break;
    }
    }

    GetBinocucomReticleCenter(self, &centerX, &centerY);
    f32 scale = g_camera->targetController.zoomFraction + 1.0f;

    f32 stepWidth = 1.0f / NOTCHED_EDGE_STEPS;
    f32 wavelength = 256.0f;
    f32 sideWavelength = 512.0f;
    f32 wave = ColorWaveAt(-8.0f, wavelength, self->colorPhase);
    GsColor innerColor = GsColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
    wave = ColorWaveAt(-18.0f, wavelength, self->colorPhase);
    GsColor outerColor = GsColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
    f32 left = centerX - scale * 35.0f;
    f32 right = left + scale * 70.0f;

    // Two brackets along the reticle's edge, above the center and mirrored below it.
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));

    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY + scale * -8.0f), 0, 0);
    AddGifRgbaEntry(gs, innerColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY + scale * -3.0f), 0, 0);
    f32 u = stepWidth;
    for (s32 i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 x = left + scale * u * 70.0f;
        u += stepWidth;
        f32 outerY = centerY + scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
        f32 innerY = outerY + scale * 5.0f;
        AddGifRgbaEntry(gs, outerColor.word);
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(outerY), 0, 0);
        AddGifRgbaEntry(gs, innerColor.word);
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY + scale * -8.0f), 0, 0);
    AddGifRgbaEntry(gs, innerColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY + scale * -4.0f), 0, 0);

    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY - scale * -8.0f), 0, 0);
    AddGifRgbaEntry(gs, innerColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(left), ScreenToGs::Y(centerY - scale * -3.0f), 0, 0);
    u = stepWidth;
    for (s32 i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 x = left + scale * u * 70.0f;
        u += stepWidth;
        f32 outerY = centerY - scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
        f32 innerY = outerY - scale * 5.0f;
        AddGifRgbaEntry(gs, outerColor.word);
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(outerY), 0, 0);
        AddGifRgbaEntry(gs, innerColor.word);
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY - scale * -8.0f), 0, 0);
    AddGifRgbaEntry(gs, innerColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(right), ScreenToGs::Y(centerY - scale * -4.0f), 0, 0);

    // The ticks, upright ones out to either side of the center and flat ones above and below it.
    if (self->state != BINOCUCOM_STATE_TURRET_SIGHT) {
        tickX = 41.0f;
        tickY = -5.0f;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 5,
                    GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
        for (s32 n = 0; n < 64; n++) {
            f32 x, y;
            f32 tickWave = ColorWaveAt(tickX, sideWavelength, self->colorPhase);
            x = centerX + scale * tickX;
            y = centerY + scale * tickY;
            GsColor color = GsColor::Blend(darkColor, brightColor, 0.5f - tickWave * 0.5f);
            AddGifRgbaEntry(gs, color.word);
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
        for (s32 n = 0; n < 32; n++) {
            f32 x, y;
            f32 tickWave = ColorWaveAt(tickY, wavelength, self->colorPhase);
            x = centerX + scale * tickX;
            y = centerY + scale * tickY;
            GsColor color = GsColor::Blend(darkColor, brightColor, 0.5f - tickWave * 0.5f);
            AddGifRgbaEntry(gs, color.word);
            AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
            AddGifXyzfEntry(gs, ScreenToGs::X(x + scale * 10.0f), ScreenToGs::Y(y + scale * 2.0f), 0, 0);
            y = centerY - scale * tickY;
            x = centerX + scale * tickX;
            AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
            AddGifXyzfEntry(gs, ScreenToGs::X(x + scale * 10.0f), ScreenToGs::Y(y - scale * 2.0f), 0, 0);
            tickY += 8.0f;
        }
    }

    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, BINOCUCOM_SCISSOR_FULL_SCREEN);
}

// Draws the rim: two strips along each edge of the lens view, shaded between three blues that turn
// with the color wave.
void DrawBinocucomRim(BinocucomScreen* self, GifWriter* gs)
{
    GsColor outerColor;
    GsColor middleColor;
    GsColor edgeColor;
    f32 stepWidth = 1.0f / NOTCHED_EDGE_STEPS;
    f32 t = 0.5f - Cosine(self->colorPhase) * 0.5f;
    outerColor = GsColor::Blend(g_binocucomDarkBlue, g_binocucomBlueColor, t);
    t = 0.5f - Cosine(self->colorPhase + PI / 2.0f) * 0.5f;
    middleColor = GsColor::Blend(g_binocucomDarkBlue, g_binocucomBlueColor, t);
    t = 0.5f - Cosine(self->colorPhase + PI) * 0.5f;
    edgeColor = GsColor::Blend(g_binocucomDarkBlue, g_binocucomBlueColor, t);

    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_ANTIALIAS, 2,
                GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));

    AddGifRgbaEntry(gs, edgeColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_TOP_Y), 0, 0);
    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_TOP_Y + 4.0f), 0, 0);
    f32 u = stepWidth;
    for (s32 i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY + 4.0f;
        AddGifRgbaEntry(gs, edgeColor.word);
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(edgeY), 0, 0);
        AddGifRgbaEntry(gs, middleColor.word);
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, edgeColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_TOP_Y), 0, 0);
    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_TOP_Y + 4.0f), 0, 0);

    AddGifRgbaEntry(gs, edgeColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y), 0, 0);
    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);
    u = stepWidth;
    for (s32 i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY - 4.0f;
        AddGifRgbaEntry(gs, edgeColor.word);
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(edgeY), 0, 0);
        AddGifRgbaEntry(gs, middleColor.word);
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, edgeColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y), 0, 0);
    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);

    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_TOP_Y + 4.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_TOP_Y + 8.0f), 0, 0);
    u = stepWidth;
    for (s32 i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY + 4.0f;
        f32 outerY = innerY + 4.0f;
        AddGifRgbaEntry(gs, middleColor.word);
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
        AddGifRgbaEntry(gs, outerColor.word);
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(outerY), 0, 0);
    }
    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_TOP_Y + 4.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_TOP_Y + 8.0f), 0, 0);

    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfNoDrawEntry(gs, ScreenToGs::X(0.0f), ScreenToGs::Y(LENS_BOTTOM_Y - 8.0f), 0, 0);
    u = stepWidth;
    for (s32 i = 1; i < NOTCHED_EDGE_STEPS; i++) {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY - 4.0f;
        f32 outerY = innerY - 4.0f;
        AddGifRgbaEntry(gs, middleColor.word);
        s32 gsX = ScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(innerY), 0, 0);
        AddGifRgbaEntry(gs, outerColor.word);
        AddGifXyzfEntry(gs, gsX, ScreenToGs::Y(outerY), 0, 0);
    }
    AddGifRgbaEntry(gs, middleColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y - 4.0f), 0, 0);
    AddGifRgbaEntry(gs, outerColor.word);
    AddGifXyzfEntry(gs, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(LENS_BOTTOM_Y - 8.0f), 0, 0);
}

// Compares objects by their distance from the camera, to sort the farthest first.
s32 CompareObjectsFarthestFirst(const void* first, const void* second)
{
    Vec4 positionA;
    Vec4 positionB;
    ConvertPositionToWorld(*(BaseObject* const*)first, &positionA);
    ConvertPositionToWorld(*(BaseObject* const*)second, &positionB);
    u128 camera = Vu0::Q(g_camera->position);
    u128 toA = Vu0::Sub(camera, Vu0::Q(positionA));
    u128 toB = Vu0::Sub(camera, Vu0::Q(positionB));
    s32 aIsNearer = Vu0::ToFloat(Vu0::Dot(toA, toA)) < Vu0::ToFloat(Vu0::Dot(toB, toB));
    return aIsNearer == 0 ? -1 : 1;
}

// Sets a layout to the whole screen, with no tint, aligned to the top left.
static inline void ResetLabelLayout(LayoutBuilder* layout)
{
    layout->Pos(0.0f, 0.0f);
    layout->Size(SCREEN_WIDTH, SCREEN_HEIGHT);
#ifdef VERSION_EU
    ConstructedRgba color(TEXT_COLOR_NO_TINT);
#else
    Rgba color;
    color.word = TEXT_COLOR_NO_TINT;
#endif
    layout->Color(&color);
#ifdef VERSION_EU
    layout->SetLines(NULL);
    layout->SetVerticalAlign(TEXT_ALIGN_START);
    layout->SetVerticalPlacement(TEXT_ALIGN_START);
#else
    layout->SetHorizontalAlign(TEXT_ALIGN_START);
    layout->SetVerticalAlign(TEXT_ALIGN_START);
#endif
}

// Draws the labels in view (BinocucomLabel): each one's text in a box beside its place on the
// screen, with a line down to it. The one nearest the focus point is larger and brighter.
void DrawBinocucomLabels(BinocucomScreen* self, GifWriter* gs)
{
    BinocucomLabel* labels[MAX_SHOWN_LABELS];
    Vec4 position;
    Vec4 projected;
    s32 shown = 0;
    s32 i;
    BinocucomLabel* focused = NULL;
    s32 count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_WORLD, CLASS_BINOCUCOM_LABEL, NULL,
                                     ARRAY_COUNT(labels), labels);
    SortElements(labels, count, sizeof(labels[0]), CompareObjectsFarthestFirst);
    f32 focusedDistance = F32_MAX;
    for (i = 0; i < count; i++) {
        BinocucomLabel* label = labels[i];
        ConvertPositionToWorld(label, &position);
        Camera* camera = g_camera;
        Vu0::Vec fromCamera = Vu0::Sub(Vu0::Vec::Of(position), Vu0::Vec::Of(camera->position));
        if (Vu0::ToFloat(Vu0::Length(fromCamera)) > BINOCUCOM_LABEL_RANGE) {
            continue;
        }
        u128 ones = Vu0::Ones();
        Vu0::Vec zero = Vu0::Vec::Scalar(0.0f);
        if ((Vu0::PlaneSigns(Vu0::Vec::Of(camera->planes[0]).q, Vu0::Vec::Of(camera->planes[1]).q,
                             Vu0::Vec::Of(camera->planes[2]).q, fromCamera.q, ones, zero.q)
             ^ CAMERA_ALL_PLANES_INSIDE) != 0) {
            ResetBinocucomLabel(label);
        } else {
            labels[shown++] = label;
            ProjectPointToCamera(g_camera, &position, &projected);
            Vu0::Vec fromFocus = Vu0::Sub(Vu0::Vec::Of(projected), Vu0::Vec::Of(g_binocucomLabelFocusPoint));
            f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromFocus, fromFocus)));
            if (distance < focusedDistance) {
                focused = label;
                focusedDistance = distance;
            }
        }
    }
    for (i = 0; i < shown; i++) {
        BinocucomLabel* label = labels[i];
        ConvertPositionToWorld(label, &position);
#ifdef VERSION_EU
        LayoutBuilder layout;
        FrameStyle style;
#else
        // The text, its underscores turned to spaces.
        char text[256];
        LayoutBuilder layout;
        const char* source = (const char*)label->text;
        char* dest = text;
        for (; *source != 0; source++) {
            if (*source == '_') {
                *dest = ' ';
            } else {
                *dest = *source;
            }
            dest++;
            if ((u32)(dest - text) >= sizeof(text) - 1) {
                break;
            }
        }
        *dest = 0;
#endif
        const PaddedQuadratic* alphaCurve = &g_binocucomLabelAlphaCurve;
        const ValueRange* unitRange = &g_unitRange;
        ProjectPointToCamera(g_camera, &position, &projected);
        u128 fromCenter = Vu0::Q(projected);
        f32 distance = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(fromCenter, fromCenter)));
        f32 alpha = unitRange->Limit(alphaCurve->Eval(distance));
        if (label != focused) {
            alpha *= g_binocucomLabelUnfocusedAlpha;
        }
        label->labelAlpha = ApproachValueWithRamp(label->labelAlpha, alpha, g_gameClock.step,
                                                  &g_binocucomLabelAlphaRamp, NULL);
        label->labelScale = ApproachValueWithRamp(label->labelScale,
                                                  label == focused ? g_binocucomLabelFocusedScale
                                                                   : g_binocucomLabelUnfocusedScale,
                                                  g_gameClock.step, &g_binocucomLabelScaleRamp, NULL);
        PushFontScale(self->font, label->labelScale, label->labelScale);
        ResetLabelLayout(&layout);
#ifdef VERSION_EU
        PalTextReader reader((u16*)label->text, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, g_binocucomLabelWidth * label->labelScale);
        f32 height = self->lines.height;
#else
        f32 height = MeasureFontStringHeight(self->font, text, g_binocucomLabelWidth * label->labelScale);
#endif
        f32 x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X + g_binocucomLabelOffsetX * label->labelScale;
        f32 y = projected.y * -SCREEN_CENTER_Y + SCREEN_CENTER_Y + g_binocucomLabelOffsetY * label->labelScale - height;
        layout.x = x;
        layout.y = y;
        layout.w = g_binocucomLabelWidth * label->labelScale;
        layout.h = height;
#ifdef VERSION_EU
        layout.lines = &self->lines;
        style = g_binocucomLabelStyle;
#else
        FrameStyle style(g_binocucomLabelStyle);
#endif
        style.font = GetFontById(FONT_ID_COUNTER);
        style.color.a = (s32)(alpha * (f32)style.color.a);
        style.paddingX *= label->labelScale;
        style.paddingY *= label->labelScale;
        DrawFrameStyleBox(&style, &layout, gs);
        layout.color.a = (s32)(alpha * (f32)layout.color.a);
#ifdef VERSION_EU
        DrawWrappedAlignedText(&reader, &layout, NULL, gs);
#else
        DrawFontString(self->font, text, &layout, NULL, gs);
#endif
        BeginGifTag(gs, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 3,
                    GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRgbaEntry(gs, self->frame->color.word);
#ifdef VERSION_EU
        AddGifXyzfEntry(gs, ScreenToGs::X(x + g_binocucomLabelLeaderOffsetX * label->labelScale),
                        ScreenToGs::Y(y + self->lines.height + g_binocucomLabelLeaderOffsetY * label->labelScale), 0, 0);
#else
        AddGifXyzfEntry(gs, ScreenToGs::X(x + g_binocucomLabelLeaderOffsetX * label->labelScale),
                        ScreenToGs::Y(y + height + g_binocucomLabelLeaderOffsetY * label->labelScale), 0, 0);
#endif
        y = projected.y * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
        x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X;
        AddGifXyzfEntry(gs, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
        PopFontScale(self->font);
    }
}

// Draws what the vault rewards add to the view: the labels, for the Computer Hacking reward, and
// for the episode's blueprints an arrow toward each side a clue bottle or breakable lies off screen.
void DrawBinocucomRewardOverlays(BinocucomScreen* self, GifWriter* gs)
{
    if (self->state == BINOCUCOM_STATE_LOOK) {
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            DrawBinocucomLabels(self, gs);
        }
        u32 mask;
        GetEpisodeBlueprintsReward(&mask);
        if (GetUsableVaultRewards() & mask) {
            Rgba paleOlive;
            Rgba darkOlive;
            Rgba gray;
            Rgba color;
            paleOlive.word = 0xFF408080;
            darkOlive.word = 0xFF406060;
            gray.word = 0xFF404040;
            f32 pulse = Cosine(g_gameClock.time * g_binocucomArrowPulseRate) * 0.5f + 0.5f;
            // An arrow fades from gray to a pulse between the two olives while it is wanted.
            for (u32 i = 0; i < BINOCUCOM_ARROW_COUNT; i++) {
                f32 glow = ApproachValueWithRamp(self->arrowGlow[i], self->arrowWanted[i] ? 1.0f : 0.0f, g_gameClock.dt,
                                                  &g_binocucomArrowGlowRamp, NULL);
                self->arrowGlow[i] = glow;
                for (s32 channel = 0; channel < 4; channel++) {
                    color.channel[channel] = (s32)((1.0f - glow) * (f32)gray.channel[channel]
                                                   + glow * pulse * (f32)darkOlive.channel[channel]
                                                   + glow * (1.0f - pulse) * (f32)paleOlive.channel[channel]);
                }
                color.a = (color.a + 1) >> 1;
                BeginGifTag(gs, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 5,
                            GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
                AddGifRgbaEntry(gs, color.word);
                for (s32 corner = 0; corner < 4; corner++) {
                    s32 gsX = ScreenToGs::X(g_binocucomArrowCornersX[i][corner] + SCREEN_CENTER_X);
                    s32 gsY = ScreenToGs::Y(g_binocucomArrowCornersY[i][corner] + (SCREEN_HEIGHT - 77.0f));
                    AddGifXyzfEntry(gs, gsX, gsY, 0, 0);
                }
            }
        }
    }
}

// Sets the speed of the animations that stand still while the Binocucom's screen shows, if the level has
// any.
static inline void SetFrozenAnimationsSpeed(f32 speed)
{
    Animation* group = (Animation*)FindFirstObjectById(g_currentWorld,
                                                       OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD,
                                                       FROZEN_ANIMATIONS_ID, NULL);
    if (group) {
        ListFrame frame;
        BeginListWalk(&frame, &group->players);
        AnimationPlayer* player;
        while ((player = NextInList<AnimationPlayer>(&frame))) {
            SetAnimationPlayerSpeed(player, speed);
        }
        EndListWalk(&frame);
    }
}

// Changes the screen's mode. The world's frozen animations stand still while it shows.
void SetBinocucomScreenMode(BinocucomScreen* self, s32 mode)
{
    if (mode == self->mode) {
        return;
    }
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        SetFrozenAnimationsSpeed(0.0f);
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        SetFrozenAnimationsSpeed(1.0f);
    }
    SetScreenElementMode(self, mode);
}

// Changes what the screen shows, with the sounds of raising and lowering the Binocucom.
void SetBinocucomState(BinocucomScreen* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    switch (self->state) {
    case BINOCUCOM_STATE_OFF:
        ClearBinocucomScreen(self);
        break;
    case BINOCUCOM_STATE_LOOK:
        PlaySoundEffect(SOUND_EFFECT_BINOCUCOM_LOWER);
        break;
    case BINOCUCOM_STATE_CONVERSATION:
        break;
    }
    switch (state) {
    case BINOCUCOM_STATE_LOOK:
        PlaySoundEffect(SOUND_EFFECT_BINOCUCOM_RAISE);
        self->state = state;
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION: {
        LocationCaption* caption = &g_locationCaption;
        STORE_WORD(&caption->announcing, 0);
        caption->vt->hide(caption);
        self->state = state;
        break;
    }
    default:
        self->state = state;
        break;
    }
    self->stateSince = g_gameTime;
}

// What a kind of object with markers supplies: a function that finds an object's position and radius, and
// one that lists the points of its marker's effect (Effect::points).
typedef void (*MarkerPositionFn)(PlacedObject* target, Vec4* position, f32* radius);
typedef s32 (*MarkerPointsFn)(void* source, s32 maxPoints, void* points);

// Compares marker candidates by distance, to sort the nearest first and detached objects last.
s32 CompareMarkerCandidates(MarkerCandidate* a, MarkerCandidate* b)
{
    if (!IsObjectAttached(a->target)) {
        return 1;
    }
    if (!IsObjectAttached(b->target)) {
        return -1;
    }
    if (a->distance < b->distance) {
        return -1;
    }
    return 1;
}

// The same for clue bottles, those already found last.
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

// Keeps the markers of one kind of object: the nearest `limit` of them within range get one while in
// view, and light the arrow of their side while off screen. The markers of the others fade out.
void UpdateBinocucomMarkersOfKind(BinocucomScreen* self, s32 kind, MarkerPositionFn getPosition, MarkerPointsFn getPoints,
                                  s32 limit, BaseObject* markerObject, f32 range)
{
    MarkerCandidate candidates[MAX_MARKER_CANDIDATES];
    Collider* objects[MAX_MARKER_CANDIDATES];
    Vec4 offset;
    s32 wanted;
    s32 i;
    s32 count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, kind,
                                     NULL, MAX_MARKER_CANDIDATES, objects);
    MarkerCandidate* candidate;
    for (i = 0; i < count; i++) {
        candidate = &candidates[i];
        candidate->target = objects[i];
        getPosition(candidate->target, &candidate->position, &candidate->radius);
        candidate->distance = Vu0::Distance(candidate->position, g_camera->position) - candidate->radius;
    }
    HeapSortRecords(candidates, count, sizeof(MarkerCandidate),
                    (SortCompareFn)(kind == CLASS_CLUE_BOTTLE ? CompareClueBottleCandidates : CompareMarkerCandidates));
    // Bug: this also puts out the arrows lit for the kind updated before this one.
    FillMemory(self->arrowWanted, 0, sizeof(self->arrowWanted));
    s32 mayStart = g_binocucomMarkerInterval < g_gameClock.time - self->lastMarkerTime;
    for (i = 0; i < count; i++) {
        candidate = &candidates[i];
        if (kind == CLASS_CLUE_BOTTLE) {
            GetClueBottleFound((ClueBottle*)candidate->target, &wanted);
            wanted = wanted == 0 && self->state == BINOCUCOM_STATE_LOOK && i < limit && candidate->distance < range;
        } else {
            wanted = self->state == BINOCUCOM_STATE_LOOK && IsObjectAttached(candidate->target) && i < limit
                && candidate->distance < range;
        }
        Camera* camera = g_camera;
        u128 ones = Vu0::Ones();
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(candidate->position), Vu0::Q(camera->position));
        u32 outside = Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]),
                                      Vu0::Q(offset), ones, Vu0::LoadScalar(candidate->radius)) ^ CAMERA_ALL_PLANES_INSIDE;
        s32 inView = outside == 0;
        // One off screen lights the arrow of its side: its heading and elevation from the camera's
        // pass the view's edge there.
        if (wanted && !inView) {
            f32 heading = ArctangentOfRatio(offset.y, offset.x);
            u128 flat = Vu0::Q(offset);
            f32 worldElevation = ArctangentOfRatio(offset.z, Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(flat, flat))));
            heading = WrapAngle(heading - g_camera->targetController.yaw);
            f32 elevation = WrapAngle(worldElevation - g_camera->targetController.pitch);
            if (g_camera->fieldOfView * (g_camera->aspectRatio * 0.45f) < heading) {
                self->arrowWanted[BINOCUCOM_ARROW_LEFT] = 1;
            } else if (heading < g_camera->fieldOfView * (g_camera->aspectRatio * -0.45f)) {
                self->arrowWanted[BINOCUCOM_ARROW_RIGHT] = 1;
            } else if (g_camera->fieldOfView * 0.45f < elevation) {
                self->arrowWanted[BINOCUCOM_ARROW_UP] = 1;
            } else if (elevation < g_camera->fieldOfView * -0.45f) {
                self->arrowWanted[BINOCUCOM_ARROW_DOWN] = 1;
            }
        }
        Effect* effect = NULL;
        s32 slot;
        for (slot = 0; slot < self->markerCount; slot++) {
            if (self->markers[slot].target == candidate->target) {
                effect = self->markers[slot].effect;
                break;
            }
        }
        if (effect) {
            if (!wanted) {
                SetDashedOutlinePhase(effect, DASHED_OUTLINE_FADE_OUT);
                CopyMemory(&self->markers[slot], &self->markers[slot + 1],
                           (self->markerCount - slot - 1) * sizeof(BinocucomMarker));
                self->markerCount--;
            }
        } else if (wanted && mayStart && inView) {
            Effect* marker = CreateEffect(EFFECT_KIND_DASHED_OUTLINE, NULL);
            if (marker) {
                mayStart = 0;
                marker->vt->init(marker, &candidate->position, 1.0f, NULL);
                marker->object = markerObject;
                marker->points = getPoints;
                marker->source = candidate->target;
                SetDashedOutlinePhase(marker, DASHED_OUTLINE_FADE_IN);
                self->lastMarkerTime = g_gameClock.time;
                self->markers[self->markerCount].target = candidate->target;
                self->markers[self->markerCount].effect = marker;
                self->markerCount++;
            }
        }
    }
}

// Finds where the marker of a clue bottle or a breakable goes: at the object's position, with no radius.
void GetMarkerTargetPosition(PlacedObject* target, Vec4* position, f32* radius)
{
    *position = target->worldPos;
    *radius = 0.0f;
}

// Lists the points of a marker's effect: the outline of the object's position alone, as the camera sees it.
// Returns their number.
s32 GetMarkerEffectPoints(void* source, s32 maxPoints, void* points)
{
    *(Vec4*)points = ((PlacedObject*)source)->worldPos;
    return ComputeHullSeenFromCamera((Vec4*)points, 1, (HullPoint*)points);
}

// Turns the markers on or off. The markers there were go away, at once with removeNow or else fading out.
void SetBinocucomMarkersOn(BinocucomScreen* self, s32 markersOn, s32 removeNow)
{
    if (markersOn == self->markersOn) {
        return;
    }
    for (s32 i = 0; i < self->markerCount; i++) {
        if (removeNow != 0) {
            RemoveEffect(self->markers[i].effect);
            FillMemory(self->arrowGlow, 0, sizeof(self->arrowGlow));
        } else {
            SetDashedOutlinePhase(self->markers[i].effect, DASHED_OUTLINE_FADE_OUT);
        }
    }
    self->markerCount = 0;
    self->lastMarkerTime = 0.0f;
    FillMemory(self->arrowWanted, 0, sizeof(self->arrowWanted));
    self->markersOn = markersOn;
}

// Keeps markers on the nearest clue bottles and breakables while the episode's blueprints are usable.
void UpdateBinocucomMarkers(BinocucomScreen* self, PadRecord* pad)
{
    u32 blueprints;
    GetEpisodeBlueprintsReward(&blueprints);
    if ((GetUsableVaultRewards() & blueprints) == 0) {
        SetBinocucomMarkersOn(self, 0, 1);
        return;
    }
    SetBinocucomMarkersOn(self, 1, 0);
    if (self->markersOn == 1) {
        UpdateBinocucomMarkersOfKind(self, CLASS_CLUE_BOTTLE, GetMarkerTargetPosition, GetMarkerEffectPoints,
                                     MARKERS_PER_KIND,
                                     g_currentWorld->keyedObjects[WORLD_KEYED_CLUE_BOTTLE_MARKER], F32_MAX);
        UpdateBinocucomMarkersOfKind(self, CLASS_STRIKE_BREAKABLE, GetMarkerTargetPosition, GetMarkerEffectPoints,
                                     MARKERS_PER_KIND, g_currentWorld->keyedObjects[WORLD_KEYED_BREAKABLE_MARKER], F32_MAX);
    }
}

// The screen's pad handler. While Sly looks, the sticks push the reticle, which eases back to its place,
// and turn the compass. The turret's sight stays below the center.
void HandleBinocucomInput(BinocucomScreen* self, PadRecord* pad)
{
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK: {
        Vec4 aim;
        Vec4 target;
        Vec4 eased;
        RampProfileHead activeRamp = g_binocucomAimActiveRamp;
        RampProfileHead idleRamp = g_binocucomAimIdleRamp;
        f32 sideways = ClampBetween(pad->stickX + pad->secondStickX, -1.0f, 1.0f);
        f32 vertical = ClampBetween(pad->stickY, -1.0f, 1.0f);
        if (g_saveData->flags & GAME_FLAG_INVERT_LOOK) {
            vertical = -vertical;
        }
        aim.x = self->aimX;
        aim.y = self->aimY;
        aim.z = 0;
        target.x = sideways * AIM_REACH;
        target.y = vertical * AIM_REACH;
        target.z = 0;
        Vu0::Q(eased) = ApproachPointWithRamp(Vu0::Q(aim), Vu0::Q(target), g_gameClock.dt,
                                       (pad->stickMagnitude + pad->secondStickMagnitude > 0.0001f) ? &activeRamp
                                                                                                   : &idleRamp,
                                       NULL);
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

// How the aim eases: while a stick is pushed, and back to the center once it is released.
extern const RampProfileHead g_binocucomAimActiveRamp = { 80.0f, 50.0f, 0.5f };
extern const RampProfileHead g_binocucomAimIdleRamp = { 250.0f, 200.0f, 0.1f };

// Opens or closes the screen as it becomes the top of the element stack or stops being so: resumes or
// pauses the sequence's voice, and brings back or saves the markers.
void SetBinocucomScreenOpen(BinocucomScreen* self, s32 open)
{
    u32 blueprints;
    BinocucomLabel* labels[MAX_BINOCUCOM_LABELS];
    if (!open == !self->open) {
        return;
    }
    s32 count;
    if (self->sequence && self->sequence->state == SEQUENCE_STATE_RUNNING) {
        if (open != 0) {
            ResumeStreamVoice();
        } else {
            PauseStreamVoice();
        }
    }
    self->open = open;
    self->reticlePalette = RETICLE_PALETTE_BLUE;
    if (open != 0) {
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_SHOWN);
        GetEpisodeBlueprintsReward(&blueprints);
        if ((GetUsableVaultRewards() & blueprints) &&
            (GetUsableVaultRewards() & g_binocucomMarkerRewardMasks[self->savedMarkersOn])) {
            SetBinocucomMarkersOn(self, self->savedMarkersOn, 1);
        }
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_WORLD,
                                         CLASS_BINOCUCOM_LABEL, NULL, MAX_BINOCUCOM_LABELS, labels);
            count = MinInt(count, MAX_BINOCUCOM_LABELS);
            for (s32 i = 0; i < count; i++) {
                ResetBinocucomLabel(labels[i]);
            }
        }
    } else {
        self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
        self->savedMarkersOn = self->markersOn;
        SetBinocucomMarkersOn(self, 0, 1);
    }
}

// Hides the screen at once and stops its sequence.
void ResetBinocucomScreen(BinocucomScreen* self)
{
    ResetScreenElement(self);
    if (self->sequence) {
        SetStepSequenceState(self->sequence, SEQUENCE_STATE_STOPPED);
    }
}

// The text box: its width and the scale of its text, a cutscene's captions being wider and smaller.
#define TEXT_WIDTH 280.0f
#define TEXT_WIDTH_CUTSCENE 380.0f
#define TEXT_SCALE_CUTSCENE 0.8f

// Sets the text to type, wrapped to the text box.
void SetBinocucomText(BinocucomScreen* self, const ElementChar* text)
{
    f32 scale;
    f32 width;

#ifdef VERSION_EU
    if (text && GetWideStringLength(text) != 0) {
        CopyWideString(self->text, text);
#else
    self->lineCount = 0;
    if (text && GetStringLength(text) != 0) {
        CopyString(self->text, text);
#endif
        scale = 1.0f;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            scale = TEXT_SCALE_CUTSCENE;
        }
        PushFontScale(self->font, scale, scale);
        GameTextReader reader(self->text, self->font);
        width = TEXT_WIDTH;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            width = TEXT_WIDTH_CUTSCENE;
        }
#ifdef VERSION_EU
        BreakTextIntoLines(&reader, &self->lines, width);
        PopFontScale(self->font);
#else
        WrapTextLines(&reader, width);
        PopFontScale(self->font);
        RewindTextReader(&reader);
        s32 index = 0;
        s32 c;
        while ((c = ReadTextChar(&reader)) != 0) {
            if (c == '\n') {
                self->lineBreaks[self->lineCount++] = index;
            }
            index++;
        }
#endif
    } else {
        self->text[0] = 0;
    }
    self->textSince = g_gameClock.time;
}

// Returns whether the whole text has been typed.
s32 IsBinocucomTextTyped(BinocucomScreen* self)
{
    if (self->text[0] == 0) {
        return 1;
    }
    GameTextReader reader(self->text, self->font);
    s32 length = CountTextChars(&reader);
    s32 typed = (s32)((g_gameTime - self->textSince) * self->charsPerSecond);
    return typed >= length;
}

// Sets the object the target camera looks at, or null.
void SetBinocucomSubject(BinocucomScreen* self, PlacedObject* subject)
{
    self->subject = subject;
}

// Sets the zoom a step waits for the camera to reach.
void SetBinocucomTargetZoomPercent(BinocucomScreen* self, f32 percent)
{
    self->targetZoom = ClampBetween(percent * 0.01f, 0.0f, 1.0f);
}

// Returns the seconds the screen takes to slide in: none for the view, its conversations and the turret's
// sight, which appear and go at once, and an element's own for the captions.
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

// Returns the seconds the screen takes to slide out, by the same rule.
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

// Returns an alpha faded from a toward b by t.
static inline u8 FadeAlpha(u8 a, u8 b, f32 t)
{
    if (a == b) {
        return b;
    }
    if (a < b) {
        return a + (s32)(t * ((f32)(b - a) + 0.999f));
    }
    return b + (s32)((1.0f - t) * (0.999f - (f32)(b - a)));
}

// The text box, and the button glyph beside it.
#define TEXT_BOX_LEFT 180.0f
#define TEXT_BOX_TOP (SCREEN_HEIGHT - 106.0f)
#define GLYPH_X 482.0f
#define GLYPH_X_CUTSCENE 532.0f
#define GLYPH_Y (SCREEN_HEIGHT - 20.0f)
#ifdef VERSION_EU
#define CUTSCENE_CAPTION_SHIFT_Y 54.0f
#else
#define CUTSCENE_CAPTION_SHIFT_Y 40.0f
#endif
#define TEXT_CURSOR "&.~ffffff|"            // a white bar, in the text's markup

// Draws what the state shows: the view and its overlays or the turret's reticle, the text typed so far in
// its box, and the button a step waits for.
void DrawBinocucomScreen(BinocucomScreen* self)
{
    if (AreMenusClosed() == 0) {
        return;
    }
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
        // The lens mask covers what of the reticle reaches past the view.
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        AddDmaRefTag(&g_gsPacketWriter, self->lensMaskQwc, self->lensMaskPacket);
        DrawBinocucomCompass(self, &g_gsPacketWriter);
        DrawBinocucomZoomGaugeAndStickHints(self, &g_gsPacketWriter);
        DrawBinocucomRim(self, &g_gsPacketWriter);
        DrawBinocucomRewardOverlays(self, &g_gsPacketWriter);
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        break;
    case BINOCUCOM_STATE_TURRET_SIGHT:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        break;
    }
    f32 scale = 1.0f;
    if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        scale = TEXT_SCALE_CUTSCENE;
    }
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->text[0] == 0) {
        return;
    }
    PushFontScale(self->font, scale, scale);
    Rgba color = self->textColor;
    Rgba frameColor;
    if (self->frame) {
        frameColor = self->frame->color;
    } else {
        frameColor.word = 0;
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
        height = 2.0f * lineHeight;
        width = TEXT_WIDTH_CUTSCENE;
        shiftX = -50.0f;
        shiftY = CUTSCENE_CAPTION_SHIFT_Y;
        break;
    }
    LayoutBuilder box;
    SetPlacedLayout(&box, shiftX + TEXT_BOX_LEFT, shiftY + TEXT_BOX_TOP, width, height, TEXT_COLOR_NO_TINT);
    // The text fades in with the speakers' portrait windows.
    f32 fade = 1.0f;
    if (g_leftPortrait.speaker) {
        fade = MinF(g_leftPortrait.blend, fade);
    }
    if (g_rightPortrait.speaker) {
        fade = MinF(g_rightPortrait.blend, fade);
    }
    if (fade < 1.0f) {
        u8 alpha = FadeAlpha(0, color.a, fade);
        Rgba faded = color;
        faded.a = alpha;
        color = faded;
        alpha = FadeAlpha(0, frameColor.a, fade);
        Rgba fadedFrame = frameColor;
        fadedFrame.a = alpha;
        frameColor = fadedFrame;
    }
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->frame) {
        FrameStyle* style = self->frame;
        Rgba saved = style->color;
        style->color = frameColor;
        DrawFrameStyleBox(self->frame, &box, &g_gsPacketWriter);
        self->frame->color = saved;
    }
    // The text typed so far, with a cursor that blinks once all is typed. The text scrolls up as each
    // line past the box's height is typed.
    if (self->text[0] != 0) {
#ifdef VERSION_EU
        PalTextReader all(self->text, self->font, 0);
        s32 total = CountTextChars(&all);
        s32 typed = (s32)((g_gameClock.time - self->textSince) * self->charsPerSecond);
        u16 text[SCREEN_ELEMENT_TEXT_CAPACITY];
        PalTextLines lines = self->lines;
        if (typed >= total) {
            typed = total;
        }
        f32 lineTyped = 0.0f;
        CopyWideString(text, self->text);
        PalTextReader reader(text, self->font, 0);
        TruncateReaderText(&reader, typed);
        if (height < self->h) {
            s32 typedLength = GetTextReaderLength(&reader);
            PalTextLines* p = &lines;
            ASSERT(p->count <= PAL_TEXT_LINE_CAPACITY);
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
#else
        TextReader all(self->text, self->font);
        s32 total = CountTextChars(&all);
        s32 typed = (s32)((g_gameClock.time - self->textSince) * self->charsPerSecond);
        if (typed >= total) {
            typed = total;
        }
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
        char text[SCREEN_ELEMENT_TEXT_CAPACITY];
        CopyString(text, self->text);
        line++;
        TextReader reader(text, self->font);
        TruncateReaderText(&reader, typed);
#endif
        s32 cursor;
        if (typed < total) {
            cursor = 1;
        } else {
            cursor = (s32)(g_gameClock.time * 4.0f) & 1;
        }
#ifdef VERSION_EU
        if (cursor != 0) {
            AppendStringToWide(text, TEXT_CURSOR);
        }
        f32 textHeight = ((f32)lines.count + lineTyped) * ((f32)self->font->height * self->font->sy);
        LayoutBuilder layout;
        f32 noScroll = 0.0f;
        layout.Set(shiftX + TEXT_BOX_LEFT, (shiftY + TEXT_BOX_TOP) - MaxF(noScroll, textHeight - height), width, textHeight,
                   color.word, &lines, TEXT_ALIGN_START, TEXT_ALIGN_START);
        DrawWrappedAlignedText(&reader, &layout, (Vec4U*)&box, &g_gsPacketWriter);
#else
        if (cursor != 0) {
            AppendString(text, TEXT_CURSOR);
        }
        f32 textHeight = ((f32)line + lineTyped) * ((f32)self->font->height * self->font->sy);
        LayoutBuilder layout;
        f32 noScroll = 0.0f;
        layout.Set(shiftX + TEXT_BOX_LEFT, (shiftY + TEXT_BOX_TOP) - MaxF(noScroll, textHeight - height), width, textHeight,
                   color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
        DrawAlignedText(&reader, &layout, (Vec4U*)&box, &g_gsPacketWriter);
#endif
    }
    PopFontScale(self->font);
    // The button a step waits for, pulsing in size.
    if (self->buttonGlyph != 0) {
        char glyph[2] = { self->buttonGlyph, 0 };
        f32 pulse = Cosine(WrapAngle(g_gameTime * 10.0f)) * 0.5f + 0.5f;
        f32 size = (1.0f - pulse) * 0.3f + pulse * 0.4f;
        Font* font = GetFontById(FONT_ID_BUTTON_ICONS);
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
        LayoutBuilder glyphLayout;
        TextBoxLayout* centered = SetPlacedLayout(&glyphLayout, x, y, 0.0f, 0.0f, TEXT_COLOR_NO_TINT);
        centered->horizontalAlign = TEXT_ALIGN_CENTER;
        centered->verticalAlign = TEXT_ALIGN_CENTER;
        DrawFontString(font, glyph, centered, NULL, &g_gsPacketWriter);
        PopFontScale(font);
    }
}

#define RETICLE_CENTER_Y (SCREEN_HEIGHT / 2 - 66.0f)

// Finds the reticle's center on the screen.
void GetBinocucomReticleCenter(BinocucomScreen* self, f32* x, f32* y)
{
    *x = self->aimX + SCREEN_CENTER_X;
    *y = self->aimY + RETICLE_CENTER_Y;
}

// Shows the text of the screen's step sequence and starts it; without one, Sly looks through the
// Binocucom.
void StartBinocucomScreen(BinocucomScreen* self)
{
    if (self->sequence) {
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

// Closes the sequence, whose end turns the screen off, or turns it off.
void EndBinocucomScreen(BinocucomScreen* self)
{
    if (self->sequence) {
        SetStepSequenceState(self->sequence, SEQUENCE_STATE_CLOSING);
    } else {
        SetBinocucomState(self, BINOCUCOM_STATE_OFF);
    }
}

// The text layout's setters (text_box_layout.h).
inline void TextBoxLayout::Pos(f32 x_, f32 y_)
{
    x = x_;
    y = y_;
}

inline void TextBoxLayout::Size(f32 w_, f32 h_)
{
    w = w_;
    h = h_;
}

inline void TextBoxLayout::Color(const Rgba* value)
{
    color = *value;
}

#ifdef VERSION_EU
// PAL's layout has the lines where US has the horizontal alignment, so these two set the lines and the
// horizontal alignment. LayoutBuilder (layout_builder.h) names them by what they set.
inline void TextBoxLayout::SetHorizontalAlign(s32 value)
{
    lines = (PalTextLines*)(uptr)value;
}

inline void TextBoxLayout::SetVerticalAlign(s32 value)
{
    horizontalAlign = value;
}

inline void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 v)
{
    self->verticalAlign = v;
}
#else
inline void TextBoxLayout::SetHorizontalAlign(s32 value)
{
    horizontalAlign = value;
}

inline void TextBoxLayout::SetVerticalAlign(s32 value)
{
    verticalAlign = value;
}
#endif
