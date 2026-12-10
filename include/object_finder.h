// SPDX-License-Identifier: CC0-1.0
// Finding a world's objects by id (effect_spawner.cpp defines them): GatherObjectsByMode and
// GatherObjectsById collect up to max objects of an id into found, the caller's array of object
// pointers, the low byte of flags saying where to look (relative to scope, the object asking) and
// 0x200 asking for one; the FindFirst* forms return the first. One declaration for every file,
// where each had its own. Written for this project from what retail's code does.
#ifndef OBJECT_FINDER_H
#define OBJECT_FINDER_H

#include "common.h"

struct World;
struct BaseObject;
struct PlacedObject;

// The flags of GatherObjectsByMode and the FindFirst* forms: a scope in the low byte, plus option bits.
enum ObjectSearchFlags {
    OBJECT_SEARCH_GROUP = 0x01,         // in the asker's own group (no alias on the way)
    OBJECT_SEARCH_CHILDREN = 0x02,      // the asker's direct children
    OBJECT_SEARCH_FLAGGED = 0x03,       // objects flagged as group levels
    OBJECT_SEARCH_NEAREST = 0x04,       // the group level nearest the asker
    OBJECT_SEARCH_WORLD = 0x05,         // the whole world
    OBJECT_SEARCH_SCOPE_MASK = 0xFF,    // the scope's byte
    OBJECT_SEARCH_UNATTACHED = 0x100,   // take unattached objects too
    OBJECT_SEARCH_TRUE_COUNT = 0x200    // return the true count, not capped at max
};

// The id level data gives the object a turret (class 0x16) stands for and a path follower's partner
// (class 0x19), both found in the asker's nearest group level (StartTurret, StartPathFollower). The
// same value as CLASS_PLAYER, but an object id: the finders compare BaseObject::id.
#define OBJECT_ID_PARTNER 7

s32 GatherObjectsByMode(World* world, s32 flags, s32 id, void* scope, s32 max, void* found);
BaseObject* FindFirstObjectById(World* world, s32 flags, s32 id, void* scope);
BaseObject* FindFirstObjectByIdMode4(World* world, s32 id, void* scope);
BaseObject* FindFirstObjectByIdMode1(World* world, s32 id, void* scope);
s32 GatherObjectsById(World* world, u32 flags, s32 id, void* scope, s32 max, void* found);
PlacedObject* FindFirstObjectByIdGathered(World* world, s32 flags, s32 id, void* scope);

#endif
