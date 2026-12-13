// SPDX-License-Identifier: CC0-1.0
// The screen elements: every piece of the game's on-screen interface (the HUD's counters, the
// timer, the boss gauge, captions and prompts, the title screen's logo and prompt, the pause menu,
// the map list, the hideout's choice and movie selector, the Binocucom, the letterbox, the saving
// icon): 37 objects in .data (g_livesCaption ... g_completionPercentCaption, listed by
// g_screenElements in ScreenElementIndex order), each with a 20-slot table of functions
// (ScreenElementMethods; g_livesCaptionMethods ... g_sprintCaptionMethods). Written for this
// project from what the game's code does.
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
#ifdef VERSION_EU
#include "pal_text_lines.h"
#endif
struct World;           // world.h

struct AimSpot;         // transform_object.h
struct AnimRecord;      // cursor_animator.h
struct ConeVolume;      // cone_volume.h
struct Hideout; // hideout.h
struct Effect;          // effect.h
struct Collider;        // collider.h
struct IdLinkedObject;  // id_linked_object.h
struct PlacedObject;    // placed_object.h
struct BaseObject;
struct SprintHourglass; // pickup.h

struct Font;        // the font (include/font.h): a game object with a GCC vtable at +0x4C
struct FrameStyle;  // a text frame's style (include/font_frame.h)
struct WarpPage;    // a warp page, class 0x67 (include/warp_page.h)
struct PadRecord;   // the pad's state (include/pad_record.h)

// A four-byte word that may sit at any address: copying one is a pair of unaligned loads.
struct __attribute__((packed)) S32P { s32 v; };
// A float that may sit at any address: storing one is a pair of unaligned stores (swl, swr).
struct __attribute__((packed)) F32P { f32 v; };
// A color as four bytes (red, green, blue, alpha), copied as a whole.
struct RgbaBytes { u8 c[4]; };

// The elements' indices in g_screenElements (ScreenElement::index, ElementPlace::anchor).
enum ScreenElementIndex {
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
    SCREEN_ELEMENT_NONE = -1        // ElementPlace::anchor: placed against the screen alone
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
    f32 dx;         // 0x00: distance from the free area's edge: > 0 from the left, < 0 from the right; 0 puts the
                    //       element at (right - left - w) / 2, the center of the screen when nothing narrows it
    f32 dy;         // 0x04: the same from the top (> 0) or the bottom (< 0)
    s32 from;       // 0x08: the side the element slides in from (ScreenEdge)
    s32 anchor;     // 0x0C: the index of the element it is placed against, SCREEN_ELEMENT_NONE for the screen
    s32 relation;   // 0x10: which side of that element (ElementRelation)
};

typedef char check_ElementPlace[sizeof(ElementPlace) == 20 ? 1 : -1];   // InitScreenElement steps 20 bytes

// g_elementPlaces: the 37 elements' places and a word after them.
struct ElementPlaceTable {
    ElementPlace e[SCREEN_ELEMENT_COUNT];
    s32 end;
};

struct ScreenElement;
struct StepSequence;    // include/step_sequence.h

// A screen element's method table: 20 slots. Those the base fills are the generic ones; the
// derived tables replace init, setUp, updateSlide, setText, draw, show, hide, setMode and so on
// with their own.
struct ScreenElementMethods {
    void (*init)(ScreenElement* self, s32 index);                  // 0x00: InitScreenElement
    void (*setUp)(ScreenElement* self);                            // 0x04: SetupScreenElementText in the base
    void (*updateSlide)(ScreenElement* self);                      // 0x08: UpdateScreenElementSlide
    void (*setTopOfStack)(ScreenElement* self, s32 top);           // 0x0C: told it is (1) or is no longer (0) the top of a stack (PushStackElement)
    void (*handlePad)(ScreenElement* self, PadRecord* pad);        // 0x10: the pad, while the top of the stack (UpdateElementStack)
    void (*reset)(ScreenElement* self);                            // 0x14: setMode(self, 0) (ResetScreenElement)
    void (*pushed)(ScreenElement* self);                           // 0x18: it was pushed on an element stack (PushStackElement)
    void (*popped)(ScreenElement* self);                           // 0x1C: it was popped off it (PopStackElement)
    void (*setText)(ScreenElement* self, const char* text);        // 0x20: SetScreenElementText
    void (*draw)(ScreenElement* self);                             // 0x24: DrawScreenElementText
    void (*queueDraw)(ScreenElement* self);                        // 0x28: queue its draw while shown (QueueEachScreenElementDraw)
    f32 (*slideInTime)(ScreenElement* self);                       // 0x2C: seconds to slide in
    f32 (*holdTime)(ScreenElement* self);                          // 0x30: seconds to stay, 0 for always
    f32 (*slideOutTime)(ScreenElement* self);                      // 0x34: seconds to slide out
    void (*show)(ScreenElement* self);                             // 0x38: ShowScreenElement
    void (*hide)(ScreenElement* self);                             // 0x3C: HideScreenElement
    void (*setMode)(ScreenElement* self, s32 mode);                // 0x40: SetScreenElementMode
    void (*setClock)(ScreenElement* self, f32* clock);             // 0x44: use another clock (SetScreenElementClock)
    s32 (*isOnScreenWith)(ScreenElement* self, ScreenElement* other); // 0x48: both on screen together (AreScreenElementsTogether)
    void (*m19)(ScreenElement* self);                              // 0x4C: unused, 0 in every table
};

