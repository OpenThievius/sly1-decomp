// SPDX-License-Identifier: CC0-1.0
// The guards' states (agent.cpp). Written for this project from what retail's code does: each
// guard (Agent::state) changes state by ChooseAgentState, from its own state, its squad's state
// (AgentSquad::state) and the clock; the squad changes by ChooseAgentSquadState, from whether any
// of its guards sees the target.
#ifndef AGENT_STATE_H
#define AGENT_STATE_H

// Agent::state; Agent::stateClips and secondaryClips are indexed by it. State 15 is never chosen
// (only FaceAgentAlongPath lists it) and has no name.
enum AgentState {
    AGENT_STATE_NONE = -1,          // before the first state (InitAgent)
    AGENT_STATE_DECIDE = 0,         // left at once for the squad's state: return, search or notice
    AGENT_STATE_PATROL = 1,         // follows its patrol clip's path
    AGENT_STATE_IDLE = 2,           // no patrol, or the patrol paused (flag bits 30 and 31)
    AGENT_STATE_PATROL_ACTION = 3,  // plays the animation of an object its patrol reaches
    AGENT_STATE_RETURN = 4,         // back to its patrol path or home
    AGENT_STATE_GO_TO_SEARCH = 5,   // to the search spot its squad gave it
    AGENT_STATE_SEARCH = 6,         // looks around there
    AGENT_STATE_NOTICE = 7,         // reacts to the alert, facing the target
    AGENT_STATE_LOSE_TARGET = 8,    // gives the chase up after the alert ends
    AGENT_STATE_GIVE_UP_SEARCH = 9, // ends the search
    AGENT_STATE_TAUNT = 10,         // after the player is hit, the nearest guard first
    AGENT_STATE_DEFEATED = 11,      // drops its coins, fades out and stays gone
    AGENT_STATE_CHASE = 12,         // runs at the target along its path
    AGENT_STATE_FACE_TARGET = 13,   // at the path's end, faces the target
    AGENT_STATE_ATTACK = 14,        // CanAgentAttackTarget passed; a cooldown follows
    AGENT_STATE_HURT = 16,          // hit with hits left
};

// AgentSquad::state.
enum AgentSquadState {
    AGENT_SQUAD_STATE_CALM = 0,
    AGENT_SQUAD_STATE_SEARCHING = 1,    // no guard sees the target any more: they search where it was last seen
    AGENT_SQUAD_STATE_ALERTED = 2,      // a guard sees the target
    AGENT_SQUAD_STATE_EMPTY = 3,        // no guards (and the state of a guard with no squad)
};

#endif
