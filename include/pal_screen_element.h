// SPDX-License-Identifier: CC0-1.0
// PAL's layouts of the screen element family (screen_element.h). PAL keeps an element's text as
// 16-bit characters (0x400 bytes where US has 0x200) and its line breaks in a record of their own
// after it, so every field from `color` on sits 0x310 later than in US, and a derived element's
// own fields start at 0x570 (US 0x260). Only PAL's own definitions (src/versions/eu/) use these
// types: every PAL file of a directory is built in one unit, so each layout is written once here.
// Written for this project from what PAL's code does.
#ifndef PAL_SCREEN_ELEMENT_H
#define PAL_SCREEN_ELEMENT_H

#include "common.h"
#include "screen_element.h"
#include "layout_builder.h"
#include "pal_text_reader.h"
#include "screen_to_gs.h"

// PAL's screen height in layout units (US's SCREEN_HEIGHT is 492.8).
#define PAL_SCREEN_HEIGHT 468.610168f
#define PAL_SCREEN_CENTER_Y 234.305084f
// PAL's letterbox bar at full blend (US's 66.4).
#define PAL_LETTERBOX_HEIGHT 54.305084f

// The GS lines of PAL's 256-line field per layout unit (US's 0.4545), and the field's top: 2048
// less half its 256 lines (US's 1936).
#define PAL_GS_LINES_PER_UNIT 0.5462963f
#define PAL_GS_FIELD_TOP 1920.0f

// A point of PAL's 640 by 468.6 screen in the GS's fixed-point coordinates: x from 1728, y from
// 1920 and scaled to the 256 lines of a field (US's ScreenToGs::X and Y).
struct PalScreenToGs {
    static s32 X(f32 x)
    {
        return (s32)((x + GS_FIELD_LEFT) * GS_SUBPIXELS);
    }

    static s32 Y(f32 y)
    {
        return (s32)((y * PAL_GS_LINES_PER_UNIT + PAL_GS_FIELD_TOP) * GS_SUBPIXELS);
    }
};

// PAL's text layout, a word longer (text_box_layout.h): the base's horizontalAlign holds PAL's
// line record, its verticalAlign PAL's horizontal alignment, and the word added here PAL's
// vertical one (func_eu_001374E0 sets it).
struct PalTextBoxLayout : TextBoxLayout {
    s32 palVerticalAlign;       // 0x1C
};

// The same filled through LayoutBuilder's forwarders.
struct PalLayoutBuilder : LayoutBuilder {
    s32 palVerticalAlign;       // 0x1C
};

// The base element (US ScreenElement), 0x570 bytes.
struct PalScreenElement {
    const ScreenElementMethods* vt; // 0x000
    Font* font;                 // 0x004
    u16 text[0x200];            // 0x008: the text, 16-bit; its first character is the visible flag
    PalTextLines lines;         // 0x408: the text's line breaks
    union {
        u32 color;              // 0x518
        S32P colorWord;         // 0x518
        RgbaBytes rgba;         // 0x518
    };
    f32 scale;                  // 0x51C: text size
    FrameStyle* frame;          // 0x520: the style of the frame drawn behind the text (its font first), or 0
    s32 index;                  // 0x524: position in the element list
    ElementPlace* place;        // 0x528
    f32 x;                      // 0x52C: where it is now
    f32 y;                      // 0x530
    f32 shownX;                 // 0x534: where it rests when shown
    f32 shownY;                 // 0x538
    f32 hiddenX;                // 0x53C: where it is when hidden
    f32 hiddenY;                // 0x540
    f32 w;                      // 0x544: size
    f32 h;                      // 0x548
    f32 blend;                  // 0x54C: 0 hidden to 1 shown
    f32 inTime;                 // 0x550
    f32 holdTime;               // 0x554
    f32 outTime;                // 0x558
    f32 offset;                 // 0x55C
    s32 mode;                   // 0x560: 0 hidden, 1 sliding in, 2 shown, 3 sliding out
    f32 since;                  // 0x564
    f32* clock;                 // 0x568
    s32 open;                   // 0x56C
};

typedef char check_PalScreenElement[sizeof(PalScreenElement) == 0x570 ? 1 : -1];

