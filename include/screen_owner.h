// SPDX-License-Identifier: CC0-1.0
// Which part of the game draws to the screen (SetScreenOwner). They take turns.
#ifndef SCREEN_OWNER_H
#define SCREEN_OWNER_H

enum ScreenOwner {
    SCREEN_OWNER_NONE = 0,
    SCREEN_OWNER_STARTUP = 1,       // the start-up (RunStartupInitializers)
    SCREEN_OWNER_WORLD_LOAD = 2,    // the loading of a level
    SCREEN_OWNER_RENDER_FRAMES = 3, // the game's own frames
    SCREEN_OWNER_MOVIE = 4,
};

#endif
