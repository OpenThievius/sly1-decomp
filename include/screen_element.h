// SPDX-License-Identifier: CC0-1.0
// The screen elements: every piece of the game's on-screen interface (the HUD's counters, the
// timer, the boss gauge, captions and prompts, the title screen's logo and prompt, the pause menu,
// the map list, the hideout's choice and movie selector, the Binocucom, the letterbox, the saving
// icon): 37 objects in .data (g_livesCaption ... g_completionPercentCaption, listed by
// g_screenElements in ScreenElementIndex order), each with a 20-slot table of functions
// (ScreenElementMethods; g_livesCaptionMethods ... g_sprintCaptionMethods).
//
// How they run (screen_element_set.cpp, element_stack.cpp):
// - InstallScreenElements, once at start-up, installs the tables and calls init on each;
//   InitScreenElements calls setUp on each as a level starts.
// - Each frame UpdateElementStack hands the pad to the top element of g_elementStack (handlePad)
//   and then UpdateScreenElements calls updateSlide on all 37 and steps g_screenFade.
// - QueueScreenElementDraws (queueDraw) runs before the world is drawn, DrawAllScreenElements
//   (draw of each element not hidden, then the fade and the saving icon) after it.
// - Owners show and hide them through their show and hide methods; an element slides in from a
//   screen edge (ScreenElementMode), stays its hold time (0: until hidden) and slides out, its
//   place worked out from its ElementPlace record against the screen or another element.
//
// ScreenElement is the base: the fields the generic slots (InitScreenElement ...
// SetScreenElementClock) use, up to 0x260; the derived elements add their own from 0x260 on. The
// globals' sizes are not all known (the labels in .data are 0x23C to 0x298 apart, and some labels
// sit inside an object): no sizeof check is made for most variants.
#ifndef SCREEN_ELEMENT_H
#define SCREEN_ELEMENT_H

#include "common.h"
#include "shapes.h"
#include "pause_menu_page.h"   // PAUSE_MENU_LAYER_COUNT
#include "game_progress.h"     // EPISODE_COUNT
#ifdef VERSION_EU
#include "pal_text_lines.h"
#endif
struct World;           // world.h

struct AimSpot;         // transform_object.h
struct AnimRecord;      // cursor_animator.h
struct Light;           // light.h
struct Hideout;         // hideout.h
struct Effect;          // effect.h
struct Collider;        // collider.h
struct CaptionSpeaker;  // caption_speaker.h
struct PlacedObject;    // placed_object.h
struct BaseObject;
struct SprintHourglass; // pickup.h

struct Font;        // the font (include/font.h): a game object with a vtable at +0x4C
struct FrameStyle;  // a text frame's style (include/font_frame.h)
struct WarpPage;    // a warp page (include/warp_page.h)
struct PadRecord;   // the pad's state (include/pad_record.h)

// A four-byte word that may sit at any address.
struct __attribute__((packed)) S32P { s32 v; };
// A float that may sit at any address.
struct __attribute__((packed)) F32P { f32 v; };

