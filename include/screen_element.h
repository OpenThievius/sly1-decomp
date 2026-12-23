// SPDX-License-Identifier: CC0-1.0
// The screen elements: every piece of the game's on-screen interface. The HUD's counters, the timer,
// the boss gauge, the captions and prompts, the title screen's logo and prompt, the pause menu, the
// map, the hideout's choice and movie selector, the Binocucom, the letterbox and the saving icon
// are 37 objects (screen_element_set.cpp), each with a table of methods (class_descriptors.cpp).
//
// The elements run as follows (screen_element_set.cpp, element_stack.cpp):
// - InstallScreenElements, once at start-up, installs the tables and calls init on each;
//   SetUpScreenElements calls setUp on each as a level starts.
// - Each frame UpdateElementStack hands the pad to the top element of g_elementStack (handlePad)
//   and then UpdateScreenElements calls updateSlide on all of them and steps g_screenFade.
// - QueueScreenElementDraws (queueDraw) runs before the world is drawn, DrawAllScreenElements
//   (draw of each element not hidden, then the fade and the saving icon) after it.
// - Owners show and hide them through their show and hide methods; an element slides in from a
//   screen edge (ScreenElementMode), stays its hold time (0: until hidden) and slides out, its
//   place worked out from its ElementPlace record against the screen or another element.
#ifndef SCREEN_ELEMENT_H
#define SCREEN_ELEMENT_H

#include "common.h"
#include "shapes.h"
#include "ramp_profile.h"
#include "pause_menu_page.h"   // PAUSE_MENU_LAYER_COUNT
#include "game_progress.h"     // EPISODE_COUNT
#include "placed_object.h"     // Vec4
#ifdef VERSION_EU
#include "pal_text_lines.h"
#endif
struct AimSpot;         // transform_object.h
struct Material;        // material.h
struct CaptionSpeaker;  // caption_speaker.h
struct Collider;        // collider.h
struct Effect;          // effect.h
struct Font;            // font.h
struct FrameStyle;      // font_frame.h
struct Hideout;         // hideout.h
struct Light;           // light.h
struct PadRecord;       // pad_record.h
struct SprintHourglass; // pickup.h
struct StepSequence;    // step_sequence.h
struct WarpPage;        // warp_page.h
struct World;           // world.h

// The elements' indices in g_screenElements (ScreenElement::index, ElementPlace::anchor).
enum ScreenElementIndex {
    SCREEN_ELEMENT_NONE = -1,       // ElementPlace::anchor: placed against the screen alone
    SCREEN_ELEMENT_LETTERBOX = 0,
    SCREEN_ELEMENT_BINOCUCOM = 1,
    SCREEN_ELEMENT_AIM_RETICLE = 2,
    SCREEN_ELEMENT_LIVES = 3,
    SCREEN_ELEMENT_CLUE_BOTTLES = 4,
    SCREEN_ELEMENT_KEYS = 5,
    SCREEN_ELEMENT_COINS = 6,
    SCREEN_ELEMENT_CHEST_COUNT = 7,
    SCREEN_ELEMENT_MINIGAME_COUNT = 8,
    SCREEN_ELEMENT_RACE_LAP = 9,
    SCREEN_ELEMENT_NITRO_COUNT = 10,
    SCREEN_ELEMENT_RACE_PLACE = 11,
    SCREEN_ELEMENT_HACKING_CODES = 12,
    SCREEN_ELEMENT_HACKING_HITS = 13,
    SCREEN_ELEMENT_BOSS_GAUGE = 14,
    SCREEN_ELEMENT_PIRANHA_COUNT = 15,
    SCREEN_ELEMENT_TIMER = 16,
    SCREEN_ELEMENT_SPRINT_CAPTION = 17,
    SCREEN_ELEMENT_BUTTON_HINT = 18,
    SCREEN_ELEMENT_SLIDING_CAPTION = 19,
    SCREEN_ELEMENT_LOCATION_CAPTION = 20,
    SCREEN_ELEMENT_REPLAY_PROMPT = 21,
    SCREEN_ELEMENT_WARP_MENU = 22,
    SCREEN_ELEMENT_HIDEOUT_CAPTION = 23,
    SCREEN_ELEMENT_MOVIE_SELECTOR = 24,
    SCREEN_ELEMENT_PAUSE_MENU = 25,
    SCREEN_ELEMENT_LEFT_PORTRAIT = 26,
    SCREEN_ELEMENT_RIGHT_PORTRAIT = 27,
    SCREEN_ELEMENT_VAN_TALLY = 28,
    SCREEN_ELEMENT_FIRE_SLUG_TALLY = 29,
    SCREEN_ELEMENT_TITLE = 30,
    SCREEN_ELEMENT_TITLE_PROMPT = 31,
    SCREEN_ELEMENT_OPENING_CREDITS = 32,
    SCREEN_ELEMENT_MZ_RUBY_CALL = 33,
    SCREEN_ELEMENT_MZ_RUBY_RESPONSE = 34,
    SCREEN_ELEMENT_SAVING_ICON = 35,
    SCREEN_ELEMENT_COMPLETION_PERCENT = 36,
    SCREEN_ELEMENT_COUNT = 37,
};

