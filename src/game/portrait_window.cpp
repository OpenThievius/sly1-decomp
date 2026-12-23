// SPDX-License-Identifier: CC0-1.0
// The speakers' portrait windows (PortraitWindow, screen_element.h): their scan lines and rim, how they
// open and close, and the speaker's talking head drawn through the window or, in a cutscene caption, in
// the level.
#include "common.h"
#include "scalar_math.h"
#include "class_id.h"
#include "game_clock.h"
#include "fpu.h"
#include "packet_writer.h"
#include "screen_element.h"
#include "camera.h"
#include "vu0.h"
#include "pad_record.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/draw_requests.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/packet_writer.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "functions/sound_system.h"
#include "functions/game_clock.h"
#include "functions/memory_set.h"
#include "functions/pad_input.h"
#include "functions/portrait_window.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "functions/world.h"
#include "gs_registers.h"
#include "screen_to_gs.h"
#include "light.h"
#include "caption_speaker.h"
#include "gs_color.h"
#include "draw_requests.h"
#include "deferred_request.h"
#include "faded_transform.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "libm.h"
#include "level_data_ids.h"

// The window: its round edge's radius and rim, and its box while it shows (PORTRAIT_BOX_WIDTH by twice the
// radius, PORTRAIT_RAISE above its place) and in a cutscene caption (the picture between the letterbox's bars).
#ifdef VERSION_EU
#define PORTRAIT_RADIUS 63.152542f
#define PORTRAIT_RIM_WIDTH 2.7457628f
#else
#define PORTRAIT_RADIUS 62.7f
#define PORTRAIT_RIM_WIDTH 3.3000002f
#endif
#define PORTRAIT_BOX_WIDTH 160.0f
#define PORTRAIT_BOX_HEIGHT (2 * PORTRAIT_RADIUS)
#define PORTRAIT_RAISE 20.0f
#define CUTSCENE_PORTRAIT_BOX_WIDTH 640.0f
#define CUTSCENE_PORTRAIT_BOX_HEIGHT 360.0f
// The scan line a sweep of 0 to 1 is at: just under their count, so that a sweep of 1 is the last line.
#define PORTRAIT_SWEEP_LINES (PORTRAIT_SCAN_LINE_COUNT - 0.001f)
// How fast it opens, closes and dims its rim: in 0.2 seconds.
#define PORTRAIT_OPEN_RATE 5.0f

// The scan lines' colors, both nearly transparent, and black at full alpha: the static dots' color, and the
// alpha the mask's end writes back.
#define SCAN_LINE_BLACK 0x30000000
#define SCAN_LINE_GRAY 0x30808080
#define PORTRAIT_OPAQUE_BLACK 0x80000000

// The quadwords of the temporary GS packets of the mask.
#define PORTRAIT_MASK_BEGIN_QUADWORDS 256
#define PORTRAIT_MASK_END_QUADWORDS 512

// The GS settings of the packets: which of color and depth a pixel writes. Every depth test passes; the alpha
// test never does, so that its fail mode picks what is written.
#define PORTRAIT_TEST_DRAW_ALL GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
#define PORTRAIT_TEST_COLOR_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define PORTRAIT_TEST_DEPTH_ONLY GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
// Depth only, and only where the destination's alpha bit is set.
#define PORTRAIT_TEST_DEPTH_ONLY_MARKED GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 1, 1, 1, GS_ZTEST_ALWAYS)
// (0 - 0) * Ad + Cd: the color stays, only the source's alpha is written.
#define PORTRAIT_ALPHA_KEEP_COLOR GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_DEST, GS_BLEND_DEST)
#define PORTRAIT_SCISSOR_FULL_SCREEN GS_SCISSOR(0, GS_FIELD_WIDTH - 1, 0, GS_FIELD_HEIGHT - 1)

extern GsColor g_binocucomBlueColor;
extern GsColor g_binocucomDarkBlue;

// The color a scan line takes at full brightness.
GsColor g_scanLineBrightColor(0x80, 0x80, 0x80, 0x80);
// How far the talking head's light reaches.
LightFalloff g_portraitLightRange = { 500.0f, 2500.0f };

