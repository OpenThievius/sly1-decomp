// SPDX-License-Identifier: CC0-1.0
// The power-ups: the moves from the pages of the Thievius Raccoonus that Sly selects with L2 and R2 and
// uses with Triangle.
#ifndef POWER_UP_H
#define POWER_UP_H

enum PowerUp {
    POWER_UP_NONE = -1,
    POWER_UP_DIVE = 0,
    POWER_UP_ROLL = 1,
    POWER_UP_SLOW = 2,      // slow motion
    POWER_UP_MINE = 3,      // the explosive hat
    POWER_UP_FAST = 4,      // the game runs faster while Triangle is held
    POWER_UP_DECOY = 5,
    POWER_UP_STUN = 6,      // every guard stands still
    POWER_UP_COUNT = 7,
};

#endif