// The base screen element's table (class_descriptors.cpp defines it): g_buttonHintElement's, and
// item_column.cpp's sub-elements'.
extern const ScreenElementMethods g_buttonHintElementMethods;

// The types of the table's slots, to define a table with.
typedef void (*ElementFn)(ScreenElement* self);
typedef void (*ElementIntFn)(ScreenElement* self, s32 value);
typedef void (*ElementPadFn)(ScreenElement* self, PadRecord* pad);
typedef void (*ElementTextFn)(ScreenElement* self, const char* text);
typedef f32 (*ElementTimeFn)(ScreenElement* self);
typedef void (*ElementClockFn)(ScreenElement* self, f32* clock);
typedef s32 (*ElementPairFn)(ScreenElement* self, ScreenElement* other);

// The base element, 0x260 bytes (the four items of g_itemColumn are this big).
struct ScreenElement {
    const ScreenElementMethods* vt;         // 0x00
    Font* font;                             // 0x04: the font object (GetFontById) the text is drawn with
#ifdef VERSION_EU
    // PAL: 16-bit characters, then the text's line breaks (PalTextLines, pal_text_lines.h), so
    // `color` is at 0x518 and every field after it 0x310 later than in US
    u16 wideText[0x200];                    // PAL 0x008: its first character is the visible flag
    PalTextLines lines;                     // PAL 0x408: the text's line breaks
#else
    char text[0x200];                       // 0x08: the text; its first byte is the element's visible flag
#endif
    union {
        u32 color;              // 0x208: 0xFF808080 is "no tint"; the alpha is the top byte
        S32P colorWord;         // 0x208
        RgbaBytes rgba;         // 0x208
    };
    f32 scale;                  // 0x20C: text size
    FrameStyle* frame;          // 0x210: the style of the frame drawn behind the text (its font first), or 0
    s32 index;                  // 0x214: position in g_screenElements
    ElementPlace* place;        // 0x218: its record of g_elementPlaces
    f32 x;                      // 0x21C: where it is now
    f32 y;                      // 0x220
    f32 shownX;                 // 0x224: where it rests when shown
    f32 shownY;                 // 0x228
    f32 hiddenX;                // 0x22C: where it is when hidden (off the screen)
    f32 hiddenY;                // 0x230
    f32 w;                      // 0x234: size
    f32 h;                      // 0x238
    f32 blend;                  // 0x23C: 0 hidden to 1 shown
    f32 inTime;                 // 0x240: seconds to slide in (slideInTime)
    f32 holdTime;               // 0x244: seconds to stay (holdTime), 0 for always
    f32 outTime;                // 0x248: seconds to slide out (slideOutTime)
    f32 offset;                 // 0x24C: how far into the slide it was when the mode began
    s32 mode;                   // 0x250: a ScreenElementMode
    f32 since;                  // 0x254: the clock when the mode began
    f32* clock;                 // 0x258: the clock it reads (g_gameClock.elapsed by default)
    s32 open;                   // 0x25C: 1 while the menu screen is open (the menus' show and hide set it; the other elements leave it 0)
};

