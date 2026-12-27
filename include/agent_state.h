// SPDX-License-Identifier: CC0-1.0
// The states of the guards (ChooseAgentState) and of their squads (ChooseGuardSquadState). A squad's state
// follows from whether any of its guards sees the target, and a guard's from its squad's.
#ifndef AGENT_STATE_H
#define AGENT_STATE_H

// Agent::state.
enum AgentState {
    AGENT_STATE_NONE = -1,          // before the first state
    AGENT_STATE_DECIDE = 0,         // left at once for the state that suits the squad's
    AGENT_STATE_PATROL = 1,         // walks after its patrol clip
    AGENT_STATE_IDLE = 2,           // has no patrol clip, or waits where its patrol pauses
    AGENT_STATE_PATROL_ACTION = 3,  // acts at a patrol stop
    AGENT_STATE_RETURN = 4,         // goes back to its patrol, or to where it started without one
    AGENT_STATE_GO_TO_SEARCH = 5,   // goes to its search spot
    AGENT_STATE_SEARCH = 6,         // looks around there
    AGENT_STATE_NOTICE = 7,         // has just noticed the target
    AGENT_STATE_LOSE_TARGET = 8,    // gives the chase up
    AGENT_STATE_GIVE_UP_SEARCH = 9, // gives the search up
    AGENT_STATE_TAUNT = 10,         // gloats over a hit on the target
    AGENT_STATE_DEFEATED = 11,      // drops its coins, fades out and stays gone
    AGENT_STATE_CHASE = 12,         // runs at the target
    AGENT_STATE_FACE_TARGET = 13,   // is as near the target as it can get, and faces it
    AGENT_STATE_ATTACK = 14,
    AGENT_STATE_SCRIPTED = 15,      // entered only when the level's script asks for it (ForceAgentState)
    AGENT_STATE_HURT = 16,          // hit with hits left
    AGENT_STATE_COUNT
};

// Agent::patrolReturnMode: where the agent picks its patrol up again.
enum AgentPatrolReturnMode {
    AGENT_PATROL_RETURN_NEAREST = 0,    // at the nearest point of its route
    AGENT_PATROL_RETURN_WHERE_LEFT = 1, // where it left its route
};

// GuardSquad::state.
enum GuardSquadState {
    GUARD_SQUAD_STATE_CALM = 0,
    GUARD_SQUAD_STATE_SEARCHING = 1,    // lost the target: the guards search where it was last seen
    GUARD_SQUAD_STATE_ALERTED = 2,      // a guard sees the target
    GUARD_SQUAD_STATE_EMPTY = 3,        // has no guards
};

// A guard's answer to its squad's question whether it is done searching (answerSearchPoll).
enum AgentSearchAnswer {
    AGENT_SEARCH_GOING_ON = 0,
    AGENT_SEARCH_DONE = 1,      // done, if the others are too
    AGENT_SEARCH_OVER_NOW = 2,  // done, and so is the whole squad
};

#endif
