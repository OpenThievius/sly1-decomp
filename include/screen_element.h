// SPDX-License-Identifier: CC0-1.0
// Kind t217d: the static screen elements of the game's on-screen interface (a message line, a
// timer, a gauge, a caption): 37 objects in .data (g_livesCaption ... g_completionPercentCaption, listed by
// g_screenElements), each with a 20-slot table of functions (g_livesCaptionMethods ... g_timerCaptionMethods).
// InstallScreenElements installs the tables and calls slot 0 on each; the frame code calls slot 5 (reset),
// slot 9 (draw), and slots 14 and 15 (show, hide) from many files. Written for this project from
// what retail's code does (config/us/tables.tsv, dispatch.tsv).
//
// ScreenElement is the base: the fields the generic slots (InitScreenElement ... SetScreenElementClock) use, up to
// 0x260; the derived elements add their own from 0x260 on. Fields are named for what the code
// does with them; a later step may
// rename them. The globals' sizes are not known (the labels in .data are 0x23C to 0x298 apart,
// and some labels sit inside an object): no sizeof check is made for the variants.
// Three tables of the later segment end in the same three digits as one of the first
// (g_selectionCaptionMethods and g_gaugeBarElementMethods, g_movieSelectorMethods and g_buttonHintElementMethods, g_timerCaptionMethods and g_pointerTextCaptionMethods): their
// variants take four digits (ObjectScreenCaption, the movie selector, SprintCaption).
#ifndef SCREEN_ELEMENT_H
#define SCREEN_ELEMENT_H

#include "common.h"
struct BaseObject;

struct Font;        // the font (include/font.h): a game object with a GCC vtable at +0x4C
struct FrameStyle;  // a text frame's style (include/font_frame.h)
struct WarpPage;    // a warp page, class 0x67 (include/warp_page.h)
struct PadRecord;   // the pad's state (include/pad_record.h)

// A four-byte word that may sit at any address: copying one is a pair of unaligned loads.
struct __attribute__((packed)) S32P { s32 v; };
// A float that may sit at any address: storing one is a pair of unaligned stores (swl, swr).
struct __attribute__((packed)) F32P { f32 v; };
// A colour as four bytes (red, green, blue, alpha), copied as a whole.
struct RgbaBytes { u8 c[4]; };

// Where an element goes: one 20-byte record of g_elementPlaces per element, in the order of
// g_screenElements (PlaceScreenElement reads them, InitScreenElement picks the element's).
struct ElementPlace {
    f32 dx;         // 0x00: distance from the edge (0 centred, > 0 from the left or top, < 0 from the right or bottom)
    f32 dy;         // 0x04
    s32 from;       // 0x08: the side the element slides in from (0 left, 1 right, 2 top, 3 bottom)
    s32 anchor;     // 0x0C: the index of the element it is placed against, -1 for the screen
    s32 relation;   // 0x10: which side of that element (0 .. 3), -1 for none
};

typedef char check_ElementPlace[sizeof(ElementPlace) == 20 ? 1 : -1];   // InitScreenElement steps 20 bytes

