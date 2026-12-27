// SPDX-License-Identifier: CC0-1.0
// The pages of the pause menu: the rows of g_pauseMenuPages (pause_menu.cpp), named after their titles.
// PAL has the same pages, translated, and two of its own.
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
    PAUSE_MENU_PAGE_CARD_REMOVED = 21,          // "The Memory Card (PS2) ... was removed. Auto-save has been
                                                // disabled ..."
    PAUSE_MENU_PAGE_DISC_REMOVED = 22,          // "The disc was removed ..."
    PAUSE_MENU_PAGE_OPTIONS = 23,               // "Options"
    PAUSE_MENU_PAGE_SCREEN_POSITION = 24,       // "Cancel / Move / Accept": moves the picture
    PAUSE_MENU_PAGE_RACE_TRY_AGAIN = 25,        // "Try again?", with the answer sent to a race's state walker
    PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN = 26,    // "Try again?", after which the level restarts or is left
    PAUSE_MENU_PAGE_SPRINT_BEATEN = 27,         // "CONGRATULATIONS! You have beaten the Master Thief Sprint! ..."
    PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED = 28,   // "TIME EXPIRED ... retry the Master Thief Sprint?"
    PAUSE_MENU_PAGE_SPRINT_NEW_BEST = 29,       // "CONGRATULATIONS! You beat your best Master Thief Sprint time! ..."
    PAUSE_MENU_PAGE_SPRINT_NOT_BEST = 30,       // "You didn't beat your best Master Thief Sprint time ..."
    PAUSE_MENU_PAGE_CONTROLS = 31,              // "Controls"
    PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE = 32, // "Please insert a Memory Card (PS2) ... that contains a Sly
                                                // Cooper Save File"
#ifdef VERSION_EU
    PAUSE_MENU_PAGE_LANGUAGE = 33,              // "Language..."
    PAUSE_MENU_PAGE_BOOT_SWAP_WARNING = 34,     // "Sly Raccoon has been compromised. ... an unauthorized
                                                // boot-swap disk."
#endif
};

// The layers of the menu's pages: the highest one with a page shows it.
enum PauseMenuLayer {
    PAUSE_MENU_LAYER_MENU = 0,          // the menu's own pages
    PAUSE_MENU_LAYER_CARD_DIALOG = 1,   // memory card questions and notices over them
    PAUSE_MENU_LAYER_DISC_ERROR = 2,    // the disc was removed, over everything
    PAUSE_MENU_LAYER_COUNT = 3,
};

// The size of a choice label that changes (g_saveSlotLabel0 and those after it), its ending 0 included.
#define MENU_LABEL_CAPACITY 64

#endif
