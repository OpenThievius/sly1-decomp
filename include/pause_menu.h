// SPDX-License-Identifier: CC0-1.0
// The pause menu's screen element (PauseMenu: pause_menu.cpp). Its pages are in pause_menu_page.h.
#ifndef PAUSE_MENU_H
#define PAUSE_MENU_H

#include "pause_menu_page.h"
#include "screen_element.h"

struct StateWalker; // state_walker.h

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

#endif