// A screen element's mode (ScreenElement::mode, SetScreenElementMode).
enum ScreenElementMode {
    SCREEN_ELEMENT_MODE_HIDDEN = 0,
    SCREEN_ELEMENT_MODE_SLIDING_IN = 1,
    SCREEN_ELEMENT_MODE_SHOWN = 2,
    SCREEN_ELEMENT_MODE_SLIDING_OUT = 3
};

// The screen edge an element slides in from (ElementPlace::slideEdge).
enum ScreenEdge {
    SCREEN_EDGE_NONE = -1,      // no slide: the elements that draw an entrance of their own from the blend, such
                                // as the letterbox and the menus
    SCREEN_EDGE_LEFT = 0,
    SCREEN_EDGE_RIGHT = 1,
    SCREEN_EDGE_TOP = 2,
    SCREEN_EDGE_BOTTOM = 3
};

// Where an element sits against its anchor (ElementPlace::relation).
enum ElementRelation {
    ELEMENT_RELATION_NONE = -1,
    ELEMENT_RELATION_RIGHT_OF = 0,
    ELEMENT_RELATION_LEFT_OF = 1,
    ELEMENT_RELATION_BELOW = 2,
    ELEMENT_RELATION_ABOVE = 3
};

// Where an element goes (g_elementPlaces, by ScreenElementIndex). It is placed in the free area: the
// screen, less the first element along the anchor chain that is on the screen with it
// (AreScreenElementsTogether). So an anchored element moves aside while its anchor shows (the keys
// below the clue bottles) and takes the place back when the anchor goes.
struct ElementPlace {
    f32 marginX;    // from the free area's left edge (> 0) or right edge (< 0); 0 centers the element
    f32 marginY;    // the same from the top (> 0) or the bottom (< 0)
    s32 slideEdge;  // the side of the screen it slides in from (ScreenEdge)
    s32 anchor;     // the element it is placed against (ScreenElementIndex), SCREEN_ELEMENT_NONE for the screen
    s32 relation;   // which side of that element (ElementRelation)
};

struct ScreenElement;
struct StateWalker;     // state_walker.h

// A character of an element's text (the setText slot's): PAL's text is 16-bit.
#ifdef VERSION_EU
typedef u16 ElementChar;
#else
typedef char ElementChar;
#endif

