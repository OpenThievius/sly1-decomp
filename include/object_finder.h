// SPDX-License-Identifier: CC0-1.0
// Finding a world's objects (effect_spawner.cpp defines them). GatherObjectsWithId and the
// FindFirst*ById forms find the objects of an object id, through the world's id hash lists
// (GetHashedSlot); GatherObjectsOfClass and FindFirstObjectOfClass find the objects of a class
// id and its subclasses (IsObjectOfKind), through the world's per-class chains. Each collects up to
// max objects into found, the caller's array of object pointers, the low byte of flags naming the
// scope relative to scope (the object asking) and 0x200 asking for the true count. One
// declaration for every file, where each had its own. Written for this project from what the game's
// code does.
#ifndef OBJECT_FINDER_H
#define OBJECT_FINDER_H

#include "common.h"

struct World;
struct BaseObject;
struct PlacedObject;

// The flags of the finders: a scope in the low byte, plus option bits. While a finder runs it
// numbers the asker's chain of ancestors in their PlacedObject::mark (1 for the asker, or for its
// parent when the asker is not a placed object); the scopes are tests against those marks. An
// object with an alias (a member of an object group) bounds the scopes: a walk up from a candidate
// stops at one unless the member was found through its group's id.
enum ObjectSearchFlags {
    OBJECT_SEARCH_DESCENDANTS = 0x01,   // the asker's descendants, reached without passing an alias
    OBJECT_SEARCH_CHILDREN = 0x02,      // the asker's direct children
    OBJECT_SEARCH_ANCESTORS = 0x03,     // the asker and its ancestors
    OBJECT_SEARCH_NEAREST = 0x04,       // the nearest in the tree: the candidates whose common ancestor with the
                                        // asker is lowest (its own subtree, then its parent's, and on up; one in
                                        // another tree only while none in the asker's is found), crossing no
                                        // alias but the asker's own group's
    OBJECT_SEARCH_WORLD = 0x05,         // the whole world
    OBJECT_SEARCH_SCOPE_MASK = 0xFF,    // the scope's byte
    OBJECT_SEARCH_UNATTACHED = 0x100,   // take objects out of the live tree too (IsObjectAttached)
    OBJECT_SEARCH_TRUE_COUNT = 0x200    // return the true count, not capped at max
};

// The id level data gives the object a turret (class 0x16) stands for and a path follower's partner
// (class 0x19), both the nearest of that id to the asker in the tree (FindNearestObjectById;
// StartTurret, StartPathFollower). The same value as CLASS_PLAYER, but an object id: the finders
// compare BaseObject::id.
#define OBJECT_ID_PARTNER 7

s32 GatherObjectsWithId(World* world, s32 flags, s32 id, void* scope, s32 max, void* found);
BaseObject* FindFirstObjectById(World* world, s32 flags, s32 id, void* scope);
BaseObject* FindNearestObjectById(World* world, s32 id, void* scope);
BaseObject* FindDescendantById(World* world, s32 id, void* scope);
s32 GatherObjectsOfClass(World* world, u32 flags, s32 id, void* scope, s32 max, void* found);
PlacedObject* FindFirstObjectOfClass(World* world, s32 flags, s32 id, void* scope);

#endif