// The elements' indices in g_screenElements (ScreenElement::index, ElementPlace::anchor).
enum ScreenElementIndex {
    SCREEN_ELEMENT_NONE = -1,       // ElementPlace::anchor: placed against the screen alone
    SCREEN_ELEMENT_LETTERBOX = 0,
    SCREEN_ELEMENT_BINOCUCOM = 1,
    SCREEN_ELEMENT_SPINNING_SPRITE = 2,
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
    SCREEN_ELEMENT_GAUGE_BAR = 14,
    SCREEN_ELEMENT_SWAMP_SKIFF_FUEL = 15,
    SCREEN_ELEMENT_TIMER = 16,
    SCREEN_ELEMENT_SPRINT_CAPTION = 17,
    SCREEN_ELEMENT_BUTTON_HINT = 18,
    SCREEN_ELEMENT_POINTER_TEXT = 19,
    SCREEN_ELEMENT_COPIED_TEXT = 20,
    SCREEN_ELEMENT_REPLAY_PROMPT = 21,
    SCREEN_ELEMENT_MAP_SCREEN = 22,
    SCREEN_ELEMENT_HIDEOUT_CAPTION = 23,
    SCREEN_ELEMENT_MOVIE_SELECTOR = 24,
    SCREEN_ELEMENT_PAUSE_MENU = 25,
    SCREEN_ELEMENT_LEFT_ARC = 26,
    SCREEN_ELEMENT_RIGHT_ARC = 27,
    SCREEN_ELEMENT_FIRST_TALLY = 28,
    SCREEN_ELEMENT_SECOND_TALLY = 29,
    SCREEN_ELEMENT_TITLE = 30,
    SCREEN_ELEMENT_PROMPT = 31,
    SCREEN_ELEMENT_ITEM_COLUMN = 32,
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

// The screen edge an element slides in from (ElementPlace::from).
enum ScreenEdge {
    SCREEN_EDGE_NONE = -1,      // no slide: the hidden place is the shown place (the letterbox, the Binocucom, the menus and the
                                // others that draw their own entrance by the blend)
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

// Where an element goes: one 20-byte record of g_elementPlaces per element, in the order of
// g_screenElements (PlaceScreenElement reads them, InitScreenElement picks the element's). The
// free area is the screen, less the first element along the anchor chain that is on screen with
// this one (AreScreenElementsTogether): an anchored element moves aside while its anchor shows
// (the keys below the clue bottles) and takes the place back when the anchor goes.
struct ElementPlace {
    f32 dx;         // distance from the free area's edge: > 0 from the left, < 0 from the right; 0 puts the
                    //       element at (right - left - w) / 2, the center of the screen when nothing narrows it
    f32 dy;         // the same from the top (> 0) or the bottom (< 0)
    s32 from;       // the side the element slides in from (ScreenEdge)
    s32 anchor;     // the index of the element it is placed against, SCREEN_ELEMENT_NONE for the screen
    s32 relation;   // which side of that element (ElementRelation)
};

typedef char check_ElementPlace[sizeof(ElementPlace) == 20 ? 1 : -1];   // InitScreenElement steps 20 bytes

// g_elementPlaces: the 37 elements' places and a word after them.
struct ElementPlaceTable {
    ElementPlace e[SCREEN_ELEMENT_COUNT];
    s32 end;
};

struct ScreenElement;
struct StepSequence;    // include/step_sequence.h

// A character of an element's text (the setText slot's): PAL's text is 16-bit.
#ifdef VERSION_EU
typedef u16 ElementChar;
#else
typedef char ElementChar;
#endif

// A screen element's method table: 20 slots. Those the base fills are the generic ones; the
// derived tables replace init, setUp, updateSlide, setText, draw, show, hide, setMode and so on
// with their own.
struct ScreenElementMethods {
    void (*init)(ScreenElement* self, s32 index);                  // InitScreenElement
    void (*setUp)(ScreenElement* self);                            // SetupScreenElementText in the base
    void (*updateSlide)(ScreenElement* self);                      // UpdateScreenElementSlide
    void (*setTopOfStack)(ScreenElement* self, s32 top);           // told it is (1) or is no longer (0) the top of a stack (PushStackElement)
    void (*handlePad)(ScreenElement* self, PadRecord* pad);        // the pad, while the top of the stack (UpdateElementStack)
    void (*reset)(ScreenElement* self);                            // setMode(self, 0) (ResetScreenElement)
    void (*pushed)(ScreenElement* self);                           // it was pushed on an element stack (PushStackElement)
    void (*popped)(ScreenElement* self);                           // it was popped off it (PopStackElement)
    void (*setText)(ScreenElement* self, const ElementChar* text); // SetScreenElementText (PAL: SetScreenElementWideText)
    void (*draw)(ScreenElement* self);                             // DrawScreenElementText
    void (*queueDraw)(ScreenElement* self);                        // queue its draw while shown (QueueEachScreenElementDraw)
    f32 (*slideInTime)(ScreenElement* self);                       // seconds to slide in
    f32 (*holdTime)(ScreenElement* self);                          // seconds to stay, 0 for always
    f32 (*slideOutTime)(ScreenElement* self);                      // seconds to slide out
    void (*show)(ScreenElement* self);                             // ShowScreenElement
    void (*hide)(ScreenElement* self);                             // HideScreenElement
    void (*setMode)(ScreenElement* self, s32 mode);                // SetScreenElementMode
    void (*setClock)(ScreenElement* self, f32* clock);             // use another clock (SetScreenElementClock)
    s32 (*isOnScreenWith)(ScreenElement* self, ScreenElement* other); // both on screen together (AreScreenElementsTogether)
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

// A text's color with no tint (the top byte is the alpha).
#define TEXT_COLOR_NO_TINT 0xFF808080
// A text's color with no tint (0x7F, about the GS's 1.0) at alpha 0xDF: the captions' translucent
// text (InitPointerTextCaption, InitWarpMenu).
#define TEXT_COLOR_TRANSLUCENT 0xDF7F7F7F

// The base element, 0x260 bytes (the four items of g_itemColumn are this big).
struct ScreenElement {
    const ScreenElementMethods* vt;
    Font* font;                             // the font object (GetFontById) the text is drawn with
#ifdef VERSION_EU
    // PAL: 16-bit characters, then the text's line breaks (PalTextLines, pal_text_lines.h), so
    // `color` is at 0x518 and every field after it 0x310 later than in US
    u16 wideText[SCREEN_ELEMENT_TEXT_CAPACITY]; // PAL 0x008: its first character is the visible flag
    PalTextLines lines;                     // PAL 0x408: the text's line breaks
#else
    char text[SCREEN_ELEMENT_TEXT_CAPACITY]; // the text; its first byte is the element's visible flag
#endif
    Rgba color;                 // TEXT_COLOR_NO_TINT is "no tint"
    f32 scale;                  // text size
    FrameStyle* frame;          // the style of the frame drawn behind the text (its font first), or 0
    s32 index;                  // position in g_screenElements
    ElementPlace* place;        // its record of g_elementPlaces
    f32 x;                      // where it is now
    f32 y;
    f32 shownX;                 // where it rests when shown
    f32 shownY;
    f32 hiddenX;                // where it is when hidden (off the screen)
    f32 hiddenY;
    f32 w;                      // size
    f32 h;
    f32 blend;                  // 0 hidden to 1 shown
    f32 inTime;                 // seconds to slide in (slideInTime)
    f32 holdTime;               // seconds to stay (holdTime), 0 for always
    f32 outTime;                // seconds to slide out (slideOutTime)
    f32 offset;                 // how far into the slide it was when the mode began
    s32 mode;                   // a ScreenElementMode
    f32 since;                  // the clock when the mode began
    f32* clock;                 // the clock it reads (g_gameClock.elapsed by default)
    s32 open;                   // 1 while the menu screen is open (the menus' show and hide set it; the other elements leave it 0)
};

// The sixteen counter captions (g_livesCaptionMethods ... g_completionPercentCaptionMethods, one table
// shape): a text that follows a counter, `index` telling which one (FormatCounterCaption), and counts
// to it.
struct CounterCaption : ScreenElement {
    s32 shown;                  // the value on the display, -1 before the first update
    s32* target;                // the counter it follows
    s32* limit;                 // a second counter (the "of" in "3/5")
    f32 rate;                   // counts per second (6000.0 at the start)
    f32 fraction;               // the part of a count not yet taken
    void (*onDone)(void* arg);  // called once with doneArg when it reaches the counter; its installers disagree
                                //        (AwardLuckyCharm takes the World, AddLife nothing), so each is cast to this
    World* doneArg;
    s32 own;                    // g_completionPercentCaption only: a count of its own that `target` points at (UpdatePauseMenu)
};

// What a timer is doing (TimerElement::state, SetTimerState).
enum TimerState {
    TIMER_STATE_STOPPED = 0,    // hides itself a second later in modes 1 and 2 (UpdateTimerElement)
    TIMER_STATE_SHOWN = 1,      // on screen at its start time, not yet counting (StartTimer)
    TIMER_STATE_COUNTING = 2,   // counts at its rate, ticking (StepTimer)
};

// The timer's warnAt when it has no warning time (FLT_MAX: never reached).
#define TIMER_NO_WARNING 3.4028235e+38f
// The timer's color after StartTimer: opaque mid gray.
#define TIMER_COLOR_GRAY 0xFF808080
// The timer font's clock icon, drawn as the first character of the timer's text.
#define TIMER_GLYPH_CLOCK 'T'
// The timer's sounds (StepTimer): the tick of each odd and even second, the two ticks per second
// of the last ten seconds of a countdown (at tenths 9 and 4), and the sound at the limit.
#define TIMER_SOUND_END 1
#define TIMER_SOUND_TICK_ODD 0x72
#define TIMER_SOUND_TICK_EVEN 0x73
#define TIMER_SOUND_COUNTDOWN_TICK 0x7E
#define TIMER_SOUND_COUNTDOWN_TOCK 0x7F

struct TimerElement;
// What a timer's callback (TimerElementFn) is called for: the argument StepTimer passes.
enum TimerEvent {
    TIMER_EVENT_WARNED = 0,     // the time passed warnAt (onWarn)
    TIMER_EVENT_EXPIRED = 1,    // the time reached the limit (onEnd)
};
typedef void (*TimerElementFn)(TimerElement* self, s32 event);

// The timer (g_timerElementMethods): counts up or down and shows minutes and seconds.
struct TimerElement : ScreenElement {
    s32 state;                  // a TimerState (SetTimerState)
    f32 stateSince;             // the clock when the state began
    f32 time;                   // seconds on the timer
    f32 rate;                   // seconds per second, negative to count down
    s32 lastSecond;             // the whole second StepTimer last saw (a tick plays when it changes), -1 at the start
    s32 lastTenth;              // the tenth of that second last seen (the countdown's two ticks a second), -1 at the start
    f32 warnAt;                 // the time to warn at, FLT_MAX for none
    Rgba warnColor;             // the color shown once warned
    TimerElementFn onWarn;      // called once (with TIMER_EVENT_WARNED) when the time passes warnAt
    s32 warned;                 // 1 once warnAt is passed: the time is drawn in warnColor
    f32 limit;                  // the time it stops at
    TimerElementFn onEnd;       // called (with TIMER_EVENT_EXPIRED) when the time reaches the limit
    s32 hideWhenStopped;        // set by InitTimerElement and StopTimer, 0 by StartTimer
};

// The bosses' health gauge (g_gaugeBarElementMethods, g_gaugeBarElement): a vertical bar at the left
// edge, the icon 'z' above it and a glyph for the segments left below the icon, that each boss
// (raleigh_boss.cpp, muggshot_boss.cpp, mz_ruby_boss.cpp, panda_king_boss.cpp, clockwerk_boss.cpp)
// shows and takes a cell off with DecrementGaugeCount. InitGauge picks the segments by episode:
// 4 x 1 (episode 1), 3 x 1 and 4 x 1 starting full (2 and 3), 5 x 10 (4), 4 x 5 (5).
struct GaugeBar : ScreenElement {
    s32 segmentCount;       // segments of the whole bar; copied into segmentsLeft when a count starts (InitGauge, SetClockwerkBossMode)
    s32 cellsPerSegment;    // copied into cellsLeft then
    s32 cellCount;          // the cells of the whole bar
    union {
        u8 letter;          // segmentsLeft's low byte: DrawGauge draws the glyph 'r' + letter
        s32 segmentsLeft;   // counted down by DecrementGaugeCount
    };
    s32 cellsLeft;          // the cells left of the current segment
    f32 fill;               // the filled part of the bar
    f32 fillTarget;         // the cells left over cellCount (DecrementGaugeCount); `fill` eases toward it
    f32 changedAt;          // the clock when the value last changed, 0 for never
    f32 barX;               // the bar's place inside the element
    f32 barY;
    f32 barW;
    f32 barH;
    f32 letterX;            // the segment glyph's center inside the element
    f32 letterY;
};

// g_buttonHintElementMethods: the base without any field of its own.
struct ButtonHintElement : ScreenElement {
};

// A caption that can be told a new text while it is on screen (g_pointerTextCaptionMethods): the new one waits
// in `pendingText` until the element has slid out.
struct PointerTextCaption : ScreenElement {
    s32 pending;                // a new text waits
    const ElementChar* pendingText;
};

// The same with the text copied (g_copiedTextCaptionMethods).
struct CopiedTextCaption : ScreenElement {
    s32 pending;
#ifdef VERSION_EU
    u16 pendingText[SCREEN_ELEMENT_TEXT_CAPACITY]; // PAL 0x574: 16-bit, as the base's text (announce at 0x974: UpdateLevelExit's PAL definition)
#else
    char pendingText[SCREEN_ELEMENT_TEXT_CAPACITY];
#endif
    s32 announce;               // 1 while the announcement is shown in the middle
};

// g_replayPromptElementMethods: the prompt that a played step sequence may be replayed (its text
// "B" and a pulsing "L" glyph, DrawReplayPromptElement); L1 replays the owner (ControlPlayer). The
// manual's bottom-left icon of a repeatable Bentley report [inference: the glyphs' look].
struct ReplayPromptElement : ScreenElement {
    StepSequence* owner;        // the sequence in SEQUENCE_STATE_REPLAY_OFFERED it offers, 0 for none: the prompt shows while
                                //        there is one (UpdateReplayPromptElement; SetStepSequenceState sets it, its label is
                                //        g_replayPromptElement.owner)
};

// g_titleElementMethods (g_titleElement): the title screen's logo, or the game's name as text
// without it.
struct TitleElement : ScreenElement {
    AnimRecord* icon;           // the logo's record (FindAnimRecord), or 0
};

// g_promptElementMethods (g_promptElement): the title screen's prompt under the logo ("Press START
// button for New Game" or "... to Resume Game", "Press SELECT button for Menu"; "No Controller").
struct PromptElement : ScreenElement {
    s32 controllerConnected;                  // g_padConnectionMode == 3 (the pad record's connection mode); RebuildPromptText picks the no-controller text without it
    s32 offersResume;                         // the newest save slot has time played (g_memoryCardNewestSlot); RebuildPromptText then offers Resume Game rather than New Game
#ifndef VERSION_EU
    s32 pending;                              // a rebuild waits for the slide out (SetElementModeRebuildingText reads and clears it; no code sets it)
                                              // (PAL has no such word: its g_promptElement is 0x578 bytes)
#endif
};

// g_letterboxElementMethods (the cutscene bars) and g_letterGlyphElementMethods (the two glyphs of
// the Mz. Ruby beat game, g_mzRubyCallGlyphElement and g_mzRubyResponseGlyphElement) have no field
// of their own.
struct LetterboxElement : ScreenElement {
};

struct BeatGlyphElement : ScreenElement {
};

// The saving icon (g_savingIconElementMethods, g_savingIconElement): shown at the bottom while a
// save runs as a background job (StartMemoryCardSave, the autosave notice's choice), its glyph
// cycling through 'a' and 'b' of the icons' font with the completion percent after it
// (DrawSavingIconElement). The autosave notice's text names it: "When the following icon appears,
// your progress is being saved" over the same glyph.
struct SavingIconElement : ScreenElement {
    s32 withLetterbox;          // 1 while it rides down with the letterbox's bar: its first 2 s while the letterbox is shown
                                //        (DrawSavingIconElement); cleared by StartMemoryCardSave and when hidden; hiding the
                                //        letterbox hides it while set (SetElementModeFollowingFade)
};

// The points of a portrait arc's half circle (PortraitArc::pts): PAL's arc has more.
#ifdef VERSION_EU
#define ARC_POINT_COUNT 69
#else
#define ARC_POINT_COUNT 57
#endif

// One of the ARC_POINT_COUNT points down a portrait arc's half circle (1 / ARC_POINT_COUNT apart
// in y, on the unit circle): its place, the next point's place, its color and its flicker.
struct PortraitArcPoint {
    f32 x;                      // the point (InitArcPoints: sign * sqrt(1 - y * y))
    f32 nextX;                  // the next point's x (the last one's is 0, the circle's bottom)
    f32 y;                      // i / 57 * 2 - 1
    f32 nextY;                  // the next point's y (the last one's is 1)
    Rgba colorA;                // 0x30808080 or 0x30000000, by the parity of i (InitArcPoints; no reader)
    Rgba colorB;                // the same color, the one its strip quad is drawn in, blended toward g_arcGrayColor by `level` (WriteArcPointVertices)
    f32 level;                  // brightness 0 to 1, eased toward `target` (UpdateArc); it also sets the number of sparkle dots (2 to 5)
    f32 target;                 // a faint random level, 0 to 0.05
    f32 rateA;                  // the RampProfile `level` eases with (three random speeds)
    f32 rateB;
    f32 rateC;
};

typedef char check_PortraitArcPoint[sizeof(PortraitArcPoint) == 0x2C ? 1 : -1];   // InitArcPoints steps 0x2C bytes

// PortraitArc::fade says whose line is spoken: StartSequenceStep marks the arc of the line's
// speaker ARC_FADE_SPEAKING and the other ARC_FADE_DIMMED.
enum ArcFade { ARC_FADE_DIMMED = 0, ARC_FADE_SPEAKING = 1 };
// PortraitArc::phase (SetArcPhase, UpdateArc).
enum ArcPhase { ARC_PHASE_GROWING = 0, ARC_PHASE_FULL = 1, ARC_PHASE_SHRINKING = 2, ARC_PHASE_GONE = 3 };

// A speaker's portrait window (g_arcElementMethods, two objects: g_leftArcElement and
// g_rightArcElement, mirror images): the step sequence's caption speakers (StepSequence::leftSpeaker,
// rightSpeaker) are given to it by StartSequenceStep (SetArcTarget), and a step waits for
// its arc to be full (STEP_WAIT_LEFT_PORTRAIT). It draws a 160 by 125.4 box with a straight side
// (the left one on the left arc, edgeOffsetX) and a half circle of 57 flickering points opposite it
// (DrawArc), the window a D shape between them; QueueArcDraw draws the speaker's own model through
// that window (DrawArcOutlinePacket's depth mask), turned toward the camera and lit by the arc's
// light. It grows and shrinks (`phase`, `size`) as the speaker changes. In a cutscene caption
// (BINOCUCOM_STATE_CUTSCENE_CAPTION) the box is 640 by 360 [inference: the picture between the
// letterbox bars, 492.8 less twice 66.4] and draws nothing (IsArcDrawAllowed, QueueArcDraw queues
// no mask); the model is placed in its partner's (`special`) frame, unmasked.
struct PortraitArc : ScreenElement {
    s32 fade;                   // an ArcFade: 1 while its speaker is the one talking, 0 otherwise (SetArcFade; WriteArcTickVertices, QueueArcDraw, the close-up camera)
    f32 fadeSince;              // the clock when `fade` was set
    s32 phase;                  // an ArcPhase (SetArcPhase, UpdateArc)
    f32 phaseSince;             // the clock when `phase` was set (SetArcPhase); never read
    CaptionSpeaker* target;     // the speaker it is to show (SetArcTarget sets it; 0 for none)
    CaptionSpeaker* current;    // the speaker it shows now, taken from `target` once the arc is gone, or at once in a cutscene caption (ApplyArcTarget)
    PlacedObject* special;      // the speaker's partner, whose frame places the model in a cutscene caption; its flag 0x100000000 set (SetArcSpecialObject)
    Light* light;               // the light CreateArcLight creates, the one light of the model's parts (DrawModelPart's lights[0], ModelPart::portraitArc)
    PortraitArcPoint pts[ARC_POINT_COUNT]; // the half circle's points; in PAL the fields after them
                                // start at 0x116C and the object is 0x1198 bytes
    f32 centerOffsetX;          // the half circle's center from the box's left: w - 62.7 on the left arc, 62.7 on the right
    f32 edgeOffsetX;            // the straight edge from the box's left: 0 on the left arc, w on the right
    f32 tickLength;             // 3.3, how far each tick reaches out past the radius (WriteArcTickVertices)
    f32 tickLength2;            // set with tickLength (InitArcPoints); no reader
    f32 pulse;                  // 0 to 1, the point a pulse running up the arc brightens (from its bottom point to its top), eased toward `pulseTarget` (UpdateArc)
    f32 pulseTarget;            // never written, so 0: the pulse eases from 1 down to 0, then starts again at 1
    f32 pulseA;                 // the RampProfile of the easing (three random speeds)
    f32 pulseB;
    f32 pulseC;
    f32 size;                   // 0 to 1, how much of the half circle is drawn (GetArcVisibleRange)
};

// A marker the Binocucom keeps for an object UpdateBinocucomMarkersOfKind found in view: the object
// and the effect (kind 0x12) drawn at it.
struct BinocucomMarker {
    Collider* target;           // the clue bottle (ClueBottle : Collectible : Collider) or the PlayerFlaggedCollider
                                //       breakable (PlayerFlaggedCollider : MaskedCollider : Collider) the marker
                                //       shows (UpdateBinocucomMarkersOfKind)
    Effect* effect;             // its Effect
};

// What the Binocucom screen shows (BinocucomScreen::state). States 1 and 2 are the Binocucom's
// view itself; 3 and 4 use only its text box, for conversations held without it; 5 only its
// reticle.
enum BinocucomState {
    BINOCUCOM_STATE_OFF = 0,                // not shown (SetupBinocucomScreen, EndBinocucomScreen without a sequence, a sequence's end)
    BINOCUCOM_STATE_LOOK = 1,               // Sly looks through the Binocucom (StartBinocucomScreen without a sequence: the player's Binocucom state pushes it): the whole view, the stick labels, the vault rewards' markers and labels; the aim follows the sticks
    BINOCUCOM_STATE_CONVERSATION = 2,       // a step sequence of mode 0 plays in the whole view (a briefing seen through the Binocucom, which the player's Binocucom state opens); the portrait windows turn with the sticks (QueueArcDraw)
    BINOCUCOM_STATE_FRAMED_CAPTION = 3,     // a sequence of mode 1 (shown at once, ReceivePlayerNode): no view, the text box in its frame, the portraits beside it
    BINOCUCOM_STATE_CUTSCENE_CAPTION = 4,   // a sequence of mode 2, which takes the camera (SetStepSequenceState): no view, two wider lines lower down at 0.8 scale, the portraits at their speakers' points in the world
    BINOCUCOM_STATE_TURRET_SIGHT = 5,       // HandleTurretActivation, while a turret is the active switched collider: the reticle alone, held 50 below the center, its colors by what it aims at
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
    RETICLE_PALETTE_RED = 2,        // the player or an agent of Murray
};

// The line breaks the Binocucom's text keeps (US, BinocucomScreen::lineBreaks), and the markers it
// holds (BinocucomScreen::markers).
#define BINOCUCOM_LINE_BREAK_CAPACITY 16
#define BINOCUCOM_MARKER_CAPACITY 31

// The Binocucom's screen element (g_binocucomScreenMethods, g_binocucomScreen), pushed on
// g_elementStack when Sly raises the Binocucom (SetPlayerState, PLAYER_SUBSTATE_BINOCUCOM_LOOK)
// and when a step sequence shows its text (ShowStepSequenceText, ReceivePlayerNode). Its
// `state` (BinocucomState) says what it draws. The view (states 1 and 2): the screen darkened
// above and below the two fused eyepieces (the bands SetupBinocucomScreen builds along the top and
// bottom notched edges), the colored rim along those edges, the reticle, the compass, the zoom
// gauge and, while Sly looks, the stick labels, the arrows toward off-screen clue bottles and
// breakables and the Binocucom labels (the episode's blueprints and the Computer Hacking
// reward). Every state but 0 types the sequence's message text out in the text box at the bottom;
// g_leftArcElement and g_rightArcElement are the speakers' portrait windows beside it.
struct BinocucomScreen : ScreenElement {
    s32 state;                  // a BinocucomState (SetBinocucomState), -1 before SetupBinocucomScreen
    f32 stateSince;             // the clock when `state` was set; never read
    f32 textSince;              // the clock when the text was set (SetBinocucomText; the typing starts here)
#ifndef VERSION_EU
    // PAL keeps the line breaks in the base's line record: its charsPerSecond follows textSince
    // directly, at 0x57C
    s32 lineCount;              // line breaks found in the text
    s32 lineBreaks[BINOCUCOM_LINE_BREAK_CAPACITY]; // the character index of each
    u8 reserved[64];
#endif
    f32 charsPerSecond;     // the typing speed: 15.0 (InitBinocucomScreen), or the message's length over its time (StartSequenceStep)
    Rgba textColor;         // the text's color: 0x80FFFFFF (InitBinocucomScreen), the speaker's (StartSequenceStep)
#ifdef VERSION_EU
    u8 buttonGlyph;         // PAL 0x584: read unsigned
#else
    char buttonGlyph;       // the glyph of the button a step waits for, drawn pulsing beside the text (0 none)
#endif
    PlacedObject* subject;      // the object a line names as its subject (SetBinocucomSubject), which the target camera
                                //        looks at (its label g_binocucomScreen.subject, UpdateTargetCameraController)
    f32 targetZoom;             // 0 to 1, the zoom a step waits for the camera to reach (SetBinocucomTargetZoomPercent;
                                //        its label g_binocucomScreen.targetZoom, which the look-at camera eases toward)
    f32 aimX;                   // the reticle's offset from the screen's center, eased toward the sticks (HandleBinocucomPad)
    f32 aimY;
    f32 colorPhase;             // the angle the rim's and reticle's color wave has turned, faster with the right stick (DrawBinocucomReticle)
    Font* compassFont;          // a copy of the font at 0.7 by 0.8, for the compass (SetupBinocucomScreen)
    f32 compassScroll;          // 0 to 1, how far the compass's ticks have scrolled with the aim (HandleBinocucomPad)
    s32 lensMaskQwc;            // the quadword count of the GS packet of the darkened bands (SetupBinocucomScreen)
    u8* lensMaskPacket;         // where the packet's copy in front memory starts (DetachPacketBufferCopy,
                                //        SetupBinocucomScreen); DrawBinocucomScreen sends it
    s32 reticlePalette;         // its ReticlePalette, the reticle's color pair (AimTurret, by what the sight aims at); while it is RETICLE_PALETTE_YELLOW the target camera does not zoom out (its label g_binocucomScreen.reticlePalette, UpdateTargetCameraController)
    StepSequence* sequence;     // the StepSequence (or interact target) whose text it shows, 0 when Sly only looks
                                //        (its label g_binocucomScreen.sequence)
    s32 markersOn;              // 1 while the blueprints' markers are kept (UpdateBinocucomMarkers), 0 once ReleaseBinocucomMarkers ended them
    s32 savedMarkersOn;         // markersOn when the screen was last closed (SetBinocucomScreenOpen)
    s32 arrowWanted[BINOCUCOM_ARROW_COUNT]; // 1 for each side (left, right, up, down) a wanted object lies off screen (UpdateBinocucomMarkersOfKind)
    f32 arrowGlow[BINOCUCOM_ARROW_COUNT]; // each side's arrow brightness, ramped toward arrowWanted (DrawBinocucomRewardOverlays)
    f32 lastMarkerTime;         // the clock when the last marker started (0 once they end)
    s32 markerCount;            // the markers below
    BinocucomMarker markers[BINOCUCOM_MARKER_CAPACITY]; // `markerCount` of them, each object and its effect (UpdateBinocucomMarkersOfKind)
#ifdef VERSION_EU
    u8 tail[12];     // PAL 0x6DC: unused to the object's end
#else
    u8 tail[8];     // unused to the object's end
#endif
};

#ifdef VERSION_EU
typedef char check_BinocucomScreen[sizeof(BinocucomScreen) == 0x6E8 ? 1 : -1];
#else
typedef char check_BinocucomScreen[sizeof(BinocucomScreen) == 0x458 ? 1 : -1];
#endif

// The pause menu (g_pauseMenuElementMethods, g_pauseMenuElement): a box of pages (PauseMenuPage,
// pause_menu_page.h). Three layers each ask for a page, the highest one asking shows its page
// (SetPauseMenuLayerPage); it grows from its center as it slides in and out.
struct PauseMenu : ScreenElement {
    s32 page;                   // the screen on view, -1 for none (InitPauseMenu starts it at -1)
    s32 cursor;                 // the highlighted row of that screen
    s32 want[PAUSE_MENU_LAYER_COUNT]; // the page each layer (PauseMenuLayer, pause_menu_page.h) asks for, -1 for none
    s32 queued;                 // 1 while a screen waits for the slide out to finish
    s32 queuedPage;             // that screen
    s32 savePage;               // the page whose choice started a save (PAUSE_MENU_PAGE_CONFIRM_QUIT, which leaves
                                // the game once saved, or PAUSE_MENU_PAGE_SAVE_GAME); PAUSE_MENU_PAGE_NONE for the autosave
                                // (StartMemoryCardSave). The autosave notice saves for it (ActivatePauseMenuSelection)
    s32 walker;                 // the state walker a script passed with the page (ShowPauseMenuPageWith): the race's
                                //        "Try again?" sends it to its answer's key and clears it (ActivatePauseMenuSelection)
    f32 fade;                   // 0 to 1, the alpha of the menu and of the counter captions over it (DrawCounterCaption);
                                //        on the main page it eases toward 1 - the right stick's push (DrawPauseMenu)
    s32 sound;                  // the sound handle HasStreamVoice gave, 0 for none
};

// The map screen's list (g_mapScreenListMethods, g_mapScreenList): it holds the objects of kind 0x67 by slot,
// the episode index (EPISODE_COUNT, game_progress.h).
struct WarpPageList : ScreenElement {
    WarpPage* current;          // the object it shows
    WarpPage* nodes[EPISODE_COUNT]; // the warp pages, by their slot (StartWarpPage enters them)
    f32 scale;                  // eased toward `scaleTarget` (HandleWarpMenuInput), set to 1 on open
                                //        (SetWarpMenuOpen); nothing reads it, DrawWarpMenu included
    f32 scaleTarget;            // 1, or g_warpMenuUnavailableScale over an entry that cannot be warped to
};

// g_hideoutCaptionMethods (g_hideoutCaptionText): the hideout's caption, which runs its episode choice from the pad.
struct HideoutCaption : ScreenElement {
    Hideout* hideout;           // the hideout whose choice it runs; StartHideout stores itself here
                                // through the label g_hideoutCaptionText.hideout
    s32 voicePlaying;           // HasStreamVoice() after a voice line opens (SetHideoutChoice, through the
                                // label g_hideoutCaptionText.voicePlaying), 0 once it ends or the caption closes
    f32 lastLineTime;           // the clock when the last episode line opened; -g_hideoutChoiceSoundGap at
                                // the start, so the first test passes
};

// Bentley's movie selector in the hideout (g_movieSelector, table g_movieSelectorMethods): a 4x4
// grid of the sixteen movies (movie.h).
struct MovieSelector : ScreenElement {
    s32 cursor;                 // the movie under the cursor; opening puts it on the last unlocked one
};

// The states of g_sprintCaption (SprintCaption::state), the Master Thief Sprint's caption.
enum SprintCaptionState {
    SPRINT_CAPTION_STATE_OFF = 0,
    SPRINT_CAPTION_STATE_AVAILABLE = 1,     // at the level's start when its entry passes IsSprintUnlocked: the sprint can be started [inference]
    SPRINT_CAPTION_STATE_RUNNING = 2,       // the sprint's hourglass was collected (SetSprintHourglassState): the timer counts down
    SPRINT_CAPTION_STATE_FINISHED = 3,      // the timer stopped or a finishing exit was reached (StartLevelExitFinish): the result page opens
    SPRINT_CAPTION_STATE_LEFT_LEVEL = 4,    // the level was left another way while the state was 2 or more (StartLevelExitFinish)
};

// g_sprintCaptionMethods (g_sprintCaption): the caption above the timer: the bonus commentary's
// prompt and credits as a level starts, and during the Master Thief Sprint its start message or
// the best time (commentary_best_time.cpp).
struct SprintCaption : ScreenElement {
    s32 state;                  // a SprintCaptionState (SetSprintCaptionState)
    f32 stateSince;             // the clock when `state` was set; never read
    s32 active;                 // state != 0
    s32 commentaryPrompt;       // 1 while "Press L for Bonus Commentary" is up: L1 then starts the commentary (UpdateSprintCaption)
    SprintHourglass* hourglass; // the sprint's hourglass pickup once it starts (StartSprintHourglass); cleared by InitSprintCaption; never read
};

// g_spinningSpriteElementMethods (g_spinningSpriteElement).
struct AimReticle : ScreenElement {
    f32 rate[4];                // the aim's x and y speeds, eased to the stick (SteerTurretVanReticle);
                                //       cleared as one quadword with the two unused words after them (SetJetpackMode)
    f32 aim[4];                 // the aim, x and y in -1..1, and the zoom (SteerTurretVanReticle); the sprite's place as a fraction of the screen (DrawSpinningSpriteElement)
    AimSpot* target;            // the AimSpot object the aim chose last (SteerTurretVanReticle)
    AnimRecord* icon;           // FindAnimRecord(0x36A) (StartTurretVan)
    f32 alphaScale;             // 0.0 at the start, stored through F32P (StartJetpack, StartTurretVan)
};

// The number of items a column owns (ItemColumn::items).
#define ITEM_COLUMN_ITEM_COUNT 4

// g_itemColumnMethods (g_itemColumn): the item column, up to four lines of text
// an animation posts and stacks downward (ANIM_EVENT_RESIZE_CAPTIONS, ANIM_EVENT_POST_CAPTION;
// item_column.cpp), each its own base element sliding in and out on the animation's clock.
struct ItemColumn : ScreenElement {
    s32 count;                  // how many of `items` are in use (ResizeItemColumn)
    ButtonHintElement items[ITEM_COLUMN_ITEM_COUNT]; // 0x260 bytes each (InitItemColumn)
};

#ifdef VERSION_EU
// PAL's base is 0x570 bytes: every PAL element object is
// 0x310 bytes longer than US's (PAL's labels), and g_itemColumn's sub-elements with it.
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x570 ? 1 : -1];
typedef char check_ButtonHintElement[sizeof(ButtonHintElement) == 0x570 ? 1 : -1];
#else
// The base is the stride of g_itemColumnMethods's four sub-elements (InitItemColumn steps 0x260 bytes).
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x260 ? 1 : -1];
typedef char check_ButtonHintElement[sizeof(ButtonHintElement) == 0x260 ? 1 : -1];
#endif

#endif