// Sets up the left or right window: its box, its two edges and its scan lines, black and gray by turns.
void InitPortraitWindow(PortraitWindow* self, s32 kind)
{
    self->w = PORTRAIT_BOX_WIDTH;
    self->h = PORTRAIT_BOX_HEIGHT;
    self->rimWidth = self->unusedRimWidth = PORTRAIT_RIM_WIDTH;
    InitScreenElement(self, kind);
    // The left window's flat side is its box's left edge, and its round side bulges to the right
    f32 bulge;
    if (kind == SCREEN_ELEMENT_LEFT_PORTRAIT) {
        self->edgeOffsetX = 0.0f;
        self->centerOffsetX = self->w - PORTRAIT_RADIUS;
        bulge = 1.0f;
    } else {
        self->edgeOffsetX = self->w;
        self->centerOffsetX = PORTRAIT_RADIUS;
        bulge = -1.0f;
    }
    // Walk the lines from the top as pairs, each line with the one above it, whose bottom is its top
    struct ScanLinePair {
        PortraitScanLine above;
        PortraitScanLine line;
    };
    f32 step = 1.0f / PORTRAIT_SCAN_LINE_COUNT;
    s32 i = 0;
    u32 black = SCAN_LINE_BLACK;
    s32 leftKind = SCREEN_ELEMENT_LEFT_PORTRAIT;
    ScanLinePair* pair = (ScanLinePair*)(self->lines - 1);
    for (; i < PORTRAIT_SCAN_LINE_COUNT; i++) {
        f32 y = 2.0f * ((f32)i * step) - 1.0f;
        pair->line.topY = y;
        pair->line.topX = bulge * Fpu::Sqrt(1.0f - y * y);
        pair->line.unusedColor.word = pair->line.color.word = (i & 1) ? black : SCAN_LINE_GRAY;
        pair->line.brightness = pair->line.restBrightness = 0.0f;
        if (self->index == leftKind) {
            pair->line.ramp.maxSpeed = RandomFloatInRange(0.6f, 0.8f);
            pair->line.ramp.endSpeed = RandomFloatInRange(0.4f, 0.6f);
            pair->line.ramp.rampTime = RandomFloatInRange(0.05f, 0.2f);
        } else {
            pair->line.ramp.maxSpeed = RandomFloatInRange(0.3f, 0.4f);
            pair->line.ramp.endSpeed = RandomFloatInRange(0.2f, 0.3f);
            pair->line.ramp.rampTime = RandomFloatInRange(0.1f, 0.4f);
        }
        if (i != 0) {
            pair->above.bottomY = pair->line.topY;
            pair->above.bottomX = pair->line.topX;
        }
        pair = (ScanLinePair*)&pair->line;
    }
    self->lines[PORTRAIT_SCAN_LINE_COUNT - 1].bottomY = 1.0f;
    self->lines[PORTRAIT_SCAN_LINE_COUNT - 1].bottomX = 0.0f;
    if (self->index == SCREEN_ELEMENT_LEFT_PORTRAIT) {
        self->sweepRamp.maxSpeed = RandomFloatInRange(1.0f, 1.4f);
        self->sweepRamp.endSpeed = RandomFloatInRange(0.6f, 0.8f);
        self->sweepRamp.rampTime = RandomFloatInRange(0.1f, 0.2f);
    } else {
        self->sweepRamp.maxSpeed = RandomFloatInRange(0.5f, 0.7f);
        self->sweepRamp.endSpeed = RandomFloatInRange(0.2f, 0.3f);
        self->sweepRamp.rampTime = RandomFloatInRange(0.3f, 0.5f);
    }
}

// Makes the light of the talking head, a point light with the default lights' color and falloff. It is
// kept out of the world, so that it lights nothing else.
void CreatePortraitLight(PortraitWindow* self)
{
    SetupScreenElementText(self);
    self->light = (Light*)CreateObject(CLASS_LIGHT, g_currentWorld, NULL, CREATED_LIGHT_ID, -1);
    SetLightKind(self->light, LIGHT_KIND_POINT);
    SetLightColor(self->light, &g_defaultLightColor);
    SetLightBrightAngle(self->light, g_defaultLightBrightAngle);
    SetLightMidLevel(self->light, g_defaultLightMidLevel);
    SetLightMidAngle(self->light, g_defaultLightMidAngle);
    SetLightDarkLevel(self->light, g_defaultLightDarkLevel);
    SetLightDarkAngle(self->light, g_defaultLightDarkAngle);
    SetLightRange(self->light, &g_portraitLightRange);
    SetLightDynamic(self->light, 1);
    self->light->desc->removeFromParent(self->light);
}

// The first and one past the last of the scan lines that show: the middle ones, as far as the window is open.
void GetPortraitVisibleLines(PortraitWindow* self, s32* first, s32* last)
{
    s32 shown = (s32)(self->openness * PORTRAIT_SCAN_LINE_COUNT);
    s32 start = (PORTRAIT_SCAN_LINE_COUNT - shown) / 2;
    *first = start;
    *last = start + shown;
}

// Writes the strip that covers the open part of the window, or in a cutscene caption the whole box, at a depth.
void WritePortraitWindowShape(PortraitWindow* self, GifWriter* packet, s32 depth)
{
    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        f32 top = self->shownY;
        f32 left = self->shownX;
        s32 gsLeft = ScreenToGs::X(left);
        s32 gsTop = ScreenToGs::Y(top);
        AddGifXyzfNoDrawEntry(packet, gsLeft, gsTop, depth, 0);
        AddGifXyzfNoDrawEntry(packet, gsLeft, ScreenToGs::Y(top + self->h), depth, 0);
        AddGifXyzfEntry(packet, ScreenToGs::X(left + self->w), gsTop, depth, 0);
        AddGifXyzfEntry(packet, ScreenToGs::X(left + self->w), ScreenToGs::Y(top + self->h), depth, 0);
    } else {
        s32 first, last;
        GetPortraitVisibleLines(self, &first, &last);
        if (first != last) {
            f32 centerY = self->y + PORTRAIT_RADIUS;
            f32 edgeX = self->x + self->edgeOffsetX;
            f32 centerX = self->x + self->centerOffsetX;
            f32 x = centerX + self->lines[first].topX * PORTRAIT_RADIUS;
            f32 y = centerY + self->lines[first].topY * PORTRAIT_RADIUS;
            AddGifXyzfNoDrawEntry(packet, ScreenToGs::X(edgeX), ScreenToGs::Y(y), depth, 0);
            AddGifXyzfNoDrawEntry(packet, ScreenToGs::X(x), ScreenToGs::Y(y), depth, 0);
            for (s32 i = first; i < last; i++) {
                PortraitScanLine* line = &self->lines[i];
                x = centerX + line->bottomX * PORTRAIT_RADIUS;
                y = centerY + line->bottomY * PORTRAIT_RADIUS;
                AddGifXyzfEntry(packet, ScreenToGs::X(edgeX), ScreenToGs::Y(y), depth, 0);
                AddGifXyzfEntry(packet, ScreenToGs::X(x), ScreenToGs::Y(y), depth, 0);
            }
        }
    }
}

