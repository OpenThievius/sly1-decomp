// SPDX-License-Identifier: CC0-1.0
// The vehicle contests that the path follower (switched_collider.h's PathFollower),
// drives: its kinds and modes, and the keys of the race's state walker, which the object of id
// RACE_GRAPH_ID holds (world.cpp, path_follower_helpers.cpp and pause_menu.cpp read it).
#ifndef PATH_RACE_H
#define PATH_RACE_H
#include "level_ids.h"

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

// The race's progress: three markers a lap, each worth a tenth (UpdatePathFollowerPace,
// path_follower_helpers.cpp's assist).
#define RACE_MARKERS_PER_LAP 3
#define RACE_PROGRESS_PER_MARKER 0.1f

// PathFollower::mode.
enum PathFollowerMode {
    PATH_FOLLOWER_MODE_IDLE = 0,    // stands still
    PATH_FOLLOWER_MODE_PATH = 1,    // follows its path by itself
    PATH_FOLLOWER_MODE_PAD = 2      // driven by the player's pad
};

#endif