// The sixteen counter captions (g_livesCaptionMethods ... g_completionPercentCaptionMethods, one table
// shape): a text that follows a counter, `index` telling which one (FormatCounterCaption), and counts
// to it.
struct CounterCaption : ScreenElement {
    s32 shown;                  // 0x260: the value on the display, -1 before the first update
    s32* target;                // 0x264: the counter it follows
    s32* limit;                 // 0x268: a second counter (the "of" in "3/5")
    f32 rate;                   // 0x26C: counts per second (6000.0 at the start)
    f32 fraction;               // 0x270: the part of a count not yet taken
    void (*onDone)(void* arg);  // 0x274: called once with doneArg when it reaches the counter; its installers disagree
                                //        (AwardLuckyCharm takes the World, AddLife nothing), so each is cast to this
    World* doneArg;             // 0x278
    s32 own;                    // 0x27C: g_completionPercentCaption only: a count of its own that `target` points at (UpdatePauseMenu)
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
typedef void (*TimerElementFn)(TimerElement* self, s32 arg);

// The timer (g_timerElementMethods): counts up or down and shows minutes and seconds.
struct TimerElement : ScreenElement {
    s32 state;                  // 0x260: a TimerState (SetTimerState)
    f32 stateSince;             // 0x264: the clock when the state began
    f32 time;                   // 0x268: seconds on the timer
    f32 rate;                   // 0x26C: seconds per second, negative to count down
    s32 lastSecond;             // 0x270: the whole second StepTimer last saw (a tick plays when it changes), -1 at the start
    s32 lastTenth;              // 0x274: the tenth of that second last seen (the countdown's two ticks a second), -1 at the start
    f32 warnAt;                 // 0x278: the time to warn at, FLT_MAX for none
    S32P warnColor;             // 0x27C: the color shown once warned
    TimerElementFn onWarn;      // 0x280: called once (with 0) when the time passes warnAt
    s32 warned;                 // 0x284: 1 once warnAt is passed: the time is drawn in warnColor
    f32 limit;                  // 0x288: the time it stops at
    TimerElementFn onEnd;       // 0x28C: called (with 1) when the time reaches the limit
    s32 hideWhenStopped;        // 0x290: set by InitTimerElement and StopTimer, 0 by StartTimer
};

void SetTimerState(TimerElement* self, s32 state);

// The bosses' health gauge (g_gaugeBarElementMethods, g_gaugeBarElement): a vertical bar at the left
// edge, the icon 'z' above it and a glyph for the segments left below the icon, that each boss
// (raleigh_boss.cpp, muggshot_boss.cpp, mz_ruby_boss.cpp, panda_king_boss.cpp, clockwerk_boss.cpp)
// shows and takes a cell off with DecrementGaugeCount. InitGauge picks the segments by episode:
// 4 x 1 (episode 1), 3 x 1 and 4 x 1 starting full (2 and 3), 5 x 10 (4), 4 x 5 (5).
struct GaugeBar : ScreenElement {
    s32 segmentCount;       // 0x260: segments of the whole bar; copied into segmentsLeft when a count starts (InitGauge, SetClockwerkBossMode)
    s32 cellsPerSegment;    // 0x264: copied into cellsLeft then
    s32 cellCount;          // 0x268: the cells of the whole bar
    union {
        u8 letter;          // 0x26C: segmentsLeft's low byte: DrawGauge draws the glyph 'r' + letter
        s32 segmentsLeft;   // 0x26C: counted down by DecrementGaugeCount
    };
    s32 cellsLeft;          // 0x270: the cells left of the current segment
    f32 fill;               // 0x274: the filled part of the bar
    f32 fillTarget;         // 0x278: the cells left over cellCount (DecrementGaugeCount); `fill` eases toward it
    f32 changedAt;          // 0x27C: the clock when the value last changed, 0 for never
    f32 barX;               // 0x280: the bar's place inside the element
    f32 barY;               // 0x284
    f32 barW;               // 0x288
    f32 barH;               // 0x28C
    f32 letterX;            // 0x290: the segment glyph's center inside the element
    f32 letterY;            // 0x294
};

// g_buttonHintElementMethods: the base without any field of its own.
struct ButtonHintElement : ScreenElement {
};

// A caption that can be told a new text while it is on screen (g_pointerTextCaptionMethods): the new one waits
// in `pendingText` until the element has slid out.
struct PointerTextCaption : ScreenElement {
    s32 pending;                // 0x260: a new text waits
#ifdef VERSION_EU
    u16* pendingText;           // PAL 0x574: a 16-bit text (SetScreenElementWideText takes it)
#else
    const char* pendingText;    // 0x264
#endif
};

// The same with the text copied (g_copiedTextCaptionMethods).
struct CopiedTextCaption : ScreenElement {
    s32 pending;                // 0x260
#ifdef VERSION_EU
    u16 pendingText[0x200];     // PAL 0x574: 16-bit, as the base's text (announce at 0x974: UpdateLevelExit's PAL definition)
#else
    char pendingText[0x200];    // 0x264
#endif
    s32 announce;               // 0x464: 1 while the announcement is shown in the middle
};

// g_replayPromptElementMethods: the prompt that a played step sequence may be replayed (its text
// "B" and a pulsing "L" glyph, DrawReplayPromptElement); L1 replays the owner (ControlPlayer). The
// manual's bottom-left icon of a repeatable Bentley report [inference: the glyphs' look].
struct ReplayPromptElement : ScreenElement {
    StepSequence* owner;        // 0x260: the sequence in SEQUENCE_STATE_REPLAY_OFFERED it offers, 0 for none: the prompt shows while
                                //        there is one (UpdateReplayPromptElement; SetStepSequenceState sets it, its label is
                                //        g_replayPromptElement.owner)
};

// g_titleElementMethods (g_titleElement): the title screen's logo, or the game's name as text
// without it.
struct TitleElement : ScreenElement {
    AnimRecord* icon;           // 0x260: the logo's record (FindAnimRecord), or 0
};

// g_promptElementMethods (g_promptElement): the title screen's prompt under the logo ("Press START
// button for New Game" or "... to Resume Game", "Press SELECT button for Menu"; "No Controller").
struct PromptElement : ScreenElement {
    s32 controllerConnected;                  // 0x260: g_padConnectionMode == 3 (the pad record's connection mode); RebuildPromptText picks the no-controller text without it
    s32 offersResume;                         // 0x264: the newest save slot has time played (g_memoryCardNewestSlot); RebuildPromptText then offers Resume Game rather than New Game
#ifndef VERSION_EU
    s32 pending;                              // 0x268: a rebuild waits for the slide out (SetElementModeRebuildingText reads and clears it; no code sets it)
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
    s32 withLetterbox;          // 0x260: 1 while it rides down with the letterbox's bar: its first 2 s while the letterbox is shown
                                //        (DrawSavingIconElement); cleared by StartMemoryCardSave and when hidden; hiding the
                                //        letterbox hides it while set (SetElementModeFollowingFade)
};

// One of the 57 points down a portrait arc's half circle (1 / 57 apart in y, on the unit circle):
// its place, the next point's place, its color and its flicker.
struct PortraitArcPoint {
    f32 x;                      // 0x00: the point (InitArcPoints: sign * sqrt(1 - y * y))
    f32 nextX;                  // 0x04: the next point's x (the last one's is 0, the circle's bottom)
    f32 y;                      // 0x08: i / 57 * 2 - 1
    f32 nextY;                  // 0x0C: the next point's y (the last one's is 1)
    u32 colorA;                 // 0x10: 0x30808080 or 0x30000000, by the parity of i (InitArcPoints; no reader)
    u32 colorB;                 // 0x14: the same color, the one its strip quad is drawn in, blended toward g_arcGrayColor by `level` (WriteArcPointVertices)
    f32 level;                  // 0x18: brightness 0 to 1, eased toward `target` (UpdateArc); it also sets the number of sparkle dots (2 to 5)
    f32 target;                 // 0x1C: a faint random level, 0 to 0.05
    f32 rateA;                  // 0x20: the RampProfile `level` eases with (three random speeds)
    f32 rateB;                  // 0x24
    f32 rateC;                  // 0x28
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
// cone volume. It grows and shrinks (`phase`, `size`) as the speaker changes. In a cutscene caption
// (BINOCUCOM_STATE_CUTSCENE_CAPTION) the box is 640 by 360 [inference: the picture between the
// letterbox bars, 492.8 less twice 66.4] and draws nothing (IsArcDrawAllowed, QueueArcDraw queues
// no mask); the model is placed in its partner's (`special`) frame, unmasked.
struct PortraitArc : ScreenElement {
    s32 fade;                   // 0x260: an ArcFade: 1 while its speaker is the one talking, 0 otherwise (SetArcFade; WriteArcTickVertices, QueueArcDraw, the close-up camera)
    f32 fadeSince;              // 0x264: the clock when `fade` was set
    s32 phase;                  // 0x268: an ArcPhase (SetArcPhase, UpdateArc)
    f32 phaseSince;             // 0x26C: the clock when `phase` was set (SetArcPhase); never read
    IdLinkedObject* target;     // 0x270: the speaker it is to show (SetArcTarget sets it; 0 for none)
    IdLinkedObject* current;    // 0x274: the speaker it shows now, taken from `target` once the arc is gone, or at once in a cutscene caption (ApplyArcTarget)
    PlacedObject* special;      // 0x278: the speaker's partner, whose frame places the model in a cutscene caption; its flag 0x100000000 set (SetArcSpecialObject)
    ConeVolume* light;          // 0x27C: the cone volume CreateArcLight creates, the one light of the model's parts (DrawModelPart's lights[0], ModelPart::portraitArc)
#ifdef VERSION_EU
    PortraitArcPoint pts[69];   // PAL 0x590: 69 points (ARC_POINT_COUNT), the fields after them at 0x116C; the
                                // object is 0x1198 bytes
#else
    PortraitArcPoint pts[57];   // 0x280: the half circle's points
#endif
    f32 centerOffsetX;          // 0xC4C: the half circle's center from the box's left: w - 62.7 on the left arc, 62.7 on the right
    f32 edgeOffsetX;            // 0xC50: the straight edge from the box's left: 0 on the left arc, w on the right
    f32 tickLength;             // 0xC54: 3.3, how far each tick reaches out past the radius (WriteArcTickVertices)
    f32 tickLength2;            // 0xC58: set with tickLength (InitArcPoints); no reader
    f32 pulse;                  // 0xC5C: 0 to 1, the point a pulse running up the arc brightens (from its bottom point to its top), eased toward `pulseTarget` (UpdateArc)
    f32 pulseTarget;            // 0xC60: never written, so 0: the pulse eases from 1 down to 0, then starts again at 1
    f32 pulseA;                 // 0xC64: the RampProfile of the easing (three random speeds)
    f32 pulseB;                 // 0xC68
    f32 pulseC;                 // 0xC6C
    f32 size;                   // 0xC70: 0 to 1, how much of the half circle is drawn (GetArcVisibleRange)
};

// A marker the Binocucom keeps for an object UpdateBinocucomMarkersOfKind found in view: the object
// and the effect (kind 0x12) drawn at it.
struct BinocucomMarker {
    Collider* target;           // 0x00: the clue bottle (ClueBottle : ObjectSet : Collider) or the class 0x21
                                //       breakable (PlayerFlaggedCollider : MaskedCollider : Collider) the marker
                                //       shows (UpdateBinocucomMarkersOfKind)
    Effect* effect;             // 0x04: its Effect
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
    BINOCUCOM_STATE_TURRET_SIGHT = 5,       // HandleTurretActivation, while a turret (class 0x16) is the active switched collider: the reticle alone, held 50 below the center, its colors by what it aims at
};

// BinocucomScreen::reticlePalette: the reticle's colors by what the turret's sight aims at
// (AimTurret); DrawBinocucomReticle picks the color pair, and the target camera does not zoom out
// on yellow (UpdateTargetCameraController).
enum ReticlePalette {
    RETICLE_PALETTE_BLUE = 0,       // nothing of note (gray and white on the turret sight)
    RETICLE_PALETTE_YELLOW = 1,     // a guard or one of the linked objects
    RETICLE_PALETTE_RED = 2,        // the player or an agent of class 0x0E
};

// The Binocucom's screen element (g_binocucomScreenMethods, g_binocucomScreen), pushed on
// g_elementStack when Sly raises the Binocucom (SetPlayerState, PLAYER_SUBSTATE_BINOCUCOM_LOOK)
// and when a step sequence shows its text (ShowStepSequenceText, ReceivePlayerNode). Its
// `state` (BinocucomState) says what it draws. The view (states 1 and 2): the screen darkened
// above and below the two fused eyepieces (the bands SetupBinocucomScreen builds along the top and
// bottom notched edges), the colored rim along those edges, the reticle, the compass, the zoom
// gauge and, while Sly looks, the stick labels, the arrows toward off-screen clue bottles and
// breakables and the text points' labels (the episode's blueprints and the Computer Hacking
// reward). Every state but 0 types the sequence's message text out in the text box at the bottom;
// g_leftArcElement and g_rightArcElement are the speakers' portrait windows beside it.
struct BinocucomScreen : ScreenElement {
    s32 state;                  // 0x260: a BinocucomState (SetBinocucomState), -1 before SetupBinocucomScreen
    f32 stateSince;             // 0x264: the clock when `state` was set; never read
    f32 textSince;              // 0x268: the clock when the text was set (SetBinocucomText; the typing starts here)
#ifndef VERSION_EU
    // PAL keeps the line breaks in the base's line record: its charsPerSecond follows textSince
    // directly, at 0x57C
    s32 lineCount;              // 0x26C: line breaks found in the text
    s32 lineBreaks[16];         // 0x270: the character index of each
    u8 pad2B0[0x2F0 - 0x2B0];
#endif
    f32 charsPerSecond;     // 0x2F0: the typing speed: 15.0 (InitBinocucomScreen), or the message's length over its time (StartSequenceStep)
    u32 textColor;          // 0x2F4: the text's color: 0x80FFFFFF (InitBinocucomScreen), the speaker's (StartSequenceStep)
#ifdef VERSION_EU
    u8 buttonGlyph;         // PAL 0x584: read unsigned
#else
    char buttonGlyph;       // 0x2F8: the glyph of the button a step waits for, drawn pulsing beside the text (0 none)
#endif
    u8 pad2F9[0x2FC - 0x2F9];
    BaseObject* subject;        // 0x2FC: the object a line names as its subject (SetBinocucomSubject), which the target camera
                                //        looks at (its label g_binocucomScreen.subject, UpdateTargetCameraController)
    f32 targetZoom;             // 0x300: 0 to 1, the zoom a step waits for the camera to reach (SetBinocucomTargetZoomPercent;
                                //        its label g_binocucomScreen.targetZoom, which the look-at camera eases toward)
    f32 aimX;                   // 0x304: the reticle's offset from the screen's center, eased toward the sticks (HandleBinocucomPad)
    f32 aimY;                   // 0x308
    f32 colorPhase;             // 0x30C: the angle the rim's and reticle's color wave has turned, faster with the right stick (DrawBinocucomReticle)
    Font* compassFont;          // 0x310: a copy of the font at 0.7 by 0.8, for the compass (SetupBinocucomScreen)
    f32 compassScroll;          // 0x314: 0 to 1, how far the compass's ticks have scrolled with the aim (HandleBinocucomPad)
    s32 lensMaskQwc;            // 0x318: the quadword count of the GS packet of the darkened bands (SetupBinocucomScreen)
    u8* lensMaskPacket;         // 0x31C: where the packet's copy in front memory starts (DetachPacketBufferCopy,
                                //        SetupBinocucomScreen); DrawBinocucomScreen sends it
    s32 reticlePalette;         // 0x320: its ReticlePalette, the reticle's color pair (AimTurret, by what the sight aims at); while it is RETICLE_PALETTE_YELLOW the target camera does not zoom out (its label g_binocucomScreen.reticlePalette, UpdateTargetCameraController)
    StepSequence* sequence;     // 0x324: the StepSequence (or interact target) whose text it shows, 0 when Sly only looks
                                //        (its label g_binocucomScreen.sequence)
    s32 markersOn;              // 0x328: 1 while the blueprints' markers are kept (UpdateBinocucomMarkers), 0 once ReleaseBinocucomMarkers ended them
    s32 savedMarkersOn;         // 0x32C: markersOn when the screen was last closed (SetBinocucomScreenOpen)
    s32 arrowWanted[4];         // 0x330: 1 for each side (left, right, up, down) a wanted object lies off screen (UpdateBinocucomMarkersOfKind)
    f32 arrowGlow[4];           // 0x340: each side's arrow brightness, ramped toward arrowWanted (DrawBinocucomRewardOverlays)
    f32 lastMarkerTime;         // 0x350: the clock when the last marker started (0 once they end)
    s32 markerCount;            // 0x354: the markers below
    BinocucomMarker markers[31]; // 0x358: `markerCount` of them, each object and its effect (UpdateBinocucomMarkersOfKind)
#ifdef VERSION_EU
    u8 pad6DC[0x6E8 - 0x6DC];   // PAL 0x6DC: padding to the object's end
#else
    u8 pad450[0x458 - 0x450];   // padding to the object's end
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
    s32 page;                   // 0x260: the screen on view, -1 for none (InitPauseMenu starts it at -1)
    s32 cursor;                 // 0x264: the highlighted row of that screen
    s32 want[3];                // 0x268: the page each layer (PauseMenuLayer, pause_menu_page.h) asks for, -1 for none
    s32 queued;                 // 0x274: 1 while a screen waits for the slide out to finish
    s32 queuedPage;             // 0x278: that screen
    s32 savePage;               // 0x27C: the page whose choice started a save (PAUSE_MENU_PAGE_CONFIRM_QUIT, which leaves
                                // the game once saved, or PAUSE_MENU_PAGE_SAVE_GAME); PAUSE_MENU_PAGE_NONE for the autosave
                                // (StartMemoryCardSave). The autosave notice saves for it (ActivatePauseMenuSelection)
    s32 walker;                 // 0x280: the state walker a script passed with the page (ShowPauseMenuPageWith): the race's
                                //        "Try again?" sends it to its answer's key and clears it (ActivatePauseMenuSelection)
    f32 fade;                   // 0x284: 0 to 1, the alpha of the menu and of the counter captions over it (DrawCounterCaption);
                                //        on the main page it eases toward 1 - the right stick's push (DrawPauseMenu)
    s32 sound;                  // 0x288: the sound handle HasStreamVoice gave, 0 for none
};

// The map screen's list (g_mapScreenListMethods, g_mapScreenList): it holds the objects of kind 0x67 by slot.
struct WarpPageList : ScreenElement {
    WarpPage* current;          // 0x260: the object it shows
    WarpPage* nodes[6];         // 0x264: the warp pages, by their slot (StartWarpPage enters them)
    f32 scale;                  // 0x27C: eased toward `scaleTarget` (HandleWarpMenuInput), set to 1 on open
                                //        (SetWarpMenuOpen); nothing reads it, DrawWarpMenu included
    f32 scaleTarget;            // 0x280: 1, or g_warpMenuUnavailableScale over an entry that cannot be warped to
};

// g_hideoutCaptionMethods (g_hideoutCaption): the hideout's caption, which runs its episode choice from the pad.
struct HideoutCaption : ScreenElement {
    Hideout* hideout;           // 0x260: the hideout whose choice it runs; StartHideout stores itself here
                                // through the label g_hideoutCaption.hideout
    s32 voicePlaying;           // 0x264: HasStreamVoice() after a voice line opens (SetHideoutChoice, through the
                                // label g_hideoutCaption.voicePlaying), 0 once it ends or the caption closes
    f32 lastLineTime;           // 0x268: the clock when the last episode line opened; -g_hideoutChoiceSoundGap at
                                // the start, so the first test passes
};

// Bentley's movie selector in the hideout (g_movieSelector, table g_movieSelectorMethods): a 4x4
// grid of the sixteen movies (movie.h).
struct MovieSelector : ScreenElement {
    s32 cursor;                 // 0x260: the movie under the cursor; opening puts it on the last unlocked one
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
    s32 state;                  // 0x260: a SprintCaptionState (SetSprintCaptionState)
    f32 stateSince;             // 0x264: the clock when `state` was set; never read
    s32 active;                 // 0x268: state != 0
    s32 commentaryPrompt;       // 0x26C: 1 while "Press L for Bonus Commentary" is up: L1 then starts the commentary (UpdateSprintCaption)
    SprintHourglass* hourglass; // 0x270: the sprint's hourglass pickup once it starts (StartSprintHourglass); cleared by InitSprintCaption; never read
};

// g_spinningSpriteElementMethods (g_spinningSpriteElement).
struct AimReticle : ScreenElement {
    f32 rateX;                  // 0x260: the aim's speeds, eased to the stick (SteerTurretVanReticle)
    f32 rateY;                  // 0x264
    u8 pad268[0x270 - 0x268];
    f32 aim[4];                 // 0x270: the aim, x and y in -1..1, and the zoom (SteerTurretVanReticle); the sprite's place as a fraction of the screen (DrawSpinningSpriteElement)
    AimSpot* target;            // 0x280: the class 0x75 object the aim chose last (SteerTurretVanReticle)
    AnimRecord* icon;           // 0x284: FindAnimRecord(0x36A) (StartTurretVan)
    f32 alphaScale;             // 0x288: 0.0 at the start, stored through F32P (StartJetpack, StartTurretVan)
};

// g_itemColumnMethods (g_itemColumn): the item column, up to four lines of text
// an animation posts and stacks downward (ANIM_EVENT_RESIZE_CAPTIONS, ANIM_EVENT_POST_CAPTION;
// item_column.cpp), each its own base element sliding in and out on the animation's clock.
struct ItemColumn : ScreenElement {
    s32 count;                  // 0x260: how many of `items` are in use (ResizeItemColumn)
    ButtonHintElement items[4]; // 0x264: 0x260 bytes each (InitItemColumn)
};

// The base's functions (src/game/screen_element_set.cpp and screen_element.cpp).
void InitScreenElement(ScreenElement* self, s32 index);
void SetupScreenElementText(ScreenElement* self);
void UpdateScreenElementSlide(ScreenElement* self);
void SetScreenElementText(ScreenElement* self, const char* text);
void SetScreenElementScale(ScreenElement* self, f32 scale);
void DrawScreenElementText(ScreenElement* self);
f32 GetScreenElementSlideInTime(ScreenElement* self);
f32 GetScreenElementHoldTime(ScreenElement* self);
f32 GetScreenElementSlideOutTime(ScreenElement* self);
void SetScreenElementSlideInTime(ScreenElement* self, f32 seconds);
void SetScreenElementHoldTime(ScreenElement* self, f32 seconds);
void SetScreenElementSlideOutTime(ScreenElement* self, f32 seconds);
void ResetScreenElement(ScreenElement* self);
void ShowScreenElement(ScreenElement* self);
void HideScreenElement(ScreenElement* self);
void SetScreenElementMode(ScreenElement* self, s32 mode);
s32 AreScreenElementsTogether(ScreenElement* self, ScreenElement* other);
void SetScreenElementSize(ScreenElement* self, f32 w, f32 h);
void PlaceScreenElement(ScreenElement* self);
void PlaceAnchoredScreenElements(ScreenElement* changed);
void SetScreenElementClock(ScreenElement* self, f32* clock);

// The 37 objects (g_screenElements lists them in its own order). Each is of the variant of
// its table (g_buttonHintElement and the four sub-elements of g_itemColumn have the base's table g_buttonHintElementMethods).
extern CounterCaption g_livesCaption;        // g_livesCaptionMethods
extern CounterCaption g_clueBottleCaption;   // g_clueBottleCaptionMethods
extern CounterCaption g_keyCountCaption;     // g_keyCountCaptionMethods
extern CounterCaption g_coinCountCaption;    // g_coinCountCaptionMethods
extern CounterCaption g_chestCountCaption; // g_chestCountCaptionMethods
extern CounterCaption g_minigameCountCaption; // g_minigameCountCaptionMethods
extern CounterCaption g_raceLapCaption;      // g_raceLapCaptionMethods
extern CounterCaption g_nitroCountCaption;   // g_nitroCountCaptionMethods
extern CounterCaption g_racePlaceCaption;    // g_racePlaceCaptionMethods
extern CounterCaption g_hackingCodeCaption;    // g_hackingCodeCaptionMethods
extern CounterCaption g_hackingHitsCaption;    // g_hackingHitsCaptionMethods
extern GaugeBar g_gaugeBarElement;           // g_gaugeBarElementMethods
extern CounterCaption g_swampSkiffFuelCaption; // g_swampSkiffFuelCaptionMethods
extern TimerElement g_timerElement;          // g_timerElementMethods
extern SprintCaption g_sprintCaption;         // g_sprintCaptionMethods
extern ButtonHintElement g_buttonHintElement; // g_buttonHintElementMethods
extern PointerTextCaption g_pointerTextCaption; // g_pointerTextCaptionMethods
extern CopiedTextCaption g_copiedTextCaption; // g_copiedTextCaptionMethods
extern ReplayPromptElement g_replayPromptElement; // g_replayPromptElementMethods
extern WarpPageList g_mapScreenList;         // g_mapScreenListMethods
extern HideoutCaption g_hideoutCaption; // g_hideoutCaptionMethods
extern MovieSelector g_movieSelector;        // g_movieSelectorMethods
extern PauseMenu g_pauseMenuElement;         // g_pauseMenuElementMethods
extern BinocucomScreen g_binocucomScreen;     // g_binocucomScreenMethods
extern AimReticle g_spinningSpriteElement;   // g_spinningSpriteElementMethods
extern PortraitArc g_leftArcElement;         // g_arcElementMethods
extern PortraitArc g_rightArcElement;        // g_arcElementMethods
extern LetterboxElement g_letterboxElement;  // g_letterboxElementMethods
extern CounterCaption g_firstTallyCaption;   // g_firstTallyCaptionMethods
extern CounterCaption g_secondTallyCaption;  // g_secondTallyCaptionMethods
extern TitleElement g_titleElement;          // g_titleElementMethods
extern PromptElement g_promptElement;        // g_promptElementMethods
extern ItemColumn g_itemColumn; // g_itemColumnMethods
extern BeatGlyphElement g_mzRubyCallGlyphElement; // g_letterGlyphElementMethods
extern BeatGlyphElement g_mzRubyResponseGlyphElement; // g_letterGlyphElementMethods
extern SavingIconElement g_savingIconElement; // g_savingIconElementMethods
extern CounterCaption g_completionPercentCaption; // g_completionPercentCaptionMethods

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

#include "element_stack.h"

#endif
