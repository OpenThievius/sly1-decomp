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
