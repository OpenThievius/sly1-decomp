// SPDX-License-Identifier: CC0-1.0
// 0x1A9C68 to 0x1AA268: the 37 screen elements as a set (g_screenElements): their installation
// (InstallScreenElements, once at start-up), their set-up, update, hiding, reset and drawing in
// turn, and the set-up of one from its placement record (InitScreenElement), with the objects
// themselves. It has no .rodata; its .data (0x26C3E0 to 0x274398) is the placement table
// g_elementPlaces, then the 37 screen objects.
// Evidence: the end of its .data. The objects have no initializer, so they end their file's .data,
// and screen_element.cpp's initialized globals follow them at 0x2743A0.
// Choice: its start, cut by role out of object_pool.cpp on 2026-12-10 (object_pool.cpp says why no
// signal shows it), could be any function start from 0x1A80E0 to 0x1A9C68; it is at
// InstallScreenElements, the first of the functions that work on the set. By the data its end in
// the code is 0x1AA268 or 0x1AA298: InitScreenElement reads this file's g_elementPlaces,
// UpdateScreenElementSlide screen_element.cpp's first global, and SetupScreenElementText between
// them neither. It is at 0x1AA268, after InitScreenElement.
// Its name is ours, after the set (g_screenElements).
#include "common.h"
#include "screen_element.h"
#include "game_clock.h"
#include "globals.h"
#include "pad_record.h"
#include "screen_fade.h"
#include "functions/screen_element.h"
#include "functions/screen_fade.h"

extern ElementPlaceTable g_elementPlaces;
extern ScreenElement* const g_screenElements[];   // the 37 elements by ScreenElementIndex
extern const ScreenElementMethods g_livesCaptionMethods;
extern const ScreenElementMethods g_clueBottleCaptionMethods;
extern const ScreenElementMethods g_keyCountCaptionMethods;
extern const ScreenElementMethods g_coinCountCaptionMethods;
extern const ScreenElementMethods g_chestCountCaptionMethods;
extern const ScreenElementMethods g_minigameCountCaptionMethods;
extern const ScreenElementMethods g_nitroCountCaptionMethods;
extern const ScreenElementMethods g_racePlaceCaptionMethods;
extern const ScreenElementMethods g_raceLapCaptionMethods;
extern const ScreenElementMethods g_hackingCodeCaptionMethods;
extern const ScreenElementMethods g_hackingHitsCaptionMethods;
extern const ScreenElementMethods g_swampSkiffFuelCaptionMethods;
extern const ScreenElementMethods g_completionPercentCaptionMethods;
extern const ScreenElementMethods g_firstTallyCaptionMethods;
extern const ScreenElementMethods g_secondTallyCaptionMethods;
extern const ScreenElementMethods g_gaugeBarElementMethods;
extern const ScreenElementMethods g_pointerTextCaptionMethods;
extern const ScreenElementMethods g_copiedTextCaptionMethods;
extern const ScreenElementMethods g_replayPromptElementMethods;
extern const ScreenElementMethods g_titleElementMethods;
extern const ScreenElementMethods g_promptElementMethods;
extern const ScreenElementMethods g_timerElementMethods;
extern const ScreenElementMethods g_letterboxElementMethods;
extern const ScreenElementMethods g_letterGlyphElementMethods;
extern const ScreenElementMethods g_cyclingGlyphElementMethods;
extern const ScreenElementMethods g_pauseMenuElementMethods;
extern const ScreenElementMethods g_stackedCaptionGroupMethods;
extern const ScreenElementMethods g_arcElementMethods;
extern const ScreenElementMethods g_binocucomScreenMethods;
extern const ScreenElementMethods g_spinningSpriteElementMethods;
extern const ScreenElementMethods g_mapScreenListMethods;
extern const ScreenElementMethods g_hideoutCaptionMethods;
extern const ScreenElementMethods g_movieSelectorMethods;
extern const ScreenElementMethods g_timerCaptionMethods;

void InitScreenElement();