// g_elementPlaces: the 37 elements' places and a word after them.
struct ElementPlaceTable {
    ElementPlace e[37];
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

// The base element, 0x260 bytes (the four sub-elements of g_stackedCaptionGroupMethods's object are this big).
struct ScreenElement {
    const ScreenElementMethods* vt;         // 0x00
    Font* font;                             // 0x04: the font object (GetFontById) the text is drawn with
    char text[0x200];                       // 0x08: the text; its first byte is the element's visible flag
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
    f32 inTime;                 // 0x240: seconds to slide in (slot 11)
    f32 holdTime;               // 0x244: seconds to stay (slot 12), 0 for always
    f32 outTime;                // 0x248: seconds to slide out (slot 13)
    f32 offset;                 // 0x24C: how far into the slide it was when the mode began
    s32 mode;                   // 0x250: 0 hidden, 1 sliding in, 2 shown, 3 sliding out
    f32 since;                  // 0x254: the clock when the mode began
    f32* clock;                 // 0x258: the clock it reads (g_elapsedTime by default)
    s32 open;                   // 0x25C: 1 while the menu screen is open (the menus' show and hide set it; the other elements leave it 0)
};

// The sixteen plain captions (g_livesCaptionMethods ... g_secondTallyCaptionMethods, one table shape): a text that follows
// a counter in the game's state, f214 telling which one (FormatCounterCaption), and counts to it.
struct CounterCaption : ScreenElement {
    s32 shown;                  // 0x260: the value on the display, -1 before the first update
    s32* target;                // 0x264: the counter it follows
    s32* limit;                 // 0x268: a second counter (the "of" in "3/5")
    f32 rate;                   // 0x26C: counts per second (6000.0 at the start)
    f32 fraction;               // 0x270: the part of a count not yet taken
    void (*onDone)(void* arg);  // 0x274: called once when it reaches the counter
    void* doneArg;              // 0x278
    s32 own;                    // 0x27C: g_completionPercentCaption only: a count of its own that `target` points at (UpdatePauseMenu)
};

struct TimerElement;
typedef void (*TimerElementFn)(TimerElement* self, s32 arg);

// The timer (g_timerElementMethods): counts up or down and shows minutes and seconds.
struct TimerElement : ScreenElement {
    s32 state;                  // 0x260: 0 off, 1 waiting, 2 counting (SetTimerState)
    f32 stateSince;             // 0x264: the clock when the state began
    f32 time;                   // 0x268: seconds on the timer
    f32 rate;                   // 0x26C: seconds per second, negative to count down
    s32 lastSecond;             // 0x270
    s32 lastTenth;              // 0x274
    f32 warnAt;                 // 0x278: the time to warn at, FLT_MAX for none
    S32P warnColor;             // 0x27C: the colour shown once warned
    TimerElementFn onWarn;      // 0x280
    s32 warned;                 // 0x284
    f32 limit;                  // 0x288: the time it stops at
    TimerElementFn onEnd;       // 0x28C
    s32 hideWhenStopped;        // 0x290: set by InitTimerElement and StopTimer, 0 by StartTimer
};

void SetTimerState(TimerElement* self, s32 state);

// The gauge (g_gaugeBarElementMethods): a filled bar that follows a value and flashes a letter.
struct GaugeBar : ScreenElement {
    s32 segmentCount;       // 0x260: copied into f26C when a gauge mode starts (SetClockwerkBossMode)
    s32 cellsPerSegment;    // 0x264: copied into f270 then
    s32 cellCount;          // 0x268: the cells of the whole bar
    union {
        u8 letter;          // 0x26C: the glyph to show, from 'r'
        s32 segmentsLeft;   // 0x26C: counted down by DecrementGaugeCount
    };
    s32 cellsLeft;          // 0x270: the cells left of the current segment
    f32 fill;               // 0x274: the filled part of the bar
    f32 fillTarget;         // 0x278
    f32 changedAt;          // 0x27C: the clock when the value last changed, 0 for never
    f32 barX;               // 0x280: the bar's place inside the element
    f32 barY;               // 0x284
    f32 barW;               // 0x288
    f32 barH;               // 0x28C
    f32 letterX;            // 0x290
    f32 letterY;            // 0x294
};

// g_buttonHintElementMethods: the base without any field of its own.
struct ButtonHintElement : ScreenElement {
};

// A caption that can be told a new text while it is on screen (g_pointerTextCaptionMethods): the new one waits
// in f264 until the element has slid out.
struct PointerTextCaption : ScreenElement {
    s32 pending;                // 0x260: a new text waits
    const char* pendingText;    // 0x264
};

// The same with the text copied (g_copiedTextCaptionMethods).
struct CopiedTextCaption : ScreenElement {
    s32 pending;                // 0x260
    char pendingText[0x200];    // 0x264
    s32 announce;               // 0x464: 1 while the announcement is shown in the middle
};

// g_hintGlyphElementMethods.
struct HintGlyphElement : ScreenElement {
    union {
        s32 flag;               // 0x260: nonzero, the element shows (UpdateHintGlyphElement)
        StepSequence* owner;    // 0x260: the step sequence in state 5 that shows it (SetStepSequenceState)
    };
};

// g_titleElementMethods: an element with an icon table.
struct TitleElement : ScreenElement {
    void* icon;                 // 0x260: the icon's record (FindAnimRecord), or 0
};

// g_promptElementMethods.
struct PromptElement : ScreenElement {
    s32 controllerConnected;                  // 0x260: g_padConnectionMode == 3 (the pad record's connection mode); RebuildPromptText picks the no-controller text without it
    s32 offersResume;                         // 0x264: g_resumePromptSource->offersResume is nonzero; RebuildPromptText then offers Resume Game rather than New Game
    s32 pending;                              // 0x268
};

// g_letterboxElementMethods and g_letterGlyphElementMethods have no field of their own.
struct LetterboxElement : ScreenElement {
};

struct BeatGlyphElement : ScreenElement {
};

// g_cyclingGlyphElementMethods.
struct CyclingGlyphElement : ScreenElement {
    s32 flag;                   // 0x260
};

// One of the 57 points on the outline of g_arcElementMethods's sparkle (a circle of 57 vertices, 1 / 57 apart
// in y): its place, the next vertex's place, two colours and the brightness animation.
struct SparklePoint {
    f32 x;                      // 0x00: the vertex (InitArcPoints: sign * sqrt(1 - y * y))
    f32 nextX;                  // 0x04: the next vertex's x (the last one's is 0)
    f32 y;                      // 0x08: i / 57 * 2 - 1
    f32 nextY;                  // 0x0C: the next vertex's y (the last one's is 1)
    u32 colorA;                 // 0x10: 0x30808080 or 0x30000000, by the parity of i
    u32 colorB;                 // 0x14
    f32 level;                  // 0x18: brightness, eased toward `target` (UpdateArc)
    f32 target;                 // 0x1C
    f32 rateA;                  // 0x20: three random speeds
    f32 rateB;                  // 0x24
    f32 rateC;                  // 0x28
};

typedef char check_SparklePoint[sizeof(SparklePoint) == 0x2C ? 1 : -1];   // InitArcPoints steps 0x2C bytes

// The sparkle round a held item (g_arcElementMethods, two objects: g_leftArcElement and g_rightArcElement).
struct HeldItemSparkle : ScreenElement {
    s32 fade;                   // 0x260: 0 fading in, 1 fading out (WriteArcTickVertices, SetArcFade)
    f32 fadeSince;              // 0x264: the clock when `fade` was set
    s32 phase;                  // 0x268: 0 growing, 1 full, 2 shrinking, 3 gone (SetArcPhase, UpdateArc)
    f32 phaseSince;             // 0x26C
    void* target;               // 0x270: the object it follows (SetArcTarget sets it; 0 for none)
    void* current;              // 0x274: the one it has taken hold of (ApplyArcTarget)
    void* special;              // 0x278: the one whose flag 0x100000000 it set (SetArcSpecialObject)
    void* sprite;               // 0x27C: the effect CreateArcSprite creates (CreateTypedRecord)
    SparklePoint pts[57];       // 0x280
    f32 edgeFrom;               // 0xC4C
    f32 edgeTo;                 // 0xC50
    f32 lineLen;                // 0xC54
    f32 lineLen2;               // 0xC58
    f32 pulse;                  // 0xC5C: eased toward `pulseTarget` (UpdateArc)
    f32 pulseTarget;            // 0xC60
    f32 pulseA;                 // 0xC64: the three speeds of the easing
    f32 pulseB;                 // 0xC68
    f32 pulseC;                 // 0xC6C
    f32 size;                   // 0xC70: 0 to 1, how much of the outline is drawn (GetArcVisibleRange)
};

// A marker the caption box keeps for an object CollectPanelEntriesOfClass found:
// the object and the effect drawn at it (the handle of the slot after it below).
struct CaptionMarker {
    void* obj;                  // 0x00
    void* effect;               // 0x04
};

// A slot of the glyph bank g_typedTextCaptionBoxMethods keeps at its end: a handle and one more word.
struct GlyphBankSlot {
    void* handle;               // 0x00: what RemoveEffect / SetEffectPhase take
    s32 extra;                  // 0x04
};

// The caption box of the dialogue and tutorial screens (g_typedTextCaptionBoxMethods, g_typedTextCaptionBox): it types its text
// out, keeps a state of its own (0 off ... 5), and follows a game object (`child`).
struct CaptionBox : ScreenElement {
    s32 state;                  // 0x260: 0 off, 1 .. 4 the kinds of box, 5 (SetTextPanelState sets it, SetTextPanelText tests 4)
    f32 stateSince;             // 0x264: the clock when `state` was set
    f32 textSince;              // 0x268: the clock when the text was set (SetTextPanelText; the typing starts here)
    s32 lineCount;              // 0x26C: line breaks found in the text
    s32 lineBreaks[16];         // 0x270: the character index of each
    u8 pad2B0[0x2F0 - 0x2B0];
    f32 charsPerSecond;     // 0x2F0: 15.0 (InitTextPanel), the typing speed (IsTextPanelTextTyped)
    u32 highlight;          // 0x2F4: 0x80FFFFFF (InitTextPanel)
    char buttonGlyph;       // 0x2F8: the button glyph drawn beside the text (0 none)
    u8 pad2F9[0x2FC - 0x2F9];
    BaseObject* subject;        // 0x2FC: the subject, set by SetTextPanelSubject
    f32 value;                  // 0x300: 0 to 1 (SetTextPanelValuePercent: a percent / 100)
    f32 stickX;                 // 0x304: the smoothed pad direction (UpdatePanelStick)
    f32 stickY;                 // 0x308
    f32 spin;                   // 0x30C: moves by the pad's stick (DrawTextPanelCenterFrame)
    Font* smallFont;            // 0x310: a copy of the font at 0.7 by 0.8 (SetupTextPanel)
    f32 tickScroll;             // 0x314: the scroll of the tick marks
    s32 bandsQwc;               // 0x318: the quadword count of the GS packet of the bands behind the panel (SetupTextPanel)
    void* bandsPacket;          // 0x31C: where the packet's copy in front memory starts
    s32 palette;                // 0x320: 0 .. 2, the colour pair DrawTextPanelCenterFrame picks
    void* child;                // 0x324: the game object the box follows (its kind at +0x2D0, its state at +0x2D4)
    s32 bankState;              // 0x328: which glyph bank is loaded (ReleasePanelEntries), 1 lists the two counters (RefreshPanelEntries)
    s32 savedBank;              // 0x32C: the bank to come back to (SetTextPanelOpen)
    s32 blockA[4];              // 0x330: ReleasePanelEntries clears 0x10 bytes here and at 0x340
    f32 blockB[4];              // 0x340
    s32 countA;                 // 0x350
    s32 count;                  // 0x354: the entries below
    union {
        struct {
            u8 pad358[0x35C - 0x358];
            GlyphBankSlot entries[31]; // 0x35C: `count` of them; 31 fill the object to g_spinningSpriteElement (0x458 bytes)
        } bank;                 // named: Sony's compiler, which builds the libraries, rejects an anonymous struct
        CaptionMarker markers[31]; // 0x358: the same `count`, read as each object and its effect (CollectPanelEntriesOfClass)
    };
};

// The pause menu (g_pauseMenuElementMethods, g_pauseMenuElement): three layers each ask for a screen, the lowest answer
// shown (SetPauseMenuLayerPage); it slides in and out like the other elements.
struct PauseMenu : ScreenElement {
    s32 page;                   // 0x260: the screen on view, -1 for none (InitPauseMenu starts it at -1)
    s32 cursor;                 // 0x264: the highlighted row of that screen
    s32 want[3];                // 0x268: the screen each of the three layers asks for, -1 for none
    s32 queued;                 // 0x274: 1 while a screen waits for the slide out to finish
    s32 queuedPage;             // 0x278: that screen
    s32 stage;                  // 0x27C: -1 at the start; 2 and 0xB are set by the buttons (ActivatePauseMenuSelection)
    s32 walker;                 // 0x280: set by ShowPauseMenuPageWith, cleared by ActivatePauseMenuSelection
    f32 fade;                   // 0x284: the alpha of the captions drawn over it, 1.0 at the start
    s32 sound;                  // 0x288: the sound handle HasStreamVoice gave, 0 for none
};

// The map screen's list (g_mapScreenListMethods, g_mapScreenList): it holds the objects of kind 0x67 by slot.
struct WarpPageList : ScreenElement {
    WarpPage* current;          // 0x260: the object it shows
    WarpPage* nodes[6];         // 0x264: the warp pages, by their slot (StartWarpPage enters them)
    f32 scale;                  // 0x27C: eased toward `scaleTarget` (HandleWarpMenuInput)
    f32 scaleTarget;            // 0x280
};

// g_selectionCaptionMethods (g_selectionCaption): a caption that opens an object's screen.
struct ObjectScreenCaption : ScreenElement {
    void* node;                 // 0x260: the object it shows (its mode at +0x2D0)
    s32 sound;                  // 0x264: the sound handle HasStreamVoice gave, 0 for none
    f32 lastAt;                 // 0x268: the clock of the last time it spoke; -g_choiceSoundGap at the start, so the first test passes
};

// Bentley's movie selector in the hideout (g_movieSelector, table g_movieSelectorMethods): a 4x4
// grid of the sixteen movies (movie.h).
struct MovieSelector : ScreenElement {
    s32 cursor;                 // 0x260: the movie under the cursor; opening puts it on the last unlocked one
};

// The states of g_timerCaption (SprintCaption::state), the Master Thief Sprint's caption.
enum SprintCaptionState {
    SPRINT_CAPTION_STATE_OFF = 0,
    SPRINT_CAPTION_STATE_AVAILABLE = 1,     // at the level's start when its entry passes IsSprintUnlocked: the sprint can be started [inference]
    SPRINT_CAPTION_STATE_RUNNING = 2,       // "Beginning Master Thief Sprint!": the timer counts down (SetBestTimeState)
    SPRINT_CAPTION_STATE_FINISHED = 3,      // the timer stopped: the result page is opened (SetBestTimeState)
    SPRINT_CAPTION_STATE_LEFT_LEVEL = 4,    // set when the level is left while the state is 2 or more (oscillator.cpp)
};

// g_timerCaptionMethods (g_timerCaption): the caption of the timed sprint.
struct SprintCaption : ScreenElement {
    s32 state;                  // 0x260: a SprintCaptionState (SetBestTimeState)
    f32 stateSince;             // 0x264: the clock when `state` was set
    s32 active;                 // 0x268: state != 0
    s32 pressed;                // 0x26C: 1 while "Press L for Bonus Commentary" is up (InitCommentaryPromptElement)
    s32 f270;                   // 0x270: cleared by InitCommentaryPromptElement
};

// g_spinningSpriteElementMethods (g_spinningSpriteElement).
struct AimReticle : ScreenElement {
    f32 rateX;                  // 0x260: the aim's speeds, eased to the stick (SteerWalkerAimAtNearestTarget)
    f32 rateY;                  // 0x264
    u8 pad268[0x270 - 0x268];
    f32 aim[4];                 // 0x270: the aim, x and y in -1..1, and the zoom (SteerWalkerAimAtNearestTarget); the sprite's place as a fraction of the screen (DrawSpinningSpriteElement)
    void* target;               // 0x280: the class 0x75 object the aim chose last (SteerWalkerAimAtNearestTarget)
    void* icon;                 // 0x284: FindAnimRecord(0x36A) (StartModeWalkerObject)
    f32 alphaScale;             // 0x288: 0.0 at the start, stored through F32P (StartJetpack, StartModeWalkerObject)
};

// g_stackedCaptionGroupMethods (g_stackedCaptionGroup): four sub-elements of the same kind (g_buttonHintElementMethods) stacked, drawn together.
struct StackedCaptionGroup : ScreenElement {
    s32 count;                  // 0x260: how many of `items` are in use (DrawItemColumn)
    ButtonHintElement items[4]; // 0x264: 0x260 bytes each (InitItemColumn)
};

// The base's functions (src/main/object_pool.cpp and screen_element.cpp).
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

// The 37 objects, in .data in address order (GCC writes uninitialised globals in the order
// they are first declared; g_screenElements lists them in its own order). Each is of the variant of
// its table (g_buttonHintElement and the four sub-elements of g_stackedCaptionGroup have the base's table g_buttonHintElementMethods).
extern CounterCaption g_livesCaption;        // g_livesCaptionMethods
extern CounterCaption g_clueBottleCaption;   // g_clueBottleCaptionMethods
extern CounterCaption g_keyCountCaption;     // g_keyCountCaptionMethods
extern CounterCaption g_coinCountCaption;    // g_coinCountCaptionMethods
extern CounterCaption g_pairControllerCountCaption; // g_pairControllerCountCaptionMethods
extern CounterCaption g_minigameCountCaption; // g_minigameCountCaptionMethods
extern CounterCaption g_raceLapCaption;      // g_raceLapCaptionMethods
extern CounterCaption g_nitroCountCaption;   // g_nitroCountCaptionMethods
extern CounterCaption g_racePlaceCaption;    // g_racePlaceCaptionMethods
extern CounterCaption g_hitCountCaptionA;    // g_hitCountCaptionAMethods
extern CounterCaption g_hitCountCaptionB;    // g_hitCountCaptionBMethods
extern GaugeBar g_gaugeBarElement;           // g_gaugeBarElementMethods
extern CounterCaption g_swampSkiffFuelCaption; // g_swampSkiffFuelCaptionMethods
extern TimerElement g_timerElement;          // g_timerElementMethods
extern SprintCaption g_timerCaption;         // g_timerCaptionMethods
extern ButtonHintElement g_buttonHintElement; // g_buttonHintElementMethods
extern PointerTextCaption g_pointerTextCaption; // g_pointerTextCaptionMethods
extern CopiedTextCaption g_copiedTextCaption; // g_copiedTextCaptionMethods
extern HintGlyphElement g_hintGlyphElement;  // g_hintGlyphElementMethods
extern WarpPageList g_mapScreenList;         // g_mapScreenListMethods
extern ObjectScreenCaption g_selectionCaption; // g_selectionCaptionMethods
extern MovieSelector g_movieSelector;        // g_movieSelector
extern PauseMenu g_pauseMenuElement;         // g_pauseMenuElementMethods
extern CaptionBox g_typedTextCaptionBox;     // g_typedTextCaptionBoxMethods
extern AimReticle g_spinningSpriteElement;   // g_spinningSpriteElementMethods
extern HeldItemSparkle g_leftArcElement;     // g_arcElementMethods
extern HeldItemSparkle g_rightArcElement;    // g_arcElementMethods
extern LetterboxElement g_letterboxElement;  // g_letterboxElementMethods
extern CounterCaption g_firstTallyCaption;   // g_firstTallyCaptionMethods
extern CounterCaption g_secondTallyCaption;  // g_secondTallyCaptionMethods
extern TitleElement g_titleElement;          // g_titleElementMethods
extern PromptElement g_promptElement;        // g_promptElementMethods
extern StackedCaptionGroup g_stackedCaptionGroup; // g_stackedCaptionGroupMethods
extern BeatGlyphElement g_mzRubyCallGlyphElement; // g_letterGlyphElementMethods
extern BeatGlyphElement g_mzRubyResponseGlyphElement; // g_letterGlyphElementMethods
extern CyclingGlyphElement g_cyclingGlyphElement; // g_cyclingGlyphElementMethods
extern CounterCaption g_completionPercentCaption; // g_completionPercentCaptionMethods

// The base is the stride of g_stackedCaptionGroupMethods's four sub-elements (InitItemColumn steps 0x260 bytes).
typedef char check_ScreenElement[sizeof(ScreenElement) == 0x260 ? 1 : -1];
typedef char check_T217D_330[sizeof(ButtonHintElement) == 0x260 ? 1 : -1];

#include "element_stack.h"

#endif