// A screen element's methods. The base's are named beside them; an element's own table replaces
// those it does its own way.
struct ScreenElementMethods {
    void (*init)(ScreenElement* self, s32 index);                  // InitScreenElement
    void (*setUp)(ScreenElement* self);                            // SetupScreenElementText in the base
    void (*updateSlide)(ScreenElement* self);                      // each frame: slides the element, and steps
                                                                   // what it counts or times
                                                                   // (UpdateScreenElementSlide)
    void (*setTopOfStack)(ScreenElement* self, s32 top);           // it became the top of the element stack
                                                                   // (1) or is no longer (0)
    void (*handlePad)(ScreenElement* self, PadRecord* pad);        // the pad, while the top of the stack
                                                                   // (UpdateElementStack)
    void (*reset)(ScreenElement* self);                            // hide at once (ResetScreenElement)
    void (*pushed)(ScreenElement* self);                           // it was pushed on the element stack
                                                                   // (PushStackElement)
    void (*popped)(ScreenElement* self);                           // it was popped off it (PopStackElement)
    void (*setText)(ScreenElement* self, const ElementChar* text); // SetScreenElementText (PAL:
                                                                   // SetScreenElementWideText)
    void (*draw)(ScreenElement* self);                             // DrawScreenElementText
    void (*queueDraw)(ScreenElement* self);                        // queue its draw while shown
                                                                   // (QueueEachScreenElementDraw)
    f32 (*slideInTime)(ScreenElement* self);                       // seconds to slide in
    f32 (*holdTime)(ScreenElement* self);                          // seconds to stay, 0 for always
    f32 (*slideOutTime)(ScreenElement* self);                      // seconds to slide out
    void (*show)(ScreenElement* self);                             // ShowScreenElement
    void (*hide)(ScreenElement* self);                             // HideScreenElement
    void (*setMode)(ScreenElement* self, s32 mode);                // SetScreenElementMode
    void (*setClock)(ScreenElement* self, f32* clock);             // use another clock (SetScreenElementClock)
    s32 (*isOnScreenWith)(ScreenElement* self, ScreenElement* other); // both on screen together
                                                                      // (AreScreenElementsTogether)
    void (*reserved)(ScreenElement* self);                         // unused, 0 in every table
};

// The types of the table's slots, to define a table with.
typedef void (*ElementFn)(ScreenElement* self);
typedef void (*ElementIntFn)(ScreenElement* self, s32 value);
typedef void (*ElementPadFn)(ScreenElement* self, PadRecord* pad);
typedef void (*ElementTextFn)(ScreenElement* self, const ElementChar* text);
typedef f32 (*ElementTimeFn)(ScreenElement* self);
typedef void (*ElementClockFn)(ScreenElement* self, f32* clock);
typedef s32 (*ElementPairFn)(ScreenElement* self, ScreenElement* other);

// The characters an element's text holds, its terminator included (ScreenElement::text).
#define SCREEN_ELEMENT_TEXT_CAPACITY 512

// A text's color with no tint: opaque, every channel at the GS's 1.0.
#define TEXT_COLOR_NO_TINT 0xFF808080
// The same, slightly translucent.
#define TEXT_COLOR_TRANSLUCENT 0xDF7F7F7F

// The base element: a line or more of text that slides in from an edge of the screen.
struct ScreenElement {
    const ScreenElementMethods* vt;
    Font* font;                 // the font the text is drawn with
    ElementChar text[SCREEN_ELEMENT_TEXT_CAPACITY]; // the text; an empty one hides the element
#ifdef VERSION_EU
    PalTextLines lines;         // the text's line breaks
#endif
    Rgba color;                 // the text's color, its alpha 0 to 255
    f32 scale;                  // the text's size
    FrameStyle* frame;          // the frame drawn behind the text, null for none
    s32 index;                  // its ScreenElementIndex
    ElementPlace* place;        // its record of g_elementPlaces
    f32 x;                      // where it is now
    f32 y;
    f32 shownX;                 // where it rests when shown
    f32 shownY;
    f32 hiddenX;                // where it is when hidden, off the screen
    f32 hiddenY;
    f32 w;                      // size
    f32 h;
    f32 blend;                  // 0 hidden to 1 shown
    f32 inTime;                 // seconds to slide in
    f32 holdTime;               // seconds to stay, 0 for always
    f32 outTime;                // seconds to slide out
    f32 slideOffset;            // how far into its slide it already was when the mode began, in seconds
    s32 mode;                   // a ScreenElementMode
    f32 modeSince;              // the clock when the mode began
    f32* clock;                 // the clock it reads (g_gameClock.elapsed by default)
    s32 open;                   // 1 while a menu is open; the menus alone use it
};