// US CounterCaption.
struct PalCounterCaption : PalScreenElement {
    s32 shown;                  // 0x570
    s32* target;                // 0x574
    s32* limit;                 // 0x578
    f32 rate;                   // 0x57C
    f32 fraction;               // 0x580
    void (*onDone)(void* arg);  // 0x584
    World* doneArg;             // 0x588
    s32 own;                    // 0x58C
};

struct PalTimerElement;
typedef void (*PalTimerElementFn)(PalTimerElement* self, s32 arg);

// US TimerElement.
struct PalTimerElement : PalScreenElement {
    s32 state;                  // 0x570
    f32 stateSince;             // 0x574
    f32 time;                   // 0x578
    f32 rate;                   // 0x57C
    s32 lastSecond;             // 0x580
    s32 lastTenth;              // 0x584
    f32 warnAt;                 // 0x588
    S32P warnColor;             // 0x58C
    PalTimerElementFn onWarn;   // 0x590
    s32 warned;                 // 0x594
    f32 limit;                  // 0x598
    PalTimerElementFn onEnd;    // 0x59C
    s32 hideWhenStopped;        // 0x5A0
};

// US GaugeBar.
struct PalGaugeBar : PalScreenElement {
    s32 segmentCount;           // 0x570
    s32 cellsPerSegment;        // 0x574
    s32 cellCount;              // 0x578
    union {
        u8 letter;              // 0x57C
        s32 segmentsLeft;       // 0x57C
    };
    s32 cellsLeft;              // 0x580
    f32 fill;                   // 0x584
    f32 fillTarget;             // 0x588
    f32 changedAt;              // 0x58C
    f32 barX;                   // 0x590
    f32 barY;                   // 0x594
    f32 barW;                   // 0x598
    f32 barH;                   // 0x59C
    f32 letterX;                // 0x5A0
    f32 letterY;                // 0x5A4
};

// US HintGlyphElement.
struct PalHintGlyphElement : PalScreenElement {
    union {
        s32 flag;               // 0x570
        StepSequence* owner;    // 0x570
    };
};

// US HeldItemSparkle. PAL's outline has 69 points where US has 57, so the fields after them sit
// 0x520 later than in US.
struct PalHeldItemSparkle : PalScreenElement {
    s32 fade;                   // 0x570
    f32 fadeSince;              // 0x574
    s32 phase;                  // 0x578
    f32 phaseSince;             // 0x57C
    IdLinkedObject* target;     // 0x580
    PlacedObject* current;      // 0x584
    PlacedObject* special;      // 0x588
    ConeVolume* sprite;         // 0x58C
    SparklePoint pts[69];       // 0x590
    f32 edgeFrom;               // 0x116C
    f32 edgeTo;                 // 0x1170
    f32 lineLen;                // 0x1174
    f32 lineLen2;               // 0x1178
    f32 pulse;                  // 0x117C
    f32 pulseTarget;            // 0x1180
    f32 pulseA;                 // 0x1184
    f32 pulseB;                 // 0x1188
    f32 pulseC;                 // 0x118C
    f32 size;                   // 0x1190
};

typedef char check_PalHeldItemSparkle[sizeof(PalHeldItemSparkle) == 0x1194 ? 1 : -1];

// US SprintCaption.
struct PalSprintCaption : PalScreenElement {
    s32 state;                  // 0x570: a SprintCaptionState
    f32 stateSince;             // 0x574
    s32 active;                 // 0x578
    s32 pressed;                // 0x57C
    s32 f270;                   // 0x580: US's f270
};