// Writes the window's television static: a translucent quad for each scan line that shows, then black dots
// scattered over each, more of them the brighter the line.
void WritePortraitScanLines(PortraitWindow* self, GifWriter* packet)
{
    s32 first, last;
    GetPortraitVisibleLines(self, &first, &last);
    if (first == last) {
        return;
    }
    f32 centerX = self->x + self->centerOffsetX;
    f32 centerY = self->y + PORTRAIT_RADIUS;
    f32 edgeX = self->x + self->edgeOffsetX;
    BeginGifTag(packet, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5,
                GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    for (s32 i = first; i < last; i++) {
        PortraitScanLine* line = &self->lines[i];
        f32 topX = centerX + line->topX * PORTRAIT_RADIUS;
        f32 bottomX = centerX + line->bottomX * PORTRAIT_RADIUS;
        f32 topY = centerY + line->topY * PORTRAIT_RADIUS;
        f32 bottomY = centerY + line->bottomY * PORTRAIT_RADIUS;
        Rgba color;
        Rgba from = line->color;
        Rgba to = g_scanLineBrightColor;
        f32 brightness = line->brightness;
        Rgba mixed;
        mixed.r = RoundedLerp(from.r, to.r, brightness);
        mixed.g = RoundedLerp(from.g, to.g, brightness);
        mixed.b = RoundedLerp(from.b, to.b, brightness);
        mixed.a = RoundedLerp(from.a, to.a, brightness);
        color = mixed;
        AddGifRgbaEntry(packet, color.word);
        s32 gsEdgeX = ScreenToGs::X(edgeX);
        s32 gsTopY = ScreenToGs::Y(topY);
        AddGifXyzfEntry(packet, gsEdgeX, gsTopY, 0, 0);
        AddGifXyzfEntry(packet, ScreenToGs::X(topX), gsTopY, 0, 0);
        s32 gsBottomY = ScreenToGs::Y(bottomY);
        AddGifXyzfEntry(packet, gsEdgeX, gsBottomY, 0, 0);
        AddGifXyzfEntry(packet, ScreenToGs::X(bottomX), gsBottomY, 0, 0);
    }
    BeginGifTag(packet, 0, 1, GIF_REG_RGBAQ);
    AddGifRgbaEntry(packet, PORTRAIT_OPAQUE_BLACK);
    BeginGifTag(packet, GS_PRIM_POINT, 1, GIF_REG_XYZF2);
    for (s32 i = first; i < last; i++) {
        PortraitScanLine* line = &self->lines[i];
        s32 dots = (s32)(line->brightness * 3.999f) + 2;
        if (dots != 0) {
            f32 topX = centerX + line->topX * PORTRAIT_RADIUS;
            f32 bottomX = centerX + line->bottomX * PORTRAIT_RADIUS;
            f32 left = bottomX <? (edgeX < topX ? edgeX : topX);
            f32 right = bottomX >? (topX < edgeX ? edgeX : topX);
            f32 topY = centerY + line->topY * PORTRAIT_RADIUS;
            f32 bottomY = centerY + line->bottomY * PORTRAIT_RADIUS;
            for (s32 j = 0; j < dots; j++) {
                f32 x = RandomFloatInRange(left, right);
                f32 y = RandomFloatInRange(topY, bottomY);
                AddGifXyzfEntry(packet, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
            }
        }
    }
}

// Writes the rim: a band along the round edge of the part that shows, bent flat along its first and last
// scan lines to the straight edge. It turns bright when the speaker starts to talk and dark when it stops.
void WritePortraitRim(PortraitWindow* self, GifWriter* packet)
{
    f32 darkness;
    switch (self->speaking) {
    case PORTRAIT_LISTENING:
        darkness = ClampBetween((g_gameClock.elapsed - self->speakingSince) * PORTRAIT_OPEN_RATE, 0.0f, 1.0f);
        break;
    case PORTRAIT_SPEAKING:
        darkness = ClampBetween(1.0f - (g_gameClock.elapsed - self->speakingSince) * PORTRAIT_OPEN_RATE, 0.0f, 1.0f);
        break;
    }
    BeginGifTag(packet, 0, 1, GIF_REG_RGBAQ);
    GsColor color = GsColor::Blend(g_binocucomBlueColor, g_binocucomDarkBlue, darkness);
    AddGifRgbaEntry(packet, color.word);
    BeginGifTag(packet, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 1, GIF_REG_XYZF2);
    f32 centerX = self->x + self->centerOffsetX;
    f32 centerY = self->y + PORTRAIT_RADIUS;
    f32 edgeX = self->x + self->edgeOffsetX;
    s32 first, last;
    GetPortraitVisibleLines(self, &first, &last);
    // Along the top, from the straight edge to the first line's end
    PortraitScanLine* line = &self->lines[first];
    f32 rimWidth = self->rimWidth;
    f32 innerX = centerX + line->topX * PORTRAIT_RADIUS;
    f32 outerX = centerX + (rimWidth + PORTRAIT_RADIUS) * line->topX;
    f32 innerY = centerY + line->topY * PORTRAIT_RADIUS;
    f32 outerY = innerY - rimWidth;
    AddGifXyzfEntry(packet, ScreenToGs::X(edgeX), ScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(packet, ScreenToGs::X(edgeX), ScreenToGs::Y(outerY), 0, 0);
    AddGifXyzfEntry(packet, ScreenToGs::X(innerX), ScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(packet, ScreenToGs::X(outerX), ScreenToGs::Y(outerY), 0, 0);
    // Down the round edge
    for (s32 i = first; i < last; i++) {
        line = &self->lines[i];
        innerX = centerX + line->topX * PORTRAIT_RADIUS;
        innerY = centerY + line->topY * PORTRAIT_RADIUS;
        outerX = centerX + (self->rimWidth + PORTRAIT_RADIUS) * line->topX;
        outerY = centerY + (self->rimWidth + PORTRAIT_RADIUS) * line->topY;
        AddGifXyzfEntry(packet, ScreenToGs::X(innerX), ScreenToGs::Y(innerY), 0, 0);
        AddGifXyzfEntry(packet, ScreenToGs::X(outerX), ScreenToGs::Y(outerY), 0, 0);
    }
    // Along the bottom, back to the straight edge
    innerX = centerX + line->bottomX * PORTRAIT_RADIUS;
    innerY = centerY + line->bottomY * PORTRAIT_RADIUS;
    outerY = innerY + self->rimWidth;
    outerX = centerX + (self->rimWidth + PORTRAIT_RADIUS) * line->bottomX;
    AddGifXyzfEntry(packet, ScreenToGs::X(innerX), ScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(packet, ScreenToGs::X(outerX), ScreenToGs::Y(outerY), 0, 0);
    AddGifXyzfEntry(packet, ScreenToGs::X(edgeX), ScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(packet, ScreenToGs::X(edgeX), ScreenToGs::Y(outerY), 0, 0);
}

// Draws the window's static and rim over the talking head, unless a menu or the Binocucom's own view covers it.
void DrawPortraitWindow(PortraitWindow* self)
{
    GifWriter* packet = &g_gsPacketWriter;
    if (IsPortraitWindowDrawAllowed()) {
        BeginGifTag(packet, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(packet, GS_TEST_1, PORTRAIT_TEST_COLOR_ONLY);
        AddGifRegisterWrite(packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
        WritePortraitScanLines(self, packet);
        WritePortraitRim(self, packet);
    }
}

// Sets whether the window's speaker is the one talking (PortraitSpeech).
void SetPortraitSpeaking(PortraitWindow* self, s32 speaking)
{
    if (speaking != self->speaking) {
        self->speaking = speaking;
        self->speakingSince = g_gameClock.elapsed;
    }
}

// Swaps the speaker shown for the wanted one: the old one leaves the world, unless it is itself the body a
// cutscene caption draws, and the new one enters it, hidden from the world's own drawing.
void ShowPortraitSpeaker(PortraitWindow* self)
{
    PlacedObject* previous = self->shownSpeaker;
    if (self->speaker == previous) {
        return;
    }
    if (previous && !(g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION && previous == self->speakerBody)) {
        previous->desc->removeFromParent(previous);
    }
    self->shownSpeaker = self->speaker;
    if (self->shownSpeaker) {
        self->shownSpeaker->desc->addToParent(self->shownSpeaker);
        if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            SetObjectTreePortraitWindow(self->shownSpeaker, self);
        }
        self->shownSpeaker->flags |= PLACED_FLAG_HIDDEN;
    }
}

// Moves the window to a phase (PortraitPhase). It opens with every scan line flaring up, and once closed it
// shows the speaker waiting to be next.
void SetPortraitPhase(PortraitWindow* self, s32 phase)
{
    if (phase == self->phase) {
        return;
    }
    switch (phase) {
    case PORTRAIT_PHASE_OPENING: {
        StartSoundEffect(SOUND_EFFECT_PORTRAIT_OPEN, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                         1.0f, 0.0f, 0.0f, NULL, NULL);
        for (s32 i = 0; i < PORTRAIT_SCAN_LINE_COUNT; i++) {
            PortraitScanLine* line = &self->lines[i];
            line->brightness = 1.0f;
            line->restBrightness = RandomFloatInRange(0.0f, 0.05f);
            line->ramp.maxSpeed = 1.0f;
            line->ramp.endSpeed = 0.6f;
            line->ramp.rampTime = 0.2f;
        }
        break;
    }
    case PORTRAIT_PHASE_CLOSING:
        PlaySoundEffect(SOUND_EFFECT_PORTRAIT_CLOSE);
        break;
    case PORTRAIT_PHASE_OPEN:
        self->openness = 1.0f;
        break;
    case PORTRAIT_PHASE_CLOSED:
        self->openness = 0.0f;
        ShowPortraitSpeaker(self);
        break;
    }
    self->phase = phase;
    self->phaseSince = g_gameClock.elapsed;
}

// Sets the screen element's mode. A window that comes out of hiding takes its box for the caption's kind, and
// one that has slid in starts closed.
void SetPortraitWindowMode(PortraitWindow* self, s32 mode)
{
    s32 oldMode = self->mode;
    SetScreenElementMode(self, mode);
    if (oldMode == mode) {
        return;
    }
    if (oldMode == SCREEN_ELEMENT_MODE_HIDDEN) {
        if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            self->place->marginY = 0.0f;
            SetScreenElementSize(self, CUTSCENE_PORTRAIT_BOX_WIDTH, CUTSCENE_PORTRAIT_BOX_HEIGHT);
        } else {
            self->place->marginY = -PORTRAIT_RAISE;
            SetScreenElementSize(self, PORTRAIT_BOX_WIDTH, PORTRAIT_BOX_HEIGHT);
        }
    }
    if (mode == SCREEN_ELEMENT_MODE_SHOWN && g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        // No phase, so that the change to closed takes
        self->phase = -1;
        SetPortraitPhase(self, PORTRAIT_PHASE_CLOSED);
    }
}

// Per-frame update: slides the window in while it has a speaker, opens and closes it, slides it out once closed
// with none to show next, and runs its static.
void UpdatePortraitWindow(PortraitWindow* self)
{
    UpdateScreenElementSlide(self);
    s32 mode = self->mode;
    s32 phase = self->phase;
    switch (mode) {
    case SCREEN_ELEMENT_MODE_HIDDEN:
        if (self->shownSpeaker) {
            mode = SCREEN_ELEMENT_MODE_SHOWN;
        } else if (self->speaker) {
            mode = g_binocucomScreen.mode != SCREEN_ELEMENT_MODE_HIDDEN ? SCREEN_ELEMENT_MODE_SLIDING_IN
                                                                       : SCREEN_ELEMENT_MODE_HIDDEN;
        }
        break;
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        phase = PORTRAIT_PHASE_CLOSED;
        break;
    case SCREEN_ELEMENT_MODE_SHOWN:
        switch (phase) {
        case PORTRAIT_PHASE_OPENING:
            self->openness += g_gameClock.step * PORTRAIT_OPEN_RATE;
            if (self->openness >= 1.0f) {
                self->openness = 1.0f;
                phase = PORTRAIT_PHASE_OPEN;
            }
            break;
        case PORTRAIT_PHASE_CLOSING:
            self->openness -= g_gameClock.step * PORTRAIT_OPEN_RATE;
            if (self->openness <= 0.0f) {
                self->openness = 0.0f;
                phase = PORTRAIT_PHASE_CLOSED;
            }
            break;
        case PORTRAIT_PHASE_CLOSED:
            if (self->speaker) {
                phase = PORTRAIT_PHASE_OPENING;
            } else {
                mode = SCREEN_ELEMENT_MODE_SLIDING_OUT;
            }
            break;
        }
        // The static: a bright band sweeps up the scan lines (brighter in the left window), and each line it
        // lights up settles back to a faint glow of its own
        if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            self->sweep = ApproachValueWithRamp(self->sweep, self->sweepEnd, g_gameClock.step, &self->sweepRamp, NULL);
            if (AreFloatsNearlyEqual(self->sweep, self->sweepEnd, 1e-4f) != 0) {
                self->sweep = 1.0f;
                if (self->index == SCREEN_ELEMENT_LEFT_PORTRAIT) {
                    self->sweepRamp.maxSpeed = RandomFloatInRange(1.0f, 1.4f);
                    self->sweepRamp.endSpeed = RandomFloatInRange(0.6f, 0.8f);
                    self->sweepRamp.rampTime = RandomFloatInRange(0.1f, 0.2f);
                } else {
                    self->sweepRamp.maxSpeed = RandomFloatInRange(0.5f, 0.7f);
                    self->sweepRamp.endSpeed = RandomFloatInRange(0.2f, 0.3f);
                    self->sweepRamp.rampTime = RandomFloatInRange(0.3f, 0.5f);
                }
            }
            s32 sweptLine = (s32)(self->sweep * PORTRAIT_SWEEP_LINES);
            f32 boost = RandomFloatInRange(0.1f, 0.2f);
            if (self->index == SCREEN_ELEMENT_LEFT_PORTRAIT) {
                boost *= 2.0f;
            }
            self->lines[sweptLine].brightness = ClampBetween(self->lines[sweptLine].brightness + boost, 0.0f, 1.0f);
            for (s32 i = 0; i < PORTRAIT_SCAN_LINE_COUNT; i++) {
                PortraitScanLine* line = &self->lines[i];
                if (AreFloatsNearlyEqual(line->brightness, line->restBrightness, 1e-4f) != 0) {
                    if (self->index == SCREEN_ELEMENT_LEFT_PORTRAIT) {
                        line->ramp.maxSpeed = RandomFloatInRange(0.6f, 0.8f);
                        line->ramp.endSpeed = RandomFloatInRange(0.4f, 0.6f);
                        line->ramp.rampTime = RandomFloatInRange(0.05f, 0.2f);
                    } else {
                        line->ramp.maxSpeed = RandomFloatInRange(0.3f, 0.4f);
                        line->ramp.endSpeed = RandomFloatInRange(0.2f, 0.3f);
                        line->ramp.rampTime = RandomFloatInRange(0.1f, 0.4f);
                    }
                    line->restBrightness = RandomFloatInRange(0.0f, 0.05f);
                } else {
                    line->brightness = ApproachValueWithRamp(line->brightness, line->restBrightness, g_gameClock.step,
                                                             &line->ramp, NULL);
                }
            }
        }
        break;
    }
    self->vt->setMode(self, mode);
    SetPortraitPhase(self, phase);
}

// Clears a request before it is filled in.
static inline void ClearDeferredRequest(DeferredRequest* request)
{
    FillMemory(request, 0, sizeof(*request));
}

// Where the talking head is drawn, and what that is worked out from. A cutscene caption uses only `place`.
struct SpeakerPose {
    Vec4 screen;                // its place in the window, in projection coordinates, and its depth
    Vec4 world;                 // the same point in the world
    Vec4 aim;                   // the point it looks at
    Vec4 dir;                   // from `world` to `aim`
    Mat3 basis;                 // the rotation that turns it that way
    FadedTransform place;       // the transform it is drawn with
};

// Finds the point in the world that shows at the speaker's place in the window.
static inline void PlaceSpeakerInWindow(PortraitWindow* self, SpeakerPose* pose)
{
    CaptionSpeaker* speaker = self->shownSpeaker;
    f32 screenX = ((1.0f - speaker->portraitPlace.x) * self->x + speaker->portraitPlace.x * (self->x + self->w))
                    * SCREEN_TO_PROJECTION_X - 1.0f;
    f32 screenY = 1.0f - ((1.0f - speaker->portraitPlace.y) * self->y + speaker->portraitPlace.y * (self->y + self->h))
                           * SCREEN_TO_PROJECTION_Y;
    Vu0::Q(pose->screen) = Vu0::FromFloats(screenX, screenY, speaker->portraitDistance);
    UnprojectCameraPoint(g_camera, &pose->screen.x, &pose->world);
}

// Stands the speaker at its point in the world, turned to one beside and above the camera.
static inline void FaceBesideCamera(SpeakerPose* pose, f32 side, f32 height)
{
    Camera* camera = g_camera;
    Vu0::Q(pose->aim) = Vu0::Add(Vu0::Vec::Of(camera->position).q, Vu0::MulX(Vu0::Q(camera->up), Vu0::Scalar(height)));
    Vu0::Q(pose->aim) = Vu0::Add(Vu0::Q(pose->aim), Vu0::MulX(Vu0::Q(camera->left), Vu0::Scalar(side)));
    Vu0::Q(pose->dir) = Vu0::Sub(Vu0::Q(pose->aim), Vu0::Q(pose->world));
    BuildBasisFromXAndZHint(&pose->dir, &camera->up, &pose->basis);
    BuildMatrixFromRotationAndTranslation(&pose->world, &pose->basis, &pose->place.matrix);
}

// Draws the speaker, which is hidden but for this draw.
static inline void DrawSpeakerPose(PortraitWindow* self, SpeakerPose* pose)
{
    self->shownSpeaker->flags &= ~PLACED_FLAG_HIDDEN;
    pose->place.outerFade = pose->place.innerFade = 1.0f;
    self->shownSpeaker->descriptor()->drawTree(self->shownSpeaker, g_camera, &pose->place);
    self->shownSpeaker->flags |= PLACED_FLAG_HIDDEN;
}

// Lights and draws the talking head: through the window or, in a cutscene caption, in place of the speaker's
// body, if it has one.
static inline void DrawPortraitSpeaker(PortraitWindow* self)
{
    SpeakerPose pose;
    PlaceSpeakerInWindow(self, &pose);
    // The point it looks at, beside and above the camera; the stick's square keeps small moves fine
    f32 side = 150.0f;
    f32 height = 20.0f;
    switch (g_binocucomScreen.state) {
    case BINOCUCOM_STATE_CONVERSATION:
        if (self->index == SCREEN_ELEMENT_LEFT_PORTRAIT) {
            side = fabsf(g_padRecord.stickX) * g_padRecord.stickX * 150.0f + side;
            height = fabsf(g_padRecord.stickY) * g_padRecord.stickY * 150.0f + height;
        } else {
            side = fabsf(g_padRecord.secondStickX) * g_padRecord.secondStickX * -150.0f + side;
            height = fabsf(g_padRecord.secondStickY) * g_padRecord.secondStickY * 150.0f + height;
        }
        // fall through
    case BINOCUCOM_STATE_FRAMED_CAPTION: {
        if (self->index == SCREEN_ELEMENT_LEFT_PORTRAIT) {
            side = -side;
        }
        FaceBesideCamera(&pose, side, height);
        Vec4 lightPosition;
        Vu0::Q(lightPosition) = Vu0::Add(Vu0::Q(pose.aim),
                                         Vu0::Rotate(g_camera->rotationMatrix, Vu0::Q(self->shownSpeaker->portraitLightOffset)));
        self->light->descriptor()->setPosition(self->light, &lightPosition);
        break;
    }
    case BINOCUCOM_STATE_CUTSCENE_CAPTION: {
        PlacedObject* body = self->speakerBody;
        Mat4A* matrix = &pose.place.matrix;
        if (!body) {
            return;
        }
        BuildMatrixFromRotationAndTranslation(&body->worldPos, &body->worldRot, matrix);
        Vec4 lightPosition;
        Vec4* light = &lightPosition;
        TransformPointBetweenFrames(self->speakerBody, NULL, &self->shownSpeaker->closeUpLightOffset, light);
        self->light->descriptor()->setPosition(self->light, light);
        break;
    }
    }
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        DeferredRequest request;
        ClearDeferredRequest(&request);
        request.group = DRAW_GROUP_PORTRAIT;
        request.callback = BeginPortraitMask;
        request.portrait = self;
        QueueDeferredRequest(&request);
    }
    DrawSpeakerPose(self, &pose);
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        DeferredRequest request;
        ClearDeferredRequest(&request);
        request.group = DRAW_GROUP_PORTRAIT;
        request.callback = EndPortraitMask;
        request.portrait = self;
        QueueDeferredRequest(&request);
    }
}

// Queues the talking head's draw. In a window it stands behind the glass at its own zoom, looking past the
// camera to the other speaker's side, between the two packets of the mask that keeps it inside the window; in
// a conversation the player's sticks turn both heads (the left stick the left one). In a cutscene caption it
// takes the place of the speaker's body in the level, and only while it is the one talking.
void QueuePortraitDraw(PortraitWindow* self)
{
    s32 first;
    s32 last;
    f32 savedFieldOfView;
    f32 savedFieldOfViewGoal;

    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        if (self->speaking != PORTRAIT_SPEAKING || self->phase != PORTRAIT_PHASE_OPEN) {
            return;
        }
    } else if (!AreMenusClosedForPortraits()) {
        return;
    }
    GetPortraitVisibleLines(self, &first, &last);
    if (first == last) {
        return;
    }
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        savedFieldOfView = g_camera->fieldOfView;
        savedFieldOfViewGoal = g_camera->fieldOfViewGoal;
        SnapCameraFieldOfView(g_camera, self->shownSpeaker->portraitFieldOfView);
    }
    DrawPortraitSpeaker(self);
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        SnapCameraFieldOfView(g_camera, savedFieldOfView);
        g_camera->fieldOfViewGoal = savedFieldOfViewGoal;
    }
}