// A counter of the HUD: the lives, clue bottles, keys, coins, a minigame's score ... (`index` says
// which). It follows a counter kept elsewhere, counting up or down to it.
struct CounterCaption : ScreenElement {
    s32 shownCount;             // the count on the display, -1 before the first update
    s32* target;                // the counter it follows
    s32* limit;                 // the total beside it (the 5 of "3/5"), for those that have one
    f32 rate;                   // counts per second
    f32 fraction;               // the part of a count carried over to the next update
    void (*onDone)(void* arg);  // called once with doneArg when it reaches the counter
    World* doneArg;
    s32 ownCount;               // the counter of a caption whose count is kept nowhere else (`target` points here)
};

// What a timer is doing (TimerElement::state, SetTimerState).
enum TimerState {
    TIMER_STATE_STOPPED = 0,    // slides out by itself
    TIMER_STATE_SHOWN = 1,      // on the screen at its start time, not yet counting (ShowTimer)
    TIMER_STATE_COUNTING = 2,   // counts at its rate, ticking (StepTimer)
};

// TimerElement::warnAt for no warning.
#define TIMER_NO_WARNING 3.4028235e+38f
// The stopwatch of the counters' font, the first character of the timer's text.
#define TIMER_GLYPH_CLOCK 'T'

struct TimerElement;

// What a timer's callback (TimerElementFn) is called for.
enum TimerEvent {
    TIMER_EVENT_WARNED = 0,     // the time passed warnAt (onWarn)
    TIMER_EVENT_EXPIRED = 1,    // the time reached the limit (onEnd)
};
typedef void (*TimerElementFn)(TimerElement* self, s32 event);

// The timer (g_timerElement): the clock of the minigames and Master Thief Sprints, at the bottom
// left. It counts up or down and shows minutes and seconds, or seconds and tenths below ten.
struct TimerElement : ScreenElement {
    s32 state;                  // a TimerState (SetTimerState)
    f32 stateSince;             // the clock when the state began
    f32 time;                   // seconds on the timer
    f32 rate;                   // seconds per second, negative to count down
    s32 lastSecond;             // the whole second last ticked, -1 at the start
    s32 lastTenth;              // the tenth of a second last seen, -1 at the start
    f32 warnAt;                 // the time to warn at, or TIMER_NO_WARNING
    Rgba warnColor;             // the color of the time once warned
    TimerElementFn onWarn;      // called once, with TIMER_EVENT_WARNED, when the time passes warnAt
    s32 warned;                 // 1 once warnAt is passed
    f32 limit;                  // the time it stops at
    TimerElementFn onEnd;       // called, with TIMER_EVENT_EXPIRED, when the time reaches the limit
    s32 hideWhenStopped;        // slide out as soon as it stops, rather than a second later
};

// The bosses' health gauge (g_bossGauge), down the left side of the screen: an outlined bar and
// below it the boss's face, which looks the worse the fewer segments are left. Each hit takes a
// cell off the bar (DecrementBossGauge). InitBossGauge sets its segments up by episode.
struct BossGauge : ScreenElement {
    s32 segmentCount;       // segments of the whole bar
    s32 cellsPerSegment;    // hits a segment takes
    s32 cellCount;          // cells of the whole bar
    s32 segmentsLeft;       // it picks the boss's face too
    s32 cellsLeft;          // cells left of the current segment
    f32 fill;               // the filled part of the bar, 0 to 1, eased toward fillTarget
    f32 fillTarget;         // the cells left over cellCount
    f32 changedAt;          // the clock when a cell was last taken, 0 for never
    f32 barX;               // the bar inside its outline, from the element's corner
    f32 barY;
    f32 barW;
    f32 barH;
    f32 faceX;              // the center of the boss's face, from the element's corner
    f32 faceY;
};

// A caption that fades in and out with its frame: the button hint at the bottom left
// (g_buttonHintElement: the thief move just selected, a cheat's message, the save pages' buttons) and
// the lines of the opening credits.
struct FramedCaption : ScreenElement {
};

