// SPDX-License-Identifier: CC0-1.0
// The screen elements: every piece of the game's on-screen interface. The HUD's counters, the timer,
// the boss gauge, the captions and prompts, the title screen's logo and prompt, the pause menu, the
// map, the hideout's choice and movie selector, the Binocucom, the letterbox and the saving icon
// are 37 objects (screen_element.cpp), each with a table of methods (class_descriptors.cpp).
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
//
// The base element and the plainer ones are here. The others have headers of their own: binocucom.h,
// portrait_window.h, pause_menu.h, warp_page.h, hideout.h, sprint_caption.h, aim_reticle.h and
// opening_credits.h.
#ifndef SCREEN_ELEMENT_H
#define SCREEN_ELEMENT_H

#include "game_char.h"
#include "common.h"
#include "gs_color.h"
#include "shapes.h"
#include "text_reader.h"       // TEXT_COLOR_NO_TINT, TEXT_GOLD
#ifdef VERSION_EU
#include "pal_text_lines.h"
#endif

struct Material;     // material.h
struct Font;         // font.h
struct FrameStyle;   // font_frame.h
struct PadRecord;    // pad_record.h
struct StepSequence; // step_sequence.h
struct World;        // world.h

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
struct AimReticle;           // aim_reticle.h
struct BeatGlyphElement;
struct BinocucomScreen;      // binocucom.h
struct BossGauge;
struct CounterCaption;
struct FramedCaption;
struct HideoutCaption;       // hideout.h
struct LetterboxElement;
struct LocationCaption;
struct MovieSelector;        // hideout.h
struct OpeningCredits;       // opening_credits.h
struct PauseMenu;            // pause_menu.h
struct PortraitWindow;       // portrait_window.h
struct ReplayPromptElement;
struct SavingIconElement;
struct SlidingCaption;
struct SprintCaption;        // sprint_caption.h
struct TimerElement;
struct TitleElement;
struct TitlePromptElement;
struct WarpMenu;             // warp_page.h

// The elements, in the order of ScreenElementIndex. screen_element.cpp defines them.
extern LetterboxElement g_letterboxElement;
extern BinocucomScreen g_binocucomScreen;
extern AimReticle g_aimReticle;
extern CounterCaption g_livesCaption;
extern CounterCaption g_clueBottleCaption;
extern CounterCaption g_keyCountCaption;
extern CounterCaption g_coinCountCaption;
extern CounterCaption g_chestCountCaption;
extern CounterCaption g_minigameCountCaption;
extern CounterCaption g_raceLapCaption;
extern CounterCaption g_nitroCountCaption;
extern CounterCaption g_racePlaceCaption;
extern CounterCaption g_hackingCodeCaption;
extern CounterCaption g_hackingHitsCaption;
extern BossGauge g_bossGauge;
extern CounterCaption g_piranhaCountCaption;
extern TimerElement g_timerElement;
extern SprintCaption g_sprintCaption;
extern FramedCaption g_buttonHintElement;
extern SlidingCaption g_slidingCaption;
extern LocationCaption g_locationCaption;
extern ReplayPromptElement g_replayPromptElement;
extern WarpMenu g_warpMenu;
extern HideoutCaption g_hideoutCaptionText;
extern MovieSelector g_movieSelector;
extern PauseMenu g_pauseMenuElement;
extern PortraitWindow g_leftPortrait;
extern PortraitWindow g_rightPortrait;
extern CounterCaption g_vanTallyCaption;
extern CounterCaption g_fireSlugTallyCaption;
extern TitleElement g_titleElement;
extern TitlePromptElement g_titlePromptElement;
extern OpeningCredits g_openingCredits;
extern BeatGlyphElement g_mzRubyCallGlyphElement;
extern BeatGlyphElement g_mzRubyResponseGlyphElement;
extern SavingIconElement g_savingIconElement;
extern CounterCaption g_completionPercentCaption;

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
    void (*setText)(ScreenElement* self, const GameChar* text);    // SetScreenElementText (PAL:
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
typedef void (*ElementTextFn)(ScreenElement* self, const GameChar* text);
typedef f32 (*ElementTimeFn)(ScreenElement* self);
typedef void (*ElementClockFn)(ScreenElement* self, f32* clock);
typedef s32 (*ElementPairFn)(ScreenElement* self, ScreenElement* other);

// The characters an element's text holds, its terminator included (ScreenElement::text).
#define SCREEN_ELEMENT_TEXT_CAPACITY 512

// The base element: a line or more of text that slides in from an edge of the screen.
struct ScreenElement {
    const ScreenElementMethods* vt;
    Font* font;                 // the font the text is drawn with
    GameChar text[SCREEN_ELEMENT_TEXT_CAPACITY]; // the text, empty for none
#ifdef VERSION_EU
    PalTextLines lines;         // the text's line breaks
#endif
    GsColor color;              // the text's color, its alpha 0 to 255
    f32 scale;                  // the text's size
    FrameStyle* frame;          // the frame drawn behind the text, null for none
    s32 index;                  // its ScreenElementIndex
    ElementPlace* place;        // its record of g_elementPlaces
    f32 x;                      // where it is now
    f32 y;
    f32 shownX;                 // where it rests when shown
    f32 shownY;
    f32 hiddenX;                // where it is when hidden: past its slide edge, or its shown place without one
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
    s32 open;                   // 1 while it is the top of the element stack; the menus and the Binocucom use it
};

// Sets the color of an element's text, given as one word (TEXT_COLOR_NO_TINT, TEXT_COLOR_TRANSLUCENT).
static inline void SetElementColor(ScreenElement* self, u32 rgba)
{
    *(u32*)&self->color = rgba;
}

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
    f32 stateSince;             // the game time when the state began
    f32 time;                   // seconds on the timer
    f32 rate;                   // seconds per second, negative to count down
    s32 lastSecond;             // the whole second last seen, -1 at the start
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

// Shows the bosses' gauge or hides it.
static inline void SetBossGaugeShown(s32 shown)
{
    if (shown) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// A caption that fades in and out with its frame: the button hint at the bottom left
// (g_buttonHintElement: the thief move just selected, a cheat's message, the save pages' buttons) and
// the lines of the opening credits.
struct FramedCaption : ScreenElement {
};

// A caption whose letters slide in one by one (g_slidingCaption). A new text waits, by its pointer,
// until the caption has slid out. Unused.
struct SlidingCaption : ScreenElement {
    s32 pending;                // a new text waits
    const GameChar* pendingText;
};

// The caption of a place, at the bottom right (g_locationCaption): the level just entered, the level
// an entrance or an entry of the map leads to, or what is chosen in the hideout, with the icons
// of its goals. A new text waits, copied, until the caption has slid out.
struct LocationCaption : ScreenElement {
    s32 pending;                // a new text waits
    GameChar pendingText[SCREEN_ELEMENT_TEXT_CAPACITY];
    s32 announcing;             // 1 while it names the level just entered, on the letterbox's bar
};

// Bentley's icon with a pulsing L1 button over it, at the bottom left: his last briefing can be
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

// The height of each of the letterbox's bars, which the captions and the saving icon at the bottom of the screen
// move by.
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
    s32 withLetterbox;          // 1 while shown together with the letterbox, under 2 s old: should the bars leave then,
                                // it drops and hides with them
};

#ifdef VERSION_EU
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x570 ? 1 : -1];
#else
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x260 ? 1 : -1];
#endif

#endif
