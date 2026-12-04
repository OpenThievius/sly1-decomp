// SPDX-License-Identifier: CC0-1.0
// The power-ups: the active Thievius Raccoonus moves Sly selects with L2 and R2 and uses with
// Triangle (player_mode.cpp). Written for this project from what retail's code does; the names
// are the labels the game shows for them (g_powerUpLabels).
#ifndef POWER_UP_H
#define POWER_UP_H

// g_selectedPowerUp, an index into g_powerUpRewards and g_powerUpLabels.
enum PowerUp {
    POWER_UP_NONE = -1,
    POWER_UP_DIVE = 0,      // "Dive"; with Dive Collection in the air
    POWER_UP_ROLL = 1,      // "Roll" (PLAYER_STATE_ROLL)
    POWER_UP_SLOW = 2,      // "Slow": the game at a quarter speed (g_slowTimeScale)
    POWER_UP_MINE = 3,      // "Mine": the explosive hat (PLAYER_STATE_MINE)
    POWER_UP_FAST = 4,      // "Fast": the game up to 1.5 times faster while Triangle is held (g_fastTimeScale)
    POWER_UP_DECOY = 5,     // "Decoy" (PLAYER_STATE_DECOY)
    POWER_UP_STUN = 6,      // "Stun" (PLAYER_STATE_STUN)
    POWER_UP_COUNT = 7,
};

// The player's states its power-ups put him in (Player::state, SetPlayerState). The others are
// still numbers.
enum PlayerPowerUpState {
    PLAYER_STATE_ROLL = 13,     // sub-state 0x37 on the ground, 0x36 in the air
    PLAYER_STATE_DECOY = 14,
    PLAYER_STATE_STUN = 15,
    PLAYER_STATE_MINE = 16,     // sub-state 0x39 to throw the hat, 0x3A to set it off
};

#endif