// A caption whose letters slide in one by one (g_slidingCaption). A new text waits, by its pointer,
// until the caption has slid out. Unused.
struct SlidingCaption : ScreenElement {
    s32 pending;                // a new text waits
    const ElementChar* pendingText;
};

// The caption of a place, at the bottom right (g_locationCaption): the level just entered, the level
// an entrance or an entry of the map leads to, or the episode chosen in the hideout, with the icons
// of its goals. A new text waits, copied, until the caption has slid out.
struct LocationCaption : ScreenElement {
    s32 pending;                // a new text waits
    ElementChar pendingText[SCREEN_ELEMENT_TEXT_CAPACITY];
    s32 announcing;             // 1 while it names the level just entered, on the letterbox's bar
};

// Bentley's icon with a pulsing L1 button beside it, at the bottom left: his last briefing can be
// heard again (g_replayPromptElement).
struct ReplayPromptElement : ScreenElement {
    StepSequence* owner;        // the briefing it offers (SEQUENCE_STATE_REPLAY_OFFERED), or null
};

// The title screen's logo, or the game's name as text without it (g_titleElement).
struct TitleElement : ScreenElement {
    Material* logo;             // the logo's picture, or null
};

// The title screen's prompt (g_titlePromptElement): "Press START button for New Game" or "... to
// Resume Game" over "Press SELECT button for Menu", or "No Controller".
struct TitlePromptElement : ScreenElement {
    s32 controllerConnected;
    s32 offersResume;           // the newest save has been played: START resumes it
#ifndef VERSION_EU
    s32 pending;                // rebuild the text once hidden; unused
#endif
};

// The font the boxes around the captions and the menus are cut from.
#define SCREEN_ELEMENT_FRAME_FONT FONT_ID_COUNTER

// The height of each of the letterbox's bars, which the elements at the screen's edges move by to clear them.
#ifdef VERSION_EU
#define LETTERBOX_HEIGHT 54.305084f
#else
#define LETTERBOX_HEIGHT 66.40001f
#endif

// The cutscenes' black bars (g_letterboxElement).
struct LetterboxElement : ScreenElement {
};

// An icon that pops up on the beat of Mz. Ruby's game (g_mzRubyCallGlyphElement as she calls,
// g_mzRubyResponseGlyphElement as Sly answers).
struct BeatGlyphElement : ScreenElement {
};

// The saving icon (g_savingIconElement): Sly's mask blinking at the bottom left, with the completion
// percent after it, while the game saves by itself.
struct SavingIconElement : ScreenElement {
    s32 withLetterbox;          // 1 while it drops with the letterbox's bar, whose first 2 s it is shown with
};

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
    Rgba unusedColor;           // the same as color
    Rgba color;                 // black and gray by turns; it goes toward g_scanLineBrightColor by brightness
    f32 brightness;             // 0 to 1; the brighter, the more static dots on the line
    f32 restBrightness;         // a faint random brightness it settles at
    RampProfileHead ramp;       // how it settles, at random speeds
};

typedef char check_PortraitScanLine[sizeof(PortraitScanLine) == 0x2C ? 1 : -1];

// PortraitWindow::speaking: whose line it is.
enum PortraitSpeech {
    PORTRAIT_LISTENING = 0,
    PORTRAIT_SPEAKING = 1
};

// PortraitWindow::phase.
enum PortraitPhase {
    PORTRAIT_PHASE_OPENING = 0,
    PORTRAIT_PHASE_OPEN = 1,
    PORTRAIT_PHASE_CLOSING = 2,
    PORTRAIT_PHASE_CLOSED = 3
};

// A speaker's portrait beside the caption box: a D-shaped television window whose flat side stands
// against the screen's edge, with flickering scan lines behind the speaker's talking head and a rim that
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

// A marker the Binocucom keeps on an object in view (UpdateBinocucomMarkersOfKind).
struct BinocucomMarker {
    Collider* target;           // the clue bottle or breakable the marker shows
    Effect* effect;             // the marker's effect on it
};

