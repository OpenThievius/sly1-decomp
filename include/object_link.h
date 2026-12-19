// SPDX-License-Identifier: CC0-1.0
// An entry of the link tables ResolveObjectLinks(self, count, table) walks when an object is set
// up: for each entry it finds the object id `id` names (FindFirstObjectById, kind 1, or 5 with flag
// 1, | 0x100 with flag 0x20) and, unless flag 8, stores it at self + offset; unless flag 4 it calls
// StartAndDetachObject on it, and with flag 0x10 AddObjectListener(found, self). The tables are
// data: no function fills them, so the type is named by the one that reads them: each entry links
// the object to another object found by id.
//
// 55 tables are passed to ResolveObjectLinks (every `ResolveObjectLinks(..., D_X)` in src/, and
// g_playerObjectLinks, which StartPlayer's assembly passes with 27). They are declared here without a
// length: their definitions (in C, in the proved files and global_tables.cpp) keep
// theirs. A few labels end with one more word after the entries (g_souvenirDisplayLinks: nine entries and a
// word; g_playerCharacterLinks: 151 and a word; g_hoverBlasterLinks: nine and a word; g_turretLinks: three and a word): the
// next table's alignment on 8, so player.cpp defines g_playerCharacterLinks with its 151 entries,
// hover_blaster.cpp g_hoverBlasterLinks with its nine and turret.cpp g_turretLinks with its three;
// so too g_agentLoadLinks (one and a word), g_agentStartLinks (two and two words, before a
// 16-aligned quadratic), g_carmelitaLoadLinks (five and a word) and g_signalRepeaterLinks (one and
// a word). power_up.cpp's g_decoyLinkIds (one and a word) and patrol_stop.cpp's g_patrolStopLinks
// end their files' data, so they stay word arrays over the whole label. g_vaultLinks ends with two zero words
// that are not alignment (its 26 entries end on 8); vault.cpp defines it over its whole
// label, as a struct, so it is not declared here.
#ifndef OBJECT_LINK_H
#define OBJECT_LINK_H

#include "common.h"
#include "game_progress.h"

struct ObjectLink {
    u32 flags;              // ObjectLinkFlag bits
    u32 id;                 // the id of the object to find
    u32 offset;             // where in the object the found one goes
};

// ObjectLink::flags (not LinkRecord's: a separate field with its own bits).
enum ObjectLinkFlag {
    OBJECT_LINK_SEARCH_WORLD = 0x1,     // searched with OBJECT_SEARCH_WORLD instead of OBJECT_SEARCH_DESCENDANTS
    OBJECT_LINK_UNREAD = 0x2,           // set by many tables (clips, state graphs, other objects alike), read by nothing
    OBJECT_LINK_NO_START = 0x4,         // the object found is not started
    OBJECT_LINK_NO_STORE = 0x8,         // the object found is not stored at offset
    OBJECT_LINK_LISTEN = 0x10,          // the linking object becomes its listener
    OBJECT_LINK_SEARCH_UNATTACHED = 0x20, // the search adds OBJECT_SEARCH_UNATTACHED
};

typedef char check_ObjectLink[sizeof(ObjectLink) == 0xC ? 1 : -1];

// One entry per level of the episode and the zero word after them, which selection_menus.cpp
// defines with the label.
struct SouvenirDisplayLinks { ObjectLink links[EPISODE_LEVEL_COUNT]; s32 end; };

#endif