// Data defined by this file.
// The elements' vertical margin (ElementPlace::dy): how far an element sits from the screen's top
// or bottom edge, or from the edge of the element it is anchored to (PAL's screen is 468.6 units
// high to US's 492.8); and the cycling glyph's from the screen's bottom edge.
#ifdef VERSION_EU
#define ELEMENT_MARGIN_Y 14.0f
#define CYCLING_GLYPH_MARGIN_Y 7.0f
#else
#define ELEMENT_MARGIN_Y 20.0f
#define CYCLING_GLYPH_MARGIN_Y 20.0f
#endif
// Where each element goes (ElementPlace, PlaceScreenElement). The HUD's counters sit along the top:
// lives in the middle (the nitro count below it), the clue bottles at the right with the keys below
// them and the chest, race-place and hacking-code counts below the keys, the minigame count alone at
// the top right, the coins at the left with the race lap and the hacking hits below; the boss gauge and the swamp skiff's fuel at the left; the timer at the bottom left with
// the sprint caption above it; the captions at the bottom right; the title at the top left and its
// prompt at the bottom right; the saving icon and the completion percent at the bottom.
ElementPlaceTable g_elementPlaces = {
    {
        { 0.0f, 0.0f, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_LETTERBOX
        { 0.0f, 0.0f, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_BINOCUCOM
        { 0.0f, 0.0f, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_SPINNING_SPRITE
        { 0.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_LIVES
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_CLUE_BOTTLES
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_CLUE_BOTTLES, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_KEYS
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_COINS
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_KEYS, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_CHEST_COUNT
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_MINIGAME_COUNT
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_COINS, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_RACE_LAP
        { 0.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_LIVES, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_NITRO_COUNT
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_KEYS, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_RACE_PLACE
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_KEYS, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_HACKING_CODES
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_COINS, ELEMENT_RELATION_BELOW },     // SCREEN_ELEMENT_HACKING_HITS
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_GAUGE_BAR
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_SWAMP_SKIFF_FUEL
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_TIMER
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_TIMER, ELEMENT_RELATION_ABOVE },     // SCREEN_ELEMENT_TIMER_CAPTION
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_BUTTON_HINT
        { -18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_POINTER_TEXT
        { -18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_POINTER_TEXT, ELEMENT_RELATION_ABOVE },     // SCREEN_ELEMENT_COPIED_TEXT
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_BUTTON_HINT, ELEMENT_RELATION_ABOVE },     // SCREEN_ELEMENT_REPLAY_PROMPT
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_MAP_SCREEN
        { 0.0f, -2 * ELEMENT_MARGIN_Y, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_HIDEOUT_CAPTION
        { 0.0f, 0.0f, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_MOVIE_SELECTOR
        { 0.0f, 0.0f, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_PAUSE_MENU
        { 1.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_LEFT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_LEFT_ARC
        { -1.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_RIGHT, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_RIGHT_ARC
        { -18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_FIRST_TALLY
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_SECOND_TALLY
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_TITLE
        { -18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_PROMPT
        { 18.0f, ELEMENT_MARGIN_Y, SCREEN_EDGE_NONE, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_STACKED_CAPTIONS
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_MZ_RUBY_CALL
        { 18.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_TOP, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_MZ_RUBY_RESPONSE
        { 18.0f, -CYCLING_GLYPH_MARGIN_Y, SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_CYCLING_GLYPH
        { 0.0f, -ELEMENT_MARGIN_Y, SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE, ELEMENT_RELATION_NONE },     // SCREEN_ELEMENT_COMPLETION_PERCENT
    },
    0,
};

// The 37 screen objects, in address order (g_screenElements lists them in another order). They have
// no initializer: InstallScreenElements installs their tables at run time.
CounterCaption g_livesCaption;
CounterCaption g_clueBottleCaption;
CounterCaption g_keyCountCaption;
CounterCaption g_coinCountCaption;
CounterCaption g_chestCountCaption;
CounterCaption g_minigameCountCaption;
CounterCaption g_raceLapCaption;
CounterCaption g_nitroCountCaption;
CounterCaption g_racePlaceCaption;
CounterCaption g_hackingCodeCaption;
CounterCaption g_hackingHitsCaption;
GaugeBar g_gaugeBarElement;
CounterCaption g_swampSkiffFuelCaption;
TimerElement g_timerElement;
SprintCaption g_timerCaption;
ButtonHintElement g_buttonHintElement;
PointerTextCaption g_pointerTextCaption;
CopiedTextCaption g_copiedTextCaption;
ReplayPromptElement g_replayPromptElement;
WarpPageList g_mapScreenList;
HideoutCaption g_hideoutCaption;
MovieSelector g_movieSelector;
PauseMenu g_pauseMenuElement;
BinocucomScreen g_binocucomScreen;
AimReticle g_spinningSpriteElement;
PortraitArc g_leftArcElement;
PortraitArc g_rightArcElement;
LetterboxElement g_letterboxElement;
CounterCaption g_firstTallyCaption;
CounterCaption g_secondTallyCaption;
TitleElement g_titleElement;
PromptElement g_promptElement;
StackedCaptionGroup g_stackedCaptionGroup;
BeatGlyphElement g_mzRubyCallGlyphElement;
BeatGlyphElement g_mzRubyResponseGlyphElement;
CyclingGlyphElement g_cyclingGlyphElement;
CounterCaption g_completionPercentCaption;

// Sets the method table of each screen element (captions, gauges, timer, prompts, menus,
// letterbox, glyph elements), sets each of the 37 up (slot 0) with its index and resets the
// screen fade. Runs once at start-up.
void InstallScreenElements()
{
    g_livesCaption.vt = &g_livesCaptionMethods;
    g_clueBottleCaption.vt = &g_clueBottleCaptionMethods;
    g_keyCountCaption.vt = &g_keyCountCaptionMethods;
    g_coinCountCaption.vt = &g_coinCountCaptionMethods;
    g_chestCountCaption.vt = &g_chestCountCaptionMethods;
    g_minigameCountCaption.vt = &g_minigameCountCaptionMethods;
    g_raceLapCaption.vt = &g_raceLapCaptionMethods;
    g_nitroCountCaption.vt = &g_nitroCountCaptionMethods;
    g_racePlaceCaption.vt = &g_racePlaceCaptionMethods;
    g_hackingCodeCaption.vt = &g_hackingCodeCaptionMethods;
    g_hackingHitsCaption.vt = &g_hackingHitsCaptionMethods;
    g_gaugeBarElement.vt = &g_gaugeBarElementMethods;
    g_swampSkiffFuelCaption.vt = &g_swampSkiffFuelCaptionMethods;
    g_timerElement.vt = &g_timerElementMethods;
    g_timerCaption.vt = &g_timerCaptionMethods;
    g_buttonHintElement.vt = &g_buttonHintElementMethods;
    g_pointerTextCaption.vt = &g_pointerTextCaptionMethods;
    g_copiedTextCaption.vt = &g_copiedTextCaptionMethods;
    g_replayPromptElement.vt = &g_replayPromptElementMethods;
    g_mapScreenList.vt = &g_mapScreenListMethods;
    g_hideoutCaption.vt = &g_hideoutCaptionMethods;
    g_movieSelector.vt = &g_movieSelectorMethods;
    g_pauseMenuElement.vt = &g_pauseMenuElementMethods;
    g_binocucomScreen.vt = &g_binocucomScreenMethods;
    g_spinningSpriteElement.vt = &g_spinningSpriteElementMethods;
    g_leftArcElement.vt = &g_arcElementMethods;
    g_rightArcElement.vt = &g_arcElementMethods;
    g_firstTallyCaption.vt = &g_firstTallyCaptionMethods;
    g_secondTallyCaption.vt = &g_secondTallyCaptionMethods;
    g_titleElement.vt = &g_titleElementMethods;
    g_promptElement.vt = &g_promptElementMethods;
    g_letterboxElement.vt = &g_letterboxElementMethods;
    g_stackedCaptionGroup.vt = &g_stackedCaptionGroupMethods;
    g_mzRubyCallGlyphElement.vt = &g_letterGlyphElementMethods;
    g_mzRubyResponseGlyphElement.vt = &g_letterGlyphElementMethods;
    g_cyclingGlyphElement.vt = &g_cyclingGlyphElementMethods;
    g_completionPercentCaption.vt = &g_completionPercentCaptionMethods;
    // Then each element's set-up (slot 0) with its index, last to first
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        g_screenElements[i]->vt->init(g_screenElements[i], i);
    }
    ResetScreenFade(&g_screenFade);
}

// Sets up every screen element for the level (slot 1, last to first).
void InitScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        g_screenElements[i]->vt->setUp(g_screenElements[i]);
    }
}

// Updates every screen element (slot 2, its slide in and out, last to first), then the screen
// fade with the live pad record or a blank one depending on the pad routing bit.
void UpdateScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        ScreenElement* element = g_screenElements[i];
        element->vt->updateSlide(element);
    }
    ScreenFade* fade = &g_screenFade;
    PadRecord* pad;
    if (g_padRouting & PAD_ROUTING_SCREENS) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    UpdateScreenFade(fade, pad);
}

// Hides every screen element (slot 16 with mode 0, last to first).
void HideScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        ScreenElement* element = g_screenElements[i];
        element->vt->setMode(element, SCREEN_ELEMENT_MODE_HIDDEN);
    }
}

// Resets every screen element (slot 5).
void ResetScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        element->vt->reset(element);
    }
}

// Lets each shown screen element that has a queueing slot (10) queue its draw;
// QueueScreenElementDraws calls it.
void QueueEachScreenElementDraw(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        if (element->mode != 0) {
            void (*queueDraw)(ScreenElement*) = element->vt->queueDraw;
            if (queueDraw != 0) {
                queueDraw(element);
            }
        }
    }
}

// Draws every shown screen element (slot 9), then the screen fade and the cycling glyph element
// over them.
void DrawScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        if (element->mode != 0) {
            element->vt->draw(element);
        }
    }
    DrawScreenFade(&g_screenFade);
    DrawCyclingGlyphElement(&g_cyclingGlyphElement);
}

// Sets up a screen element from its placement record number: slide times of 0.25, the default
// clock, its size, and its position at the hidden spot.
void InitScreenElement(ScreenElement* self, s32 index)
{
    self->place = &g_elementPlaces.e[index];
    self->outTime = 0.25f;
    self->inTime = 0.25f;
    self->clock = &g_elapsedTime;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    self->x = self->hiddenX;
    self->y = self->hiddenY;
}