// US BinocucomScreen: its line breaks are the base's record, so its fields from charsPerSecond on sit
// 0x28C later than in US.
struct PalBinocucomScreen : PalScreenElement {
    s32 state;                  // 0x570
    f32 stateSince;             // 0x574
    f32 textSince;              // 0x578
    f32 charsPerSecond;         // 0x57C
    u32 textColor;              // 0x580
    u8 buttonGlyph;             // 0x584
    u8 pad585[0x588 - 0x585];
    BaseObject* subject;        // 0x588
    f32 targetZoom;             // 0x58C
    f32 aimX;                   // 0x590
    f32 aimY;                   // 0x594
    f32 colorPhase;             // 0x598
    Font* compassFont;          // 0x59C
    f32 compassScroll;          // 0x5A0
    s32 lensMaskQwc;            // 0x5A4
    void* lensMaskPacket;       // 0x5A8
    s32 reticlePalette;         // 0x5AC
    StepSequence* sequence;     // 0x5B0
    s32 markersOn;              // 0x5B4
    s32 savedMarkersOn;         // 0x5B8
    s32 arrowWanted[4];         // 0x5BC
    f32 arrowGlow[4];           // 0x5CC
    f32 lastMarkerTime;         // 0x5DC
    s32 markerCount;            // 0x5E0
    BinocucomMarker markers[31];    // 0x5E4
    u8 pad6DC[0x6E0 - 0x6DC];
};

typedef char check_PalBinocucomScreen[sizeof(PalBinocucomScreen) == 0x6E0 ? 1 : -1];

// US PauseMenu.
struct PalPauseMenu : PalScreenElement {
    s32 page;                   // 0x570
    s32 cursor;                 // 0x574
    s32 want[3];                // 0x578
    s32 queued;                 // 0x584
    s32 queuedPage;             // 0x588
    s32 stage;                  // 0x58C
    s32 walker;                 // 0x590
    f32 fade;                   // 0x594
    s32 sound;                  // 0x598
};

// US WarpPageList.
struct PalWarpPageList : PalScreenElement {
    WarpPage* current;          // 0x570
    WarpPage* nodes[6];         // 0x574
    f32 scale;                  // 0x58C
    f32 scaleTarget;            // 0x590
};

// US ObjectScreenCaption.
struct PalObjectScreenCaption : PalScreenElement {
    CurrentPlacedObject* node;  // 0x570
    s32 sound;                  // 0x574
    f32 lastAt;                 // 0x578
};

// US MovieSelector.
struct PalMovieSelector : PalScreenElement {
    s32 cursor;                 // 0x570
};

// US PointerTextCaption: the text waiting is 16-bit (SetScreenElementWideText takes it).
struct PalPointerTextCaption : PalScreenElement {
    s32 pending;                // 0x570
    u16* pendingText;           // 0x574
};

// US CopiedTextCaption: its pending text is 16-bit too.
struct PalCopiedTextCaption : PalScreenElement {
    s32 pending;                // 0x570
    u16 pendingText[0x200];     // 0x574
    s32 announce;               // 0x974
};

// US ButtonHintElement.
struct PalButtonHintElement : PalScreenElement {
};

// US StackedCaptionGroup.
struct PalStackedCaptionGroup : PalScreenElement {
    s32 count;                  // 0x570
    PalButtonHintElement items[4]; // 0x574: 0x570 bytes each
};

// US CyclingGlyphElement.
struct PalCyclingGlyphElement : PalScreenElement {
    s32 flag;                   // 0x570
};

// US TitleElement.
struct PalTitleElement : PalScreenElement {
    AnimRecord* icon;           // 0x570: the icon's record (FindAnimRecord), or 0
};

// US AimReticle (g_spinningSpriteElement).
struct PalAimReticleElement : PalScreenElement {
    f32 rateX;                  // 0x570: US AimReticle::rateX
    f32 rateY;                  // 0x574
    u8 pad578[0x580 - 0x578];
    f32 aim[4];                 // 0x580: US AimReticle::aim
    AimSpot* target;            // 0x590
    AnimRecord* icon;           // 0x594
    f32 alphaScale;             // 0x598
};

// US PromptElement, without US's third word: PAL's g_promptElement is 0x578 bytes (the next object,
// g_stackedCaptionGroup, starts 0x578 after it) and no PAL code reads past 0x574.
struct PalPromptElement : PalScreenElement {
    s32 controllerConnected;                  // 0x570: US PromptElement::controllerConnected
    s32 offersResume;                         // 0x574: US PromptElement::offersResume
};

// US LetterboxElement and BeatGlyphElement: the base alone (0x570 bytes, the size of their PAL
// objects g_letterboxElement, g_mzRubyCallGlyphElement and g_mzRubyResponseGlyphElement).
struct PalLetterboxElement : PalScreenElement {
};

struct PalBeatGlyphElement : PalScreenElement {
};

#endif
