// SPDX-License-Identifier: CC0-1.0
// The screen elements as a set (g_screenElements): the objects, where each goes on the screen, and
// the passes over all of them: installation at start-up, set-up for a level, update, draw and reset.
#include "common.h"
#include "aim_reticle.h"
#include "binocucom.h"
#include "hideout.h"
#include "opening_credits.h"
#include "pause_menu.h"
#include "portrait_window.h"
#include "screen_element.h"
#include "sprint_caption.h"
#include "warp_page.h"
#include "game_clock.h"
#include "pad_record.h"
#include "screen_fade.h"
#include "functions/screen_element.h"
#include "functions/screen_fade.h"
#include "functions/class_descriptors.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/pad_input.h"
#include "functions/screen_element_set.h"

// The elements' margin from the screen's top or bottom edge, or from the element they are anchored
// to, and the saving icon's from the bottom edge.
#ifdef VERSION_EU
#define ELEMENT_MARGIN_Y 14.0f
#define SAVING_ICON_MARGIN_Y 7.0f
#else
#define ELEMENT_MARGIN_Y 20.0f
#define SAVING_ICON_MARGIN_Y 20.0f
#endif
// Where each element goes, by ScreenElementIndex. Along the top: the coins at the left with the race's
// lap and the hacking hits below them, the lives in the middle with the nitros below them, and the
// clue bottles at the right with the keys and then the chests, the race's place or the security
// codes below them. The boss gauge or the skiff's piranhas are at the left; the timer is at the bottom left
// with the sprint's caption above it, the places' names at the bottom right.
ElementPlace g_elementPlaces[SCREEN_ELEMENT_COUNT] = {
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // LETTERBOX
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // BINOCUCOM
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // AIM_RETICLE
    { 0.0f,   ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // LIVES
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // CLUE_BOTTLES
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_CLUE_BOTTLES,    ELEMENT_RELATION_BELOW },  // KEYS
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // COINS
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_KEYS,            ELEMENT_RELATION_BELOW },  // CHEST_COUNT
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MINIGAME_COUNT
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_COINS,           ELEMENT_RELATION_BELOW },  // RACE_LAP
    { 0.0f,   ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_LIVES,           ELEMENT_RELATION_BELOW },  // NITRO_COUNT
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_KEYS,            ELEMENT_RELATION_BELOW },  // RACE_PLACE
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_KEYS,            ELEMENT_RELATION_BELOW },  // HACKING_CODES
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_COINS,           ELEMENT_RELATION_BELOW },  // HACKING_HITS
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // BOSS_GAUGE
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // PIRANHA_COUNT
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // TIMER
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_TIMER,           ELEMENT_RELATION_ABOVE },  // SPRINT_CAPTION
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // BUTTON_HINT
    { -18.0f, -ELEMENT_MARGIN_Y,     SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // SLIDING_CAPTION
    { -18.0f, -ELEMENT_MARGIN_Y,     SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_SLIDING_CAPTION, ELEMENT_RELATION_ABOVE },  // LOCATION_CAPTION
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_BUTTON_HINT,     ELEMENT_RELATION_ABOVE },  // REPLAY_PROMPT
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // WARP_MENU
    { 0.0f,   -2 * ELEMENT_MARGIN_Y, SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // HIDEOUT_CAPTION
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MOVIE_SELECTOR
    { 0.0f,   0.0f,                  SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // PAUSE_MENU
    { 1.0f,   -ELEMENT_MARGIN_Y,     SCREEN_EDGE_LEFT,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // LEFT_PORTRAIT
    { -1.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_RIGHT,  SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // RIGHT_PORTRAIT
    { -18.0f, ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // VAN_TALLY
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // FIRE_SLUG_TALLY
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // TITLE
    { -18.0f, -ELEMENT_MARGIN_Y,     SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // TITLE_PROMPT
    { 18.0f,  ELEMENT_MARGIN_Y,      SCREEN_EDGE_NONE,   SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // OPENING_CREDITS
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MZ_RUBY_CALL
    { 18.0f,  -ELEMENT_MARGIN_Y,     SCREEN_EDGE_TOP,    SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // MZ_RUBY_RESPONSE
    { 18.0f,  -SAVING_ICON_MARGIN_Y, SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // SAVING_ICON
    { 0.0f,   -ELEMENT_MARGIN_Y,     SCREEN_EDGE_BOTTOM, SCREEN_ELEMENT_NONE,            ELEMENT_RELATION_NONE  },  // COMPLETION_PERCENT
};

// The elements. InstallScreenElements installs their methods.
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
BossGauge g_bossGauge;
CounterCaption g_piranhaCountCaption;
TimerElement g_timerElement;
SprintCaption g_sprintCaption;
FramedCaption g_buttonHintElement;
SlidingCaption g_slidingCaption;
LocationCaption g_locationCaption;
ReplayPromptElement g_replayPromptElement;
WarpMenu g_warpMenu;
HideoutCaption g_hideoutCaptionText;
MovieSelector g_movieSelector;
PauseMenu g_pauseMenuElement;
BinocucomScreen g_binocucomScreen;
AimReticle g_aimReticle;
PortraitWindow g_leftPortrait;
PortraitWindow g_rightPortrait;
LetterboxElement g_letterboxElement;
CounterCaption g_vanTallyCaption;
CounterCaption g_fireSlugTallyCaption;
TitleElement g_titleElement;
TitlePromptElement g_titlePromptElement;
OpeningCredits g_openingCredits;
BeatGlyphElement g_mzRubyCallGlyphElement;
BeatGlyphElement g_mzRubyResponseGlyphElement;
SavingIconElement g_savingIconElement;
CounterCaption g_completionPercentCaption;

// Installs each element's methods, initializes the elements, last to first, and resets the screen
// fade. Runs once at start-up.
void InstallScreenElements(void)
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
    g_bossGauge.vt = &g_bossGaugeMethods;
    g_piranhaCountCaption.vt = &g_piranhaCountCaptionMethods;
    g_timerElement.vt = &g_timerElementMethods;
    g_sprintCaption.vt = &g_sprintCaptionMethods;
    g_buttonHintElement.vt = &g_framedCaptionMethods;
    g_slidingCaption.vt = &g_slidingCaptionMethods;
    g_locationCaption.vt = &g_locationCaptionMethods;
    g_replayPromptElement.vt = &g_replayPromptElementMethods;
    g_warpMenu.vt = &g_warpMenuMethods;
    g_hideoutCaptionText.vt = &g_hideoutCaptionMethods;
    g_movieSelector.vt = &g_movieSelectorMethods;
    g_pauseMenuElement.vt = &g_pauseMenuElementMethods;
    g_binocucomScreen.vt = &g_binocucomScreenMethods;
    g_aimReticle.vt = &g_aimReticleMethods;
    g_leftPortrait.vt = &g_portraitWindowMethods;
    g_rightPortrait.vt = &g_portraitWindowMethods;
    g_vanTallyCaption.vt = &g_vanTallyCaptionMethods;
    g_fireSlugTallyCaption.vt = &g_fireSlugTallyCaptionMethods;
    g_titleElement.vt = &g_titleElementMethods;
    g_titlePromptElement.vt = &g_titlePromptElementMethods;
    g_letterboxElement.vt = &g_letterboxElementMethods;
    g_openingCredits.vt = &g_openingCreditsMethods;
    g_mzRubyCallGlyphElement.vt = &g_beatGlyphElementMethods;
    g_mzRubyResponseGlyphElement.vt = &g_beatGlyphElementMethods;
    g_savingIconElement.vt = &g_savingIconElementMethods;
    g_completionPercentCaption.vt = &g_completionPercentCaptionMethods;
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        g_screenElements[i]->vt->init(g_screenElements[i], i);
    }
    ResetScreenFade(&g_screenFade);
}

// Sets up every screen element for the level, last to first.
void SetUpScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        g_screenElements[i]->vt->setUp(g_screenElements[i]);
    }
}

// Updates every screen element, last to first, then the screen fade, which gets a blank pad while the
// screens may not read the real one.
void UpdateScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        ScreenElement* element = g_screenElements[i];
        element->vt->updateSlide(element);
    }
    UpdateScreenFade(&g_screenFade, (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord);
}

// Hides every screen element at once, last to first.
void HideScreenElements(void)
{
    for (s32 i = SCREEN_ELEMENT_COUNT - 1; i >= 0; i--) {
        ScreenElement* element = g_screenElements[i];
        element->vt->setMode(element, SCREEN_ELEMENT_MODE_HIDDEN);
    }
}

// Resets every screen element.
void ResetScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        element->vt->reset(element);
    }
}

// Lets each element on screen that draws with the world queue its draw (the portrait windows).
void QueueEachScreenElementDraw(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        if (element->mode != SCREEN_ELEMENT_MODE_HIDDEN && element->vt->queueDraw) {
            element->vt->queueDraw(element);
        }
    }
}

// Draws every element on screen, then the screen fade and the saving icon over them.
void DrawScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        ScreenElement* element = g_screenElements[i];
        if (element->mode != SCREEN_ELEMENT_MODE_HIDDEN) {
            element->vt->draw(element);
        }
    }
    DrawScreenFade(&g_screenFade);
    DrawSavingIconElement(&g_savingIconElement);
}

// Initializes a screen element: it is hidden, slides in and out in a quarter of a second and runs on the
// elapsed clock.
void InitScreenElement(ScreenElement* self, s32 index)
{
    self->place = &g_elementPlaces[index];
    self->outTime = 0.25f;
    self->inTime = 0.25f;
    self->clock = &g_gameClock.elapsed;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    self->x = self->hiddenX;
    self->y = self->hiddenY;
}