// The window's box clipped to the screen.
static inline void ClipPortraitBoxToScreen(PortraitWindow* self, f32* left, f32* top, f32* right, f32* bottom)
{
    f32 screenOrigin = 0.0f;
    f32 screenRight = SCREEN_WIDTH;
    f32 screenBottom = SCREEN_HEIGHT;
    *left = MaxF(screenOrigin, self->x);
    *top = MaxF(screenOrigin, self->y);
    *right = MinF(screenRight, self->x + self->w);
    *bottom = MinF(screenBottom, self->y + self->h);
}

// Sends the frame's VIF packet a GIF packet, once the VU1 programs before it have ended.
static inline void QueuePortraitPacket(GifWriter* packet)
{
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifDirectFromWriter(&g_vifPacketWriter, packet);
    CloseDmaTag(&g_vifPacketWriter);
}

// Draw callback before the talking head: gives the VU1 programs the camera at the speaker's zoom, then masks
// everything but the window. The depth test passes what is nearer, so the box is filled with the nearest depth
// and the open part of the window with the farthest; the box's alpha is cleared for EndPortraitMask to see
// where the head was drawn.
void BeginPortraitMask(DeferredRequest* request)
{
    s32 first, last;
    PortraitWindow* self = request->portrait;
    GetPortraitVisibleLines(self, &first, &last);
    if (first == last) {
        return;
    }
    if (g_binocucomScreen.state != BINOCUCOM_STATE_CUTSCENE_CAPTION
        && AreFloatsNearlyEqual(g_camera->fieldOfView, self->shownSpeaker->portraitFieldOfView, 1e-4f) == 0) {
        f32 fieldOfView = g_camera->fieldOfView;
        f32 fieldOfViewGoal = g_camera->fieldOfViewGoal;
        SnapCameraFieldOfView(g_camera, self->shownSpeaker->portraitFieldOfView);
        WriteCameraMatricesPacket(g_camera);
        SnapCameraFieldOfView(g_camera, fieldOfView);
        g_camera->fieldOfViewGoal = fieldOfViewGoal;
    }
    PushBackMemoryMark();
    GifWriter packet;
    AllocateBackPacketBuffer(&packet, PORTRAIT_MASK_BEGIN_QUADWORDS);
    f32 left, top, right, bottom;
    ClipPortraitBoxToScreen(self, &left, &top, &right, &bottom);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    s32 pixelLeft = (s32)left;
    s32 pixelRight = (s32)right - 1;
    top *= GS_LINES_PER_UNIT;
    bottom *= GS_LINES_PER_UNIT;
    s32 lineTop = (s32)top;
    s32 lineBottom = (s32)bottom - 1;
    AddGifRegisterWrite(&packet, GS_SCISSOR_1, GS_SCISSOR(pixelLeft, pixelRight, lineTop, lineBottom));
    BeginGifTag(&packet, GS_PRIM_SPRITE, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&packet, GS_TEST_1, PORTRAIT_TEST_DRAW_ALL);
    AddGifRegisterWrite(&packet, GS_ALPHA_1, PORTRAIT_ALPHA_KEEP_COLOR);
    AddGifRgbaEntry(&packet, 0);
    AddGifXyzfEntry(&packet, ScreenToGs::X(left), (s32)((top + GS_FIELD_TOP) * GS_SUBPIXELS), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&packet, ScreenToGs::X(right), (s32)((bottom + GS_FIELD_TOP) * GS_SUBPIXELS), GS_DEPTH_NEAREST, 0);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEST_1, PORTRAIT_TEST_DEPTH_ONLY);
    BeginGifTag(&packet, GS_PRIM_TRIANGLE_STRIP, 1, GIF_REG_XYZF2);
    WritePortraitWindowShape(self, &packet, 0);
    EndGifPacket(&packet);
    QueuePortraitPacket(&packet);
    PopBackMemoryMark();
}

