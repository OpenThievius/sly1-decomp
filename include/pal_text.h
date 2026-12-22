// SPDX-License-Identifier: CC0-1.0
// The ids of PAL's text table. PAL's worlds each hold the game's text in one language, a table of
// 190 16-bit strings (LoadTextTable, world.cpp) that is the same in every world of a language;
// GetTextTableEntry gives a string by its id. A table that holds string pointers in US holds the
// ids instead, written as pointers ((const char*)PAL_TEXT_...). The strings quoted are English's.
#ifndef PAL_TEXT_H
#define PAL_TEXT_H

enum PalText {
    // The title screen's prompt.
    PAL_TEXT_PROMPT_NEW_GAME = 0x00,        // "Press START button for New Game"
    PAL_TEXT_PROMPT_RESUME_GAME = 0x01,     // "Press START button to Resume Game"
    PAL_TEXT_PROMPT_MENU = 0x03,            // "Press SELECT button for Menu"
    PAL_TEXT_NO_CONTROLLER = 0x04,          // "No Controller"
    PAL_TEXT_PROMPT_LANGUAGE = 0x05,        // Triangle's glyph, then ": Language"
    PAL_TEXT_GAME_TITLE = 0x0B,             // "Sly Raccoon"
    // The hideout's captions.
    PAL_TEXT_BENTLEY = 0x16,                // "Bentley": the movies' choice
    PAL_TEXT_START_MISSION = 0x17,          // "Press X to Start Mission!", X as its glyph
    PAL_TEXT_MURRAY = 0x18,                 // "Murray"
    // The level names, in the order of g_levelDefinitions (LevelDefinition::nameId): 0x19 "Splash" to 0x46
    // "A Strange Reunion".
    PAL_TEXT_LEVEL_NAMES = 0x19,
    // The Binocucom: the points of its compass, from north counterclockwise, and its two sticks.
    PAL_TEXT_COMPASS_N = 0x47,
    PAL_TEXT_COMPASS_NW = 0x48,
    PAL_TEXT_COMPASS_W = 0x49,
    PAL_TEXT_COMPASS_SW = 0x4A,
    PAL_TEXT_COMPASS_S = 0x4B,
    PAL_TEXT_COMPASS_SE = 0x4C,
    PAL_TEXT_COMPASS_E = 0x4D,
    PAL_TEXT_COMPASS_NE = 0x4E,
    PAL_TEXT_BINOCUCOM_MOVE = 0x4F,         // "Move"
    PAL_TEXT_BINOCUCOM_ZOOM = 0x50,         // "Zoom"
    // The pause menu's titles, by PauseMenuPage up to the language page's.
    PAL_TEXT_PAGE_TITLES = 0x53,
    // The pause menu's choices (PauseMenuChoice). A choice that shows a setting has two.
    PAL_TEXT_CHOICE_YES = 0x75,
    PAL_TEXT_CHOICE_NO = 0x76,
    PAL_TEXT_CHOICE_CONTINUE = 0x77,
    PAL_TEXT_CHOICE_RETURN_TO_GAME = 0x78,
    PAL_TEXT_CHOICE_VIEW_MAP = 0x79,
    PAL_TEXT_CHOICE_OPTIONS = 0x7A,
    PAL_TEXT_CHOICE_NEW_GAME = 0x7B,
    PAL_TEXT_CHOICE_LOAD_GAME = 0x7C,
    PAL_TEXT_CHOICE_SAVE_GAME = 0x7D,
    PAL_TEXT_CHOICE_CENTER_SCREEN = 0x7E,
    PAL_TEXT_CHOICE_BACK = 0x7F,
    PAL_TEXT_CHOICE_RESTART_RACE = 0x80,
    PAL_TEXT_CHOICE_RESTART_SPRINT = 0x81,
    PAL_TEXT_CHOICE_RESTART_LEVEL = 0x82,
    PAL_TEXT_CHOICE_EXIT_LEVEL = 0x83,
    PAL_TEXT_CHOICE_EXIT_TO_HIDEOUT = 0x84,
    PAL_TEXT_CHOICE_CONTROLS = 0x85,
    PAL_TEXT_NEW_GAME_SLOT = 0x86,          // "New Game", a free save slot's label where a game may start
    PAL_TEXT_EMPTY_SLOT = 0x87,             // "Empty", its label elsewhere
    PAL_TEXT_CHOICE_QUIT_GAME = 0x88,
    PAL_TEXT_CHOICE_SAVE_AND_QUIT = 0x89,
    PAL_TEXT_CHOICE_VIBRATIONS_ON = 0x8A,
    PAL_TEXT_CHOICE_VIBRATIONS_OFF = 0x8B,
    PAL_TEXT_CHOICE_MUSIC_ON = 0x8C,
    PAL_TEXT_CHOICE_MUSIC_OFF = 0x8D,
    PAL_TEXT_CHOICE_SPEAKERS_STEREO = 0x8E,
    PAL_TEXT_CHOICE_SPEAKERS_MONO = 0x8F,
    PAL_TEXT_CHOICE_LOOK_NORMAL = 0x90,     // the stick's up and down in the Binocucom
    PAL_TEXT_CHOICE_LOOK_INVERTED = 0x91,
    PAL_TEXT_CHOICE_TURRET_NORMAL = 0x92,
    PAL_TEXT_CHOICE_TURRET_INVERTED = 0x93,
    PAL_TEXT_CHOICE_JET_PACK_NORMAL = 0x94,
    PAL_TEXT_CHOICE_JET_PACK_INVERTED = 0x95,
    PAL_TEXT_LANGUAGE_NAMES = 0x96,         // "English", ..., "Korean", by PalLanguageId
    // The button hints of the save slots, each button as its glyph.
    PAL_TEXT_HINT_ERASE = 0x9D,             // "Square : Erase Game"
    PAL_TEXT_HINT_NEW = 0x9E,               // "Cross : New Game"
    PAL_TEXT_HINT_LOAD = 0x9F,              // "Cross : Load Game"
    PAL_TEXT_HINT_OVERWRITE = 0xA0,         // "Cross : Overwrite Game\nSquare : Erase Game"
    PAL_TEXT_HINT_SAVE = 0xA1,              // "Cross : Save Game"
    // The hints of the power-ups, by PowerUp: "Triangle: Dive" to "Triangle: Stun".
    PAL_TEXT_POWER_UP_LABELS = 0xA2,
    PAL_TEXT_SPRINT_BEGINNING = 0xA9,       // "Beginning Master Thief Sprint!"
    PAL_TEXT_COMMENTARY_PROMPT = 0xAA,      // "Press L for Bonus Commentary", L as its glyph
    PAL_TEXT_BEST_TIME = 0xAB,              // "Best time:"
    PAL_TEXT_LOCKED_MOVIE_TITLE = 0xAC,     // "???"
    // The movies' titles, by Movie (movie.h): 0xAD "The Secret Police File" to 0xBC "Credits".
    // PAL's MOVIE_COMMERCIALS_AND_OUTTAKES (0xB0) is "Tokyo Ending".
    PAL_TEXT_MOVIE_TITLES = 0xAD,
    // "Sly Raccoon has been compromised. Parts of the game may not operate correctly. This may be
    // caused by using an unauthorized boot-swap disk."
    PAL_TEXT_BOOT_SWAP_WARNING = 0xBD
};

#endif
