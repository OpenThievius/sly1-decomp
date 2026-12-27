// SPDX-License-Identifier: CC0-1.0
// The speakers' portrait windows beside the caption box (PortraitWindow: portrait_window.cpp).
#ifndef PORTRAIT_WINDOW_H
#define PORTRAIT_WINDOW_H

#include "gs_color.h"
#include "ramp_profile.h"
#include "screen_element.h"

struct CaptionSpeaker; // caption_speaker.h
struct Light;          // light.h
struct PlacedObject;   // placed_object.h

// The scan lines a portrait window shows from top to bottom (PortraitWindow::lines).
#ifdef VERSION_EU
#define PORTRAIT_SCAN_LINE_COUNT 69
#else
#define PORTRAIT_SCAN_LINE_COUNT 57
#endif

// One scan line of a portrait window's static: a band from the window's straight edge to its round one.
// The round edge is a unit half circle, y from -1 at the top to 1 at the bottom.
struct PortraitScanLine {
    f32 topX;                   // where the line's top meets the round edge
    f32 bottomX;                // and its bottom, the next line's top
    f32 topY;
    f32 bottomY;
    GsColor unusedColor;        // the same as color
    GsColor color;              // black and gray by turns; it goes toward g_scanLineBrightColor by brightness
    f32 brightness;             // 0 to 1; the brighter, the more static dots on the line
    f32 restBrightness;         // a faint random brightness it settles at
    RampProfileHead ramp;       // how it settles, at random speeds
};

// PortraitWindow::speaking: whose line it is.
enum PortraitSpeech {
    PORTRAIT_LISTENING = 0,
    PORTRAIT_SPEAKING = 1
};

// PortraitWindow::phase.
enum PortraitPhase {
    PORTRAIT_PHASE_NONE = -1,
    PORTRAIT_PHASE_OPENING = 0,
    PORTRAIT_PHASE_OPEN = 1,
    PORTRAIT_PHASE_CLOSING = 2,
    PORTRAIT_PHASE_CLOSED = 3
};

// A speaker's portrait beside the caption box: a D-shaped television window whose flat side stands
// against the screen's edge, with flickering scan lines over the speaker's talking head and a rim that
// is bright while the speaker talks. g_leftPortrait and g_rightPortrait are mirror images. A step sequence
// gives each its speaker; the window closes on the one it shows and opens on the next.
//
// In a cutscene caption (BINOCUCOM_STATE_CUTSCENE_CAPTION) there is no window: the talking head is drawn in
// the level, in place of the speaker's body, and the box only covers the picture between the letterbox's bars.
struct PortraitWindow : ScreenElement {
    s32 speaking;               // a PortraitSpeech
    f32 speakingSince;          // the game clock when speaking was set
    s32 phase;                  // a PortraitPhase
    f32 phaseSince;             // the game clock when phase was set; unused
    CaptionSpeaker* speaker;    // the speaker it is to show, or null
    CaptionSpeaker* shownSpeaker; // the one it shows until it has closed
    PlacedObject* speakerBody;  // the speaker's own body in the level, hidden while a cutscene caption draws
                                // the talking head in its place
    Light* light;               // the one light of the talking head
    PortraitScanLine lines[PORTRAIT_SCAN_LINE_COUNT];
    f32 centerOffsetX;          // the round edge's center, from the box's left
    f32 edgeOffsetX;            // the straight edge, from the box's left
    f32 rimWidth;
    f32 unusedRimWidth;         // the same as rimWidth
    f32 sweep;                  // 1 to 0, a bright band that runs up the lines again and again
    f32 sweepEnd;               // where it starts over: 0
    RampProfileHead sweepRamp;  // how it runs, at random speeds
    f32 openness;               // 0 to 1, the share of the lines that show, from the middle out
};

typedef char check_PortraitScanLine[sizeof(PortraitScanLine) == 0x2C ? 1 : -1];

#endif
