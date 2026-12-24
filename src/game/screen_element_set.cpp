// SPDX-License-Identifier: CC0-1.0
// The screen elements as a set (g_screenElements): the passes over all of them, installation at start-up,
// set-up for a level, update, draw and reset.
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

// Gives an element the methods of its kind.
static inline void InstallMethods(ScreenElement* element, const ScreenElementMethods* methods)
{
    element->vt = methods;
}

// Installs each element's methods, initializes the elements, last to first, and resets the screen
// fade. Runs once at start-up.
void InstallScreenElements(void)
{
    InstallMethods(&g_livesCaption, &g_livesCaptionMethods);
    InstallMethods(&g_clueBottleCaption, &g_clueBottleCaptionMethods);
    InstallMethods(&g_keyCountCaption, &g_keyCountCaptionMethods);
    InstallMethods(&g_coinCountCaption, &g_coinCountCaptionMethods);
    InstallMethods(&g_chestCountCaption, &g_chestCountCaptionMethods);
    InstallMethods(&g_minigameCountCaption, &g_minigameCountCaptionMethods);
    InstallMethods(&g_raceLapCaption, &g_raceLapCaptionMethods);
    InstallMethods(&g_nitroCountCaption, &g_nitroCountCaptionMethods);
    InstallMethods(&g_racePlaceCaption, &g_racePlaceCaptionMethods);
    InstallMethods(&g_hackingCodeCaption, &g_hackingCodeCaptionMethods);
    InstallMethods(&g_hackingHitsCaption, &g_hackingHitsCaptionMethods);
    InstallMethods(&g_bossGauge, &g_bossGaugeMethods);
    InstallMethods(&g_piranhaCountCaption, &g_piranhaCountCaptionMethods);
    InstallMethods(&g_timerElement, &g_timerElementMethods);
    InstallMethods(&g_sprintCaption, &g_sprintCaptionMethods);
    InstallMethods(&g_buttonHintElement, &g_framedCaptionMethods);
    InstallMethods(&g_slidingCaption, &g_slidingCaptionMethods);
    InstallMethods(&g_locationCaption, &g_locationCaptionMethods);
    InstallMethods(&g_replayPromptElement, &g_replayPromptElementMethods);
    InstallMethods(&g_warpMenu, &g_warpMenuMethods);
    InstallMethods(&g_hideoutCaptionText, &g_hideoutCaptionMethods);
    InstallMethods(&g_movieSelector, &g_movieSelectorMethods);
    InstallMethods(&g_pauseMenuElement, &g_pauseMenuElementMethods);
    InstallMethods(&g_binocucomScreen, &g_binocucomScreenMethods);
    InstallMethods(&g_aimReticle, &g_aimReticleMethods);
    InstallMethods(&g_leftPortrait, &g_portraitWindowMethods);
    InstallMethods(&g_rightPortrait, &g_portraitWindowMethods);
    InstallMethods(&g_vanTallyCaption, &g_vanTallyCaptionMethods);
    InstallMethods(&g_fireSlugTallyCaption, &g_fireSlugTallyCaptionMethods);
    InstallMethods(&g_titleElement, &g_titleElementMethods);
    InstallMethods(&g_titlePromptElement, &g_titlePromptElementMethods);
    InstallMethods(&g_letterboxElement, &g_letterboxElementMethods);
    InstallMethods(&g_openingCredits, &g_openingCreditsMethods);
    InstallMethods(&g_mzRubyCallGlyphElement, &g_beatGlyphElementMethods);
    InstallMethods(&g_mzRubyResponseGlyphElement, &g_beatGlyphElementMethods);
    InstallMethods(&g_savingIconElement, &g_savingIconElementMethods);
    InstallMethods(&g_completionPercentCaption, &g_completionPercentCaptionMethods);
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