// What the Binocucom screen shows (BinocucomScreen::state). LOOK and CONVERSATION draw the
// Binocucom's view itself; the captions use only its text box, for conversations held without it,
// and the turret sight only its reticle.
enum BinocucomState {
    BINOCUCOM_STATE_NONE = -1,              // before SetupBinocucomScreen
    BINOCUCOM_STATE_OFF = 0,                // not shown
    BINOCUCOM_STATE_LOOK = 1,               // Sly looks through the Binocucom: the whole view, the stick
                                            // hints, the vault rewards' markers and labels; the aim follows
                                            // the sticks
    BINOCUCOM_STATE_CONVERSATION = 2,       // a conversation held through the Binocucom
                                            // (SEQUENCE_MODE_CONVERSATION) over the whole view; the portrait
                                            // windows turn with the sticks (QueuePortraitDraw)
    BINOCUCOM_STATE_FRAMED_CAPTION = 3,     // a conversation shown at once (SEQUENCE_MODE_FRAMED_CAPTION): no
                                            // view, the text box in its frame, the portraits beside it
    BINOCUCOM_STATE_CUTSCENE_CAPTION = 4,   // a cutscene's captions (SEQUENCE_MODE_CUTSCENE): no view, two
                                            // wider and smaller lines lower down, the portraits at their
                                            // speakers' points in the world
    BINOCUCOM_STATE_TURRET_SIGHT = 5,       // the sight of the turret in use (HandleTurretActivation): the
                                            // reticle alone, held below the center, its colors by what it
                                            // aims at
};

// The sides of the view an arrow points off screen toward (BinocucomScreen::arrowWanted).
enum BinocucomArrow {
    BINOCUCOM_ARROW_LEFT = 0,
    BINOCUCOM_ARROW_RIGHT = 1,
    BINOCUCOM_ARROW_UP = 2,
    BINOCUCOM_ARROW_DOWN = 3,
    BINOCUCOM_ARROW_COUNT
};

// BinocucomScreen::reticlePalette: the reticle's colors by what the turret's sight aims at
// (AimTurret); DrawBinocucomReticle picks the color pair, and the target camera does not zoom out
// on yellow (UpdateTargetCameraController).
enum ReticlePalette {
    RETICLE_PALETTE_BLUE = 0,       // nothing of note (gray and white on the turret sight)
    RETICLE_PALETTE_YELLOW = 1,     // a guard or one of the linked objects
    RETICLE_PALETTE_RED = 2,        // the player or Murray
};

// The line breaks the Binocucom's text keeps (US, BinocucomScreen::lineBreaks), and the markers it
// holds (BinocucomScreen::markers).
#define BINOCUCOM_LINE_BREAK_CAPACITY 16
#define BINOCUCOM_MARKER_CAPACITY 31

