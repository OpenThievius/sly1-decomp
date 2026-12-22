// SPDX-License-Identifier: CC0-1.0
// Finding a world's objects, by object id (GatherObjectsWithId, FindFirstObjectById and the others) or by
// class (GatherObjectsOfClass, FindFirstObjectOfClass). Each looks in a scope relative to the object
// asking and collects at most max objects.
#ifndef OBJECT_FINDER_H
#define OBJECT_FINDER_H

#include "common.h"

struct World;
struct BaseObject;
struct PlacedObject;

// The flags of the finders: a scope in the low byte, and options. A member of an object group bounds the
// scopes: its subtree is searched only from inside, or when the member was found by its group's id.
enum ObjectSearchFlags {
    OBJECT_SEARCH_DESCENDANTS = 0x01,   // the asker's descendants
    OBJECT_SEARCH_CHILDREN = 0x02,      // the asker's direct children
    OBJECT_SEARCH_ANCESTORS = 0x03,     // the asker and its ancestors
    OBJECT_SEARCH_NEAREST = 0x04,       // the nearest in the tree: those whose common ancestor with the asker is
                                        // lowest (its own subtree, then its parent's, and on up)
    OBJECT_SEARCH_WORLD = 0x05,         // the whole world
    OBJECT_SEARCH_SCOPE_MASK = 0xFF,    // the scope's byte
    OBJECT_SEARCH_UNATTACHED = 0x100,   // take objects out of the live tree too (IsObjectAttached)
    OBJECT_SEARCH_TRUE_COUNT = 0x200    // return the true count, not capped at max
};

// The id of the character a turret or a vehicle stands for: Murray, Sly's partner.
#define OBJECT_ID_PARTNER 7

// The id that names no object.
#define OBJECT_ID_NONE -1
#define OBJECT_ID_LEVEL 1   // every level's first object, a collider at the origin: its ground and walls

#endif