// Draw callback after the talking head: gives the box the farthest depth again but where the head was drawn,
// which stays in front of everything, then its alpha and the scissor back.
void EndPortraitMask(DeferredRequest* request)
{
    s32 first, last;
    PortraitWindow* self = request->portrait;
    GetPortraitVisibleLines(self, &first, &last);
    if (first == last) {
        return;
    }
    PushBackMemoryMark();
    GifWriter packet;
    AllocateBackPacketBuffer(&packet, PORTRAIT_MASK_END_QUADWORDS);
    f32 left, top, right, bottom;
    ClipPortraitBoxToScreen(self, &left, &top, &right, &bottom);
    BeginGifTag(&packet, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&packet, GS_TEST_1, PORTRAIT_TEST_DEPTH_ONLY);
    s32 gsLeft = ScreenToGs::X(left);
    s32 gsTop = ScreenToGs::Y(top);
    AddGifXyzfEntry(&packet, gsLeft, gsTop, 0, 0);
    s32 gsRight = ScreenToGs::X(right);
    s32 gsBottom = ScreenToGs::Y(bottom);
    AddGifXyzfEntry(&packet, gsRight, gsBottom, 0, 0);
    BeginGifTag(&packet, GS_PRIM_SPRITE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&packet, GS_TEST_1, PORTRAIT_TEST_DEPTH_ONLY_MARKED);
    AddGifXyzfEntry(&packet, gsLeft, gsTop, GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&packet, gsRight, gsBottom, GS_DEPTH_NEAREST, 0);
    BeginGifTag(&packet, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5,
                GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&packet, GS_TEST_1, PORTRAIT_TEST_COLOR_ONLY);
    AddGifRegisterWrite(&packet, GS_ALPHA_1, PORTRAIT_ALPHA_KEEP_COLOR);
    AddGifRgbaEntry(&packet, PORTRAIT_OPAQUE_BLACK);
    AddGifXyzfEntry(&packet, gsLeft, gsTop, 0, 0);
    AddGifXyzfEntry(&packet, gsRight, gsBottom, 0, 0);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_SCISSOR_1, PORTRAIT_SCISSOR_FULL_SCREEN);
    EndGifPacket(&packet);
    QueuePortraitPacket(&packet);
    PopBackMemoryMark();
}