// The Binocucom's screen element (g_binocucomScreen), pushed on g_elementStack when Sly raises the
// Binocucom and when a step sequence shows its text (ShowStepSequenceText). Its view: the screen
// darkened above and below the two fused eyepieces, their colored rim, the reticle, the compass,
// the zoom gauge and, while Sly looks, the stick hints, the arrows toward off-screen clue bottles
// and breakables and the Binocucom labels (the episode's blueprints and the Computer Hacking
// reward). In a conversation it types the sequence's message out in the text box at the bottom;
// g_leftPortrait and g_rightPortrait are the speakers' portrait windows beside it.
struct BinocucomScreen : ScreenElement {
    s32 state;                  // a BinocucomState (SetBinocucomState)
    f32 stateSince;             // when the state was entered; unused
    f32 textSince;              // when the text was set: its typing starts here
#ifndef VERSION_EU
    // PAL keeps the line breaks in the base's `lines`
    s32 lineCount;              // line breaks found in the text
    s32 lineBreaks[BINOCUCOM_LINE_BREAK_CAPACITY]; // the character index of each
    u8 reserved[64];
#endif
    f32 charsPerSecond;         // the typing speed, or the message's length over its voice line's time
                                // (StartSequenceStep)
    Rgba textColor;             // the speaker's color
#ifdef VERSION_EU
    u8 buttonGlyph;             // the glyph of the button a step waits for, drawn pulsing beside the text (0 none)
#else
    char buttonGlyph;           // the glyph of the button a step waits for, drawn pulsing beside the text (0 none)
#endif
    PlacedObject* subject;      // the object a line is about, which the target camera looks at
                                // (UpdateTargetCameraController)
    f32 targetZoom;             // 0 to 1, the zoom a step waits for the camera to reach
    f32 aimX;                   // the reticle's offset from its resting place, eased toward the sticks
                                // (HandleBinocucomInput)
    f32 aimY;
    f32 colorPhase;             // the angle the rim's and reticle's color wave has turned, faster with the
                                // right stick
    Font* compassFont;          // a smaller copy of the font, for the compass
    f32 compassScroll;          // 0 to 1, how far the compass's ticks have scrolled with the aim
    s32 lensMaskQwc;            // the length of lensMaskPacket in quadwords
    u8* lensMaskPacket;         // the GS packet of the darkened bands around the eyepieces, built once
                                // (SetupBinocucomScreen) and sent every frame (DrawBinocucomScreen)
    s32 reticlePalette;         // a ReticlePalette (AimTurret)
    StepSequence* sequence;     // the sequence whose text it shows, null while Sly only looks
    s32 markersOn;              // 1 while the blueprints' markers are kept (UpdateBinocucomMarkers)
    s32 savedMarkersOn;         // markersOn when the screen was last closed (SetBinocucomScreenOpen)
    s32 arrowWanted[BINOCUCOM_ARROW_COUNT]; // 1 for each side a wanted object lies off screen
                                            // (UpdateBinocucomMarkersOfKind)
    f32 arrowGlow[BINOCUCOM_ARROW_COUNT]; // each side's arrow brightness, ramped toward arrowWanted
    f32 lastMarkerTime;         // when the last marker started (0 once they end)
    s32 markerCount;            // the markers below
    BinocucomMarker markers[BINOCUCOM_MARKER_CAPACITY];
#ifdef VERSION_EU
    u8 unused[12];
#else
    u8 unused[8];
#endif
};

#ifdef VERSION_EU
typedef char check_BinocucomScreen[sizeof(BinocucomScreen) == 0x6E8 ? 1 : -1];
#else
typedef char check_BinocucomScreen[sizeof(BinocucomScreen) == 0x458 ? 1 : -1];
#endif

// The pause menu (g_pauseMenuElement): a box of pages (PauseMenuPage, pause_menu_page.h). Three
// layers each ask for a page, and the highest one asking shows its page (SetPauseMenuLayerPage); the
// box grows from its center as it slides in and out.
struct PauseMenu : ScreenElement {
    s32 page;                   // the page on view (a PauseMenuPage)
    s32 cursor;                 // the highlighted item of that page
    s32 layerPages[PAUSE_MENU_LAYER_COUNT]; // the page each PauseMenuLayer asks for
    s32 queued;                 // 1 while a page waits for the slide out to finish
    s32 queuedPage;             // that page
    s32 savePage;               // the page whose choice started a save (CONFIRM_QUIT, which leaves the game
                                // once saved, or SAVE_GAME), PAUSE_MENU_PAGE_NONE for the autosave
    StateWalker* walker;        // the state walker a script passed with the page (ShowPauseMenuPageForWalker),
                                // which the race's "Try again?" sends to its answer's key
    f32 fade;                   // 0 to 1, the alpha of the menu and of the counter captions over it; on the
                                // main page it eases toward 1 - the right stick's push
    s32 voicePlaying;           // 1 while the page's voice line plays
};

// The warp menu (g_warpMenu): the map screen, which shows one warp page (warp_page.h) at a time.
struct WarpMenu : ScreenElement {
    WarpPage* current;          // the page on view, null for none
    WarpPage* pages[EPISODE_COUNT]; // the level's warp pages by episode (StartWarpPage enters them)
    f32 cursorScale;            // eased toward cursorScaleTarget; unused
    f32 cursorScaleTarget;      // 1, or g_warpMenuUnavailableScale over an entry that cannot be warped to
};

