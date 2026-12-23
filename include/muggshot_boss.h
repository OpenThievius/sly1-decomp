// SPDX-License-Identifier: CC0-1.0
// Muggshot, the boss of Sunset Snake Eyes (muggshot_boss.cpp).
#ifndef MUGGSHOT_BOSS_H
#define MUGGSHOT_BOSS_H

#include "agent.h"

struct Animation;      // animation.h
struct BlendAnimation; // animation.h
struct ObjectPool;     // object_pool.h
struct RingAnchor;     // ring_params.h
struct StateGraph;     // state_graph.h
struct StateWalker;    // state_walker.h

// Muggshot, the boss of Sunset Snake Eyes. He has three fights, each in its own place (MUGGSHOT_STAGE_KEY_*,
// level_data_ids.h). The mirrors Sly has turned burn him at the end of each: he retreats after the first two
// and is beaten by the third.
#define MUGGSHOT_PHASE_COUNT 3
struct MuggshotBoss : Agent {
    s32 disabled;           // set by the level's script to keep him from Sly
    GaitClip gaitClips[GAIT_CLIP_COUNT]; // his walk and run
    BlendAnimation* gaitBlend; // the clip of his chase, blended from them
    s32 leftFootDown;       // whether the foot stood on the ground in the last frame
    s32 rightFootDown;
    StateGraph* walkerGraph;
    StateWalker* walker;    // the stage of the fight
    BaseObject* returnObject; // where he retreats to, set by the script
    ObjectPool* leftGunPool;
    ObjectPool* rightGunPool;
    s32 ringAnchorCount;
    RingAnchor* ringAnchors; // the parts of him the burn ring goes around
    s32 phase;              // the fights he has lost
    s32 burning;
    Animation* phaseEndClips[MUGGSHOT_PHASE_COUNT]; // he burns with at the end of each fight
    s32 pendingStage;       // the stage he goes to once his hurt state ends, STATE_WALKER_KEY_NONE for none
    Vec4 aimPoint;          // where he fires
};

typedef char check_MuggshotBoss[sizeof(MuggshotBoss) == 0xE50 ? 1 : -1];

#endif
