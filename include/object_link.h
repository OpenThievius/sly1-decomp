// SPDX-License-Identifier: CC0-1.0
// The link tables: how an object of a class finds the objects of the level it works with. Each
// class that needs others has a table of ids and of the fields the objects found go in, and
// ResolveObjectLinks(self, count, table) fills them in while the object loads or starts.
#ifndef OBJECT_LINK_H
#define OBJECT_LINK_H

#include "common.h"
#include "game_progress.h"

struct ObjectLink {
    u32 flags;              // ObjectLinkFlag bits
    u32 id;                 // the id of the object to find
    u32 offset;             // where in the object the found one goes
};

// ObjectLink::flags. By default an object is looked for among the linking object's descendants,
// stored, and taken out of the tree and started (StartAndDetachObject).
enum ObjectLinkFlag {
    OBJECT_LINK_SEARCH_WORLD = 0x1,     // look in the whole world (OBJECT_SEARCH_WORLD)
    OBJECT_LINK_OPTIONAL = 0x2,         // the level may lack the object; a missing one is skipped with or without the flag
    OBJECT_LINK_NO_START = 0x4,         // leave the object in the tree
    OBJECT_LINK_NO_STORE = 0x8,         // do not store it at offset
    OBJECT_LINK_LISTEN = 0x10,          // the linking object becomes its listener
    OBJECT_LINK_SEARCH_UNATTACHED = 0x20, // find it out of the tree too (OBJECT_SEARCH_UNATTACHED)
};

typedef char check_ObjectLink[sizeof(ObjectLink) == 0xC ? 1 : -1];

// One entry per level of the episode, then a zero word.
struct SouvenirDisplayLinks { ObjectLink links[EPISODE_LEVEL_COUNT]; s32 end; };

#endif
