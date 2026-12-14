// SPDX-License-Identifier: CC0-1.0
// The ids of PAL's text table that PAL's code names. PAL keeps none of the game's text in its
// executable: every world it loads holds a table of 190 16-bit strings in its language
// (LoadTextTable, world.cpp), the same in every world of a language, and the code names a string
// by its index (GetTextTableEntry). A table where US holds a string pointer holds the id instead,
// written as a pointer ((const char*)PAL_TEXT_...). Each name follows the English table's string,
// read from the worlds on PAL's own disc (docs/DISC.md, "PAL"); the strings quoted are that
// table's. Only PAL's own definitions use it. Written for this project.
#ifndef PAL_TEXT_H
#define PAL_TEXT_H

enum PalText {
    // The title screen's prompt (RebuildPromptWideText, g_promptTexts). Text 2, "Press L3 for
    // Menu", is in every table but no code names it.
    PAL_TEXT_PROMPT_NEW_GAME = 0x00,        // "Press START button for New Game"
    PAL_TEXT_PROMPT_RESUME_GAME = 0x01,     // "Press START button to Resume Game"
    PAL_TEXT_PROMPT_MENU = 0x03,            // "Press SELECT button for Menu"
    PAL_TEXT_NO_CONTROLLER = 0x04,          // "No Controller"
    PAL_TEXT_PROMPT_LANGUAGE = 0x05,        // Triangle's glyph, then ": Language"
    PAL_TEXT_GAME_TITLE = 0x0B,             // "Sly Raccoon" (InitTitleElement, with no logo)
    // The hideout's captions (ShowHideoutCaptions).
    PAL_TEXT_BENTLEY = 0x16,                // "Bentley": the movies' choice
    PAL_TEXT_START_MISSION = 0x17,          // "Press X to Start Mission!", X as its glyph
    PAL_TEXT_MURRAY = 0x18,                 // "Murray"
    // The level names, in the order of g_levelInfos (LevelInfo::nameId, GetLevelName): 0x19
    // "Splash" to 0x46 "A Strange Reunion".
    PAL_TEXT_LEVEL_NAMES = 0x19,
    // The compass points of the Binocucom, from north counterclockwise (g_binocucomCompassPoints).
    PAL_TEXT_COMPASS_N = 0x47,
    PAL_TEXT_COMPASS_NW = 0x48,
    PAL_TEXT_COMPASS_W = 0x49,
    PAL_TEXT_COMPASS_SW = 0x4A,
    PAL_TEXT_COMPASS_S = 0x4B,
    PAL_TEXT_COMPASS_SE = 0x4C,
    PAL_TEXT_COMPASS_E = 0x4D,
    PAL_TEXT_COMPASS_NE = 0x4E,
    PAL_TEXT_BINOCUCOM_MOVE = 0x4F,         // "Move" (DrawBinocucomZoomGaugeAndLabels)
    PAL_TEXT_BINOCUCOM_ZOOM = 0x50,         // "Zoom"
    // The pause menu's page titles, page n's being 0x53 + n up to the language page's
    // (g_pauseMenuPages): the same messages as US's titles, with the game's PAL name "Sly Raccoon"
    // for "Sly Cooper" and "console" for "system", then "Language..." for page 33.
    PAL_TEXT_PAGE_TITLES = 0x53,
    // The pause menu's choice labels, 0x75 to 0x9C (g_choiceTextIds), among them the free save
    // slot's two labels and the names of the languages, one per language id (pal_language.h).
    PAL_TEXT_NEW_GAME_SLOT = 0x86,          // "New Game"
    PAL_TEXT_EMPTY_SLOT = 0x87,             // "Empty"
    PAL_TEXT_LANGUAGE_NAMES = 0x96,         // "English", ..., "Korean", by PalLanguageId
    // The button hints of the save pages (UpdatePauseMenu), each button as its glyph.
    PAL_TEXT_HINT_ERASE = 0x9D,             // "Square : Erase Game"
    PAL_TEXT_HINT_NEW = 0x9E,               // "Cross : New Game"
    PAL_TEXT_HINT_LOAD = 0x9F,              // "Cross : Load Game"
    PAL_TEXT_HINT_OVERWRITE = 0xA0,         // "Cross : Overwrite Game\nSquare : Erase Game"
    PAL_TEXT_HINT_SAVE = 0xA1,              // "Cross : Save Game"
    // The power-ups' hints, Triangle's glyph and the move, by PowerUp (g_powerUpLabels).
    PAL_TEXT_POWER_UP_LABELS = 0xA2,        // "Triangle: Dive" to "Triangle: Stun"
    PAL_TEXT_SPRINT_BEGINNING = 0xA9,       // "Beginning Master Thief Sprint!"
    PAL_TEXT_COMMENTARY_PROMPT = 0xAA,      // "Press L for Bonus Commentary", L as its glyph
    PAL_TEXT_BEST_TIME = 0xAB,              // "Best time:"
    PAL_TEXT_LOCKED_MOVIE_TITLE = 0xAC,     // "???": a locked movie's title (DrawMovieSelector)
    // The movies' titles, by Movie (movie.h, g_movieTitles): 0xAD "The Secret Police File" to
    // 0xBC "Credits". PAL's title of MOVIE_COMMERCIALS_AND_OUTTAKES (0xB0) is "Tokyo Ending".
    // An episode's title is its first movie's (g_episodeTitles).
    PAL_TEXT_MOVIE_TITLES = 0xAD,
    // The title of PAL's pause menu page 34: "Sly Raccoon has been compromised. Parts of the game
    // may not operate correctly. This may be caused by using an unauthorized boot-swap disk."
    PAL_TEXT_BOOT_SWAP_WARNING = 0xBD
};

#endif