// Gives the window its next speaker, or none. A cutscene caption shows it at once; a window closes on the
// speaker it shows first. The first speaker clears the caption box.
void SetPortraitSpeaker(PortraitWindow* self, CaptionSpeaker* speaker)
{
    if (speaker == self->speaker) {
        return;
    }
    if (!self->speaker) {
#ifdef VERSION_EU
        SetScreenElementByteText(&g_binocucomScreen, NULL);
#else
        g_binocucomScreen.vt->setText(&g_binocucomScreen, NULL);
#endif
    }
    self->speaker = speaker;
    if (g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        ShowPortraitSpeaker(self);
        if (self->speaker) {
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_SHOWN);
            SetPortraitPhase(self, PORTRAIT_PHASE_OPEN);
            SetPortraitSpeaking(self, PORTRAIT_LISTENING);
        } else {
            self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
            SetPortraitPhase(self, PORTRAIT_PHASE_CLOSED);
            SetPortraitSpeaking(self, PORTRAIT_LISTENING);
            SetPortraitSpeakerBody(self, NULL);
        }
    } else {
        switch (self->phase) {
        case PORTRAIT_PHASE_OPENING:
        case PORTRAIT_PHASE_OPEN:
            SetPortraitPhase(self, PORTRAIT_PHASE_CLOSING);
            break;
        }
    }
}

// Sets the body whose place the talking head takes in a cutscene caption: it is hidden from now on, and the
// one before it shown again.
void SetPortraitSpeakerBody(PortraitWindow* self, PlacedObject* body)
{
    if (self->speakerBody) {
        self->speakerBody->flags &= ~PLACED_FLAG_HIDDEN;
    }
    self->speakerBody = body;
    if (body) {
        body->flags |= PLACED_FLAG_HIDDEN;
    }
}

// Closes the window at once, with no speaker.
void ResetPortraitWindow(PortraitWindow* self)
{
    ResetScreenElement(self);
    self->openness = 0;
    self->shownSpeaker = NULL;
    self->speaker = NULL;
    self->phase = PORTRAIT_PHASE_CLOSED;
}
