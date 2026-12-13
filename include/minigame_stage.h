// SPDX-License-Identifier: CC0-1.0
// The stages of two minigames: keys of the state walkers their levels give them (StateWalker),
// which their code steps and tests. Written for this project from what the game's code does.
#ifndef MINIGAME_STAGE_H
#define MINIGAME_STAGE_H

// The chicken hunt of Down Home Cooking (ChickenHuntManager::stageWalker). Key 0x3FC is not in the
// code.
enum ChickenHuntStage {
    CHICKEN_HUNT_STAGE_START = 0x3FB,       // the walker's first key
    CHICKEN_HUNT_STAGE_PLAYING = 0x3FD,     // the timer and the count shown; chickens and roosters released
    CHICKEN_HUNT_STAGE_WON = 0x3FE,         // the count reached its goal (CountWhackedChicken)
    CHICKEN_HUNT_STAGE_TIMED_OUT = 0x3FF,   // the time ran out first (EndChickenHuntOnTimeout)
};

// Piranha Lake (SwampSkiff::stageWalker, whose first key the level gives).
enum SwampSkiffStage {
    SWAMP_SKIFF_STAGE_PLAYING = 0x3F3,
    SWAMP_SKIFF_STAGE_WON = 0x3F4,          // every torch lit [inference: the count reached its limit]
    SWAMP_SKIFF_STAGE_TIMED_OUT = 0x3F5,    // the time ran out first (EndSwampSkiffOnTimeout)
};

#endif
