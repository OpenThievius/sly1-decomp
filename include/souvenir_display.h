// SPDX-License-Identifier: CC0-1.0
// The souvenirs of an episode in the hideout (SouvenirDisplay, class CLASS_SOUVENIR_DISPLAY), a
// placed object with nine objects of its own: one for each of the episode's levels, shown once the
// level is done, and the last for its boss.
#ifndef SOUVENIR_DISPLAY_H
#define SOUVENIR_DISPLAY_H

#include "placed_object.h"
#include "game_progress.h"     // EPISODE_LEVEL_COUNT

struct SouvenirDisplay : PlacedObject {
    BaseObject* souvenirs[EPISODE_LEVEL_COUNT]; // by level index (StartSouvenirDisplay)
};

typedef char check_SouvenirDisplay[sizeof(SouvenirDisplay) == 0x300 ? 1 : -1];

#endif
