// SPDX-License-Identifier: CC0-1.0
// The pages of the pause menu: indexes into g_pauseMenuPages (pause_menu.cpp), named after each
// page's title in US's table. SetPauseMenuLayerPage takes one, or PAUSE_MENU_PAGE_NONE to close
// a layer. Written for this project from the game's data (docs/NAMING.md).
//
// PAL's titles are not in its executable: its table holds text ids, page n's title being text
// PAL_TEXT_PAGE_TITLES + n of the text table each PAL world holds (pal_text.h). Read from PAL's
// disc, those strings are the same messages as US's titles (with the game's PAL name, and
// "console" for "system"), so the shared numbers name the same pages in both versions. PAL has two pages more (its table has 35 rows).
#ifndef PAUSE_MENU_PAGE_H
#define PAUSE_MENU_PAGE_H

enum PauseMenuPage {
    PAUSE_MENU_PAGE_NONE = -1,
    PAUSE_MENU_PAGE_PAUSED = 0,                 // "Paused"
    PAUSE_MENU_PAGE_GAME_OVER = 1,              // "Game Over. Try again?"
    PAUSE_MENU_PAGE_CONFIRM_QUIT = 2,           // "Really Quit?"
    PAUSE_MENU_PAGE_NO_MEMORY_CARD = 3,         // "There is no Memory Card (PS2) inserted ..."
    PAUSE_MENU_PAGE_CARD_UNFORMATTED = 4,       // "The Memory Card (PS2) ... is unformatted ..."
    PAUSE_MENU_PAGE_FORMATTING = 5,             // "Formatting the Memory Card (PS2) ..."
    PAUSE_MENU_PAGE_FORMAT_FAILED = 6,          // "An error occurred while formatting ..."
    PAUSE_MENU_PAGE_NO_SAVE_FILE = 7,           // "No Sly Cooper Save File on the Memory Card ..."
    PAUSE_MENU_PAGE_CREATING_SAVE_FILE = 8,     // "Creating the Sly Cooper Save File ..."
    PAUSE_MENU_PAGE_CREATE_FAILED = 9,          // "An error occurred while creating the ... Save File ..."
    PAUSE_MENU_PAGE_CARD_FULL = 10,             // "... does not have enough free space ..."
    PAUSE_MENU_PAGE_SAVE_GAME = 11,             // "Save Game"
    PAUSE_MENU_PAGE_SAVING = 12,                // "Saving..."
    PAUSE_MENU_PAGE_GAME_SAVED = 13,            // "Game Saved"
    PAUSE_MENU_PAGE_CONFIRM_OVERWRITE = 14,     // "Do you want to overwrite this game?"
    PAUSE_MENU_PAGE_SAVE_FAILED = 15,           // "An error occurred while writing to the ... Save File ..."
    PAUSE_MENU_PAGE_NEW_GAME = 16,              // "New Game"
    PAUSE_MENU_PAGE_LOAD_GAME = 17,             // "Load Game"
    PAUSE_MENU_PAGE_CONFIRM_ERASE = 18,         // "Do you want to erase this game?"
    PAUSE_MENU_PAGE_ERASING = 19,               // "Erasing..."
    PAUSE_MENU_PAGE_AUTOSAVE_NOTICE = 20,       // "When the following icon appears, your progress is being saved ..."
    PAUSE_MENU_PAGE_CARD_REMOVED = 21,          // "The Memory Card (PS2) ... was removed. Auto-save has been disabled ..."
    PAUSE_MENU_PAGE_DISC_REMOVED = 22,          // "The disc was removed ..."
    PAUSE_MENU_PAGE_OPTIONS = 23,               // "Options"
    PAUSE_MENU_PAGE_SCREEN_POSITION = 24,       // "Cancel / Move / Accept": moves the picture (UpdatePauseMenu)
    PAUSE_MENU_PAGE_RACE_TRY_AGAIN = 25,        // "Try again?": the answer sends the page's walker (PauseMenu::walker) to
                                                // RACE_KEY_RETRY or RACE_KEY_GIVE_UP (0x434, 0x435), the keys after those of
                                                // the race graph 0x42C's walker (ActivatePauseMenuSelection). Opened by a
                                                // script passing that walker (ShowPauseMenuPageWith) [inference]; the
                                                // walker runs the tally contests too, so "race" may be narrow [inference]
    PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN = 26,    // "Try again?": the one HackingAvatar and ChestHuntManager open in their state 4;
                                                // Yes restarts the level, No leaves it
    PAUSE_MENU_PAGE_SPRINT_BEATEN = 27,         // "CONGRATULATIONS! You have beaten the Master Thief Sprint! ..."
    PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED = 28,   // "TIME EXPIRED ... retry the Master Thief Sprint?"
    PAUSE_MENU_PAGE_SPRINT_NEW_BEST = 29,       // "CONGRATULATIONS! You beat your best Master Thief Sprint time! ..."
    PAUSE_MENU_PAGE_SPRINT_NOT_BEST = 30,       // "You didn't beat your best Master Thief Sprint time ..."
    PAUSE_MENU_PAGE_CONTROLS = 31,              // "Controls"
    PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE = 32, // "Please insert a Memory Card (PS2) ... that contains a Sly Cooper Save File"
#ifdef VERSION_EU
    PAUSE_MENU_PAGE_LANGUAGE = 33,              // PAL's own, "Language...": the languages on offer, then "Back" (BuildPauseMenuPage)
    PAUSE_MENU_PAGE_BOOT_SWAP_WARNING = 34,     // PAL's own: "Sly Raccoon has been compromised. ... an unauthorized boot-swap disk."
                                                // No PAL code opens it by this number; scripts open pages by
                                                // number through ShowPauseMenuPageWith [inference]
#endif
};

// The menu's layers of pages (PauseMenu::want, SetPauseMenuLayerPage): the highest layer asking for
// a page shows it.
enum PauseMenuLayer {
    PAUSE_MENU_LAYER_MENU = 0,          // the menu's own pages
    PAUSE_MENU_LAYER_CARD_DIALOG = 1,   // memory card questions and notices over them
    PAUSE_MENU_LAYER_DISC_ERROR = 2,    // the disc-removed page over everything (StepDiscSectorCheck)
    PAUSE_MENU_LAYER_COUNT = 3,
};

#endif