// The hideout's caption (g_hideoutCaptionText), which runs the hideout's episode choice from the pad.
struct HideoutCaption : ScreenElement {
    Hideout* hideout;           // the hideout whose choice it runs (StartHideout), null outside the hideout
    s32 voicePlaying;           // 1 while an episode's voice line plays
    f32 lastLineTime;           // when the last episode line started; -g_hideoutEpisodeLineGap at first, so
                                // that a line may play at once
};

// Bentley's movie selector in the hideout (g_movieSelector): a 4x4 grid of the sixteen movies (movie.h).
struct MovieSelector : ScreenElement {
    s32 cursor;                 // the movie under the cursor; opening puts it on the last unlocked one
};

// The states of g_sprintCaption (SprintCaption::state), the Master Thief Sprint's caption.
enum SprintCaptionState {
    SPRINT_CAPTION_STATE_OFF = 0,
    SPRINT_CAPTION_STATE_AVAILABLE = 1,     // at the level's start when its entry passes IsSprintUnlocked:
                                            // the sprint can be started
    SPRINT_CAPTION_STATE_RUNNING = 2,       // the sprint's hourglass was collected (SetSprintHourglassState):
                                            // the timer counts down
    SPRINT_CAPTION_STATE_FINISHED = 3,      // the timer stopped or a finishing exit was reached
                                            // (TakeLevelExit): the result page opens
    SPRINT_CAPTION_STATE_LEFT_LEVEL = 4,    // the level was left another way while the state was 2 or more
                                            // (TakeLevelExit)
};

// The caption above the timer (g_sprintCaption): the bonus commentary's
// prompt and credits as a level starts, and during the Master Thief Sprint its start message or
// the best time (sprint_commentary.cpp).
struct SprintCaption : ScreenElement {
    s32 state;                  // a SprintCaptionState (SetSprintCaptionState)
    f32 stateSince;             // the clock when `state` was set; unused
    s32 active;                 // state != 0
    s32 commentaryPrompt;       // 1 while "Press L for Bonus Commentary" is up: L1 then starts the commentary
                                // (UpdateSprintCaption)
    SprintHourglass* hourglass; // the sprint's hourglass pickup once it starts (StartSprintHourglass);
                                // cleared by InitSprintCaption; unused
};

// The aim reticle (g_aimReticle): the spinning sprite the turret van and Sly's jetpack aim with.
struct AimReticle : ScreenElement {
    Vec4 aimRate;               // the speed of aim's x and y, eased to the stick (SteerTurretVanReticle)
    Vec4 aim;                   // the point aimed at: x and y on the screen, -1 to 1, and its depth
    AimSpot* target;            // the spot under the reticle, or null (SteerTurretVanReticle)
    Material* icon;             // the sprite (RETICLE_ICON)
    f32 alphaScale;             // 0 to 1, eased as the menus and fades come and go (DrawAimReticle)
};

// The lines of credits on screen at most (OpeningCredits::lineCaptions).
#define OPENING_CREDITS_LINE_COUNT 4

// The credits over the opening scene in Paris ("Sony Computer Entertainment America Presents" ...
// "And Introducing Carmelita Montoya Fox") and the caption of the place and time that ends it
// ("Paris, France, 4:20 am"): lines the scene's animation posts one by one (ANIM_EVENT_SHOW_CREDITS,
// ANIM_EVENT_POST_CREDIT_LINE), stacked downward, each a caption that fades in and out on the
// animation's clock (opening_credits.cpp).
struct OpeningCredits : ScreenElement {
    s32 lineCount;              // how many of lineCaptions are in use
    FramedCaption lineCaptions[OPENING_CREDITS_LINE_COUNT];
};

#ifdef VERSION_EU
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x570 ? 1 : -1];
#else
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x260 ? 1 : -1];
#endif

#endif
