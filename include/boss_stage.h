// SPDX-License-Identifier: CC0-1.0
// The stages of two boss fights: keys of the state walkers their levels give them (StateWalker),
// which the bosses' code steps and tests. Written for this project from what retail's code does;
// the phases follow the fights as the game plays them.
#ifndef BOSS_STAGE_H
#define BOSS_STAGE_H

// Sir Raleigh (RaleighBoss::phase): he bounces after Sly over a ring of six platforms (bouncesLeft)
// and can be hit once he deflates; each hit (AGENT_STATE_HURT) moves to the next phase.
enum RaleighPhase {
    RALEIGH_PHASE_INTRO = 0x2D7,        // the walker's first key
    RALEIGH_PHASE_1 = 0x2D8,            // every platform raised
    RALEIGH_PHASE_2 = 0x2D9,            // every platform sunk but the one nearest Sly
    RALEIGH_PHASE_3 = 0x2DA,            // each platform he lands on sinks a little later; landings count his bounces
    RALEIGH_PHASE_4 = 0x2DB,            // every platform sunk but Sly's; the only phase he attacks in (his tongue spin)
    RALEIGH_PHASE_AFTER_LAST_HIT = 0x2DC,
    RALEIGH_PHASE_DEFEATED = 0x2DD,
};

// The keys Sir Raleigh gives each platform's state walker.
enum RaleighPlatformState {
    RALEIGH_PLATFORM_RAISED = 0x2DE,
    RALEIGH_PLATFORM_SUNK = 0x2DF,
    RALEIGH_PLATFORM_SINKING = 0x2E0,   // landed on in RALEIGH_PHASE_3 [inference: it lights up, then sinks]
};

// Muggshot (MuggshotBoss::walker's key): he fights from three places in turn and retreats after
// each hit (g_muggshotBossRetreatStages).
enum MuggshotStage {
    MUGGSHOT_STAGE_START = 0x438,       // stays at home; idle while his squad is calm
    MUGGSHOT_STAGE_WAITING = 0x439,     // stays at home (role not shown)
    MUGGSHOT_STAGE_FIGHT_1 = 0x43A,     // fires when he has a clear line to Sly
    MUGGSHOT_STAGE_RETREAT_1 = 0x43B,
    MUGGSHOT_STAGE_FIGHT_2 = 0x43C,     // the same
    MUGGSHOT_STAGE_RETREAT_2 = 0x43D,
    MUGGSHOT_STAGE_FIGHT_3 = 0x43E,     // fires with no line test, aiming higher
    MUGGSHOT_STAGE_DEFEATED = 0x43F,
};

#endif
