// SPDX-License-Identifier: CC0-1.0
// The vehicle contests that class 0x19, the path follower (switched_collider.h's PathFollower),
// drives: its kinds and modes, and the keys of the race's state walker, which the object of id
// RACE_GRAPH_ID holds (world.cpp, path_follower_helpers.cpp and pause_menu.cpp read it). Written for
// this project from what the game's code does.
#ifndef PATH_RACE_H
#define PATH_RACE_H

// PathFollower::kind.
enum PathFollowerKind {
    PATH_FOLLOWER_KIND_RACE = 0,    // a lap race: nitros, laps and places, Square spends a nitro
                                    // [inference: the Cooper Van's races, At the Dog Track and A
                                    // Desperate Race (LEVEL_KEY_RACE_A and _B in pause_menu.cpp)]
    PATH_FOLLOWER_KIND_TALLY = 1,   // a contest of two tallies: the first to g_pathFollowerTallyGoal (60)
                                    // wins, Square works the walker and lets it push every body again
                                    // [inference: Burning Rubber, the van's battering ram against the
                                    // fire slugs, first to 60 computers]
    PATH_FOLLOWER_KIND_PLAIN = 2    // neither: no captions, no progress
};

// PathFollower::mode.
enum PathFollowerMode {
    PATH_FOLLOWER_MODE_IDLE = 0,    // stands still
    PATH_FOLLOWER_MODE_PATH = 1,    // follows its path by itself
    PATH_FOLLOWER_MODE_PAD = 2      // driven by the player's pad
};

// The id of the state graph whose walker runs the race.
#define RACE_GRAPH_ID 0x42C

// The keys of the race's walker.
enum RaceWalkerKey {
    RACE_KEY_START = 0x42E,         // before the race is on: "Restart Race" sends the walker back here [inference]
    RACE_KEY_RACING = 0x42F,        // the race is on
    RACE_KEY_RIVAL_FINISHED = 0x430, // a rival finished first, the player still drives
    RACE_KEY_LOST = 0x431,          // the player lost
    RACE_KEY_WON = 0x432,           // the player won
    RACE_KEY_RETRY = 0x434,         // "Try again?" answered Yes (ActivatePauseMenuSelection)
    RACE_KEY_GIVE_UP = 0x435        // "Try again?" answered No
};

#endif
