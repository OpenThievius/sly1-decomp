// SPDX-License-Identifier: CC0-1.0
// An entry of the link tables ResolveObjectLinks(self, count, table) walks when an object is set up:
// for each entry it finds the object id `id` names (FindFirstObjectById, kind 1, or 5 with flag 1,
// | 0x100 with flag 0x20) and, unless flag 8, stores it at self + offset; unless flag 4 it calls
// ResolveAndStartObject on it, and with flag 0x10 AddObjectListener(found, self). Written for this project
// from what retail's code does. The tables are data: no function fills them, so the type is
// named by the one that reads them: each entry links the object to another object found by id.
//
// 55 tables are passed to ResolveObjectLinks (every `ResolveObjectLinks(..., D_X)` in src/, and
// g_playerObjectLinks, which StartPlayer's assembly passes with 27). They are declared here without a
// length: their definitions (in C, in the proved files and global_tables.cpp) keep
// theirs. A few labels end with one more word after the entries (g_partHolderLinks: nine entries and a
// word; g_playerCharacterLinks: 151 and a word; g_tintBlendColliderLinks: nine and a word; g_playerLinkedColliderLinks: three and a word): the
// next table's alignment on 8, so player.cpp defines g_playerCharacterLinks with its 151 entries and
// arc_element.cpp g_playerLinkedColliderLinks with its three. g_vaultLinks ends with two zero words
// that are not alignment (its 26 entries end on 8); object_gatherer.cpp defines it over its whole
// label, as a struct, so it is not declared here.
#ifndef OBJECT_LINK_H
#define OBJECT_LINK_H

#include "common.h"

struct ObjectLink {
    u32 flags;              // 0x00: 1, 4, 8, 0x10, 0x20 (above)
    u32 id;                 // 0x04: the id of the object to find
    u32 offset;             // 0x08: where in the object the found one goes
};

// ObjectLink::flags (not LinkRecord's: a separate field with its own bits).
enum ObjectLinkFlag {
    OBJECT_LINK_SEARCH_WORLD = 0x1,     // searched with OBJECT_SEARCH_WORLD instead of OBJECT_SEARCH_GROUP
    OBJECT_LINK_NO_START = 0x4,         // the object found is not started
    OBJECT_LINK_NO_STORE = 0x8,         // the object found is not stored at offset
    OBJECT_LINK_LISTEN = 0x10,          // the linking object becomes its listener
    OBJECT_LINK_SEARCH_UNATTACHED = 0x20, // the search adds OBJECT_SEARCH_UNATTACHED
};

typedef char check_ObjectLink[sizeof(ObjectLink) == 0xC ? 1 : -1];

extern ObjectLink g_flaggedObjectLinks[];
extern ObjectLink g_pickupLinks[];
extern ObjectLink g_chickenHuntManagerLinks[];
extern ObjectLink g_pooledObjectLinks[];
extern ObjectLink g_takerLinks[];
extern ObjectLink g_objectCyclerLoadLinks[];
extern ObjectLink g_objectCyclerStartLinks[];
// Nine entries and the zero word after them, which selection_menus.cpp defines with the label.
struct PartHolderLinks { ObjectLink links[9]; s32 end; };
extern PartHolderLinks g_partHolderLinks;
extern ObjectLink g_currentPlacedObjectLinks[];
extern ObjectLink g_targetFollowerLoadLinks[];
extern ObjectLink g_targetFollowerResolveLinks[];
extern ObjectLink g_playerCharacterLinks[];
extern ObjectLink g_playerObjectLinks[];
extern ObjectLink g_jetpackLinks[];
extern ObjectLink g_clockwerkBossLinks[];
extern ObjectLink g_clockwerkHeadLinks[];
extern ObjectLink g_modeWalkerLinks[];
extern ObjectLink g_pathSpeedColliderLinks[];
extern ObjectLink g_muggshotBossLoadLinks[];
extern ObjectLink g_muggshotBossStartLinks[];
extern ObjectLink g_contactListObjectLinks[];
extern ObjectLink g_pointGraphLinks[];
extern ObjectLink g_swampSkiffLoadLinks[];
extern ObjectLink g_swampSkiffStartLinks[];
extern ObjectLink g_tikiTorchLinks[];
extern ObjectLink g_stateWalkerObjectLoadLinks[];
extern ObjectLink g_stateWalkerObjectStartLinks[];
extern ObjectLink g_stateWalkerGroupLoadLinks[];
extern ObjectLink g_clueBottleLinks[];
extern ObjectLink g_objectGathererLoadLinks[];
extern ObjectLink g_objectGathererStartLinks[];
extern ObjectLink g_walkerColliderLoadLinks[];
extern ObjectLink g_walkerColliderStartLinks[];
extern ObjectLink g_pairedObjectLinks[];
extern ObjectLink g_hitTargetLoadLinks[];
extern ObjectLink g_hitTargetStartLinks[];
extern ObjectLink g_soundStateObjectLinks[];
extern ObjectLink g_objectCreatorLinks[];
extern ObjectLink g_timedGroupLinks[];
extern ObjectLink g_sequencedObjectLinks[];
extern ObjectLink g_hitCountColliderLinks[];
extern ObjectLink g_turningColliderLinks[];
extern ObjectLink g_agentLoadLinks[];
extern ObjectLink g_agentStartLinks[];
extern ObjectLink g_countedColliderLinkIds[];
extern ObjectLink g_pathFollowerLinks[];
extern ObjectLink g_tintBlendColliderLinks[];
extern ObjectLink g_playerLinkedColliderLinks[];
extern ObjectLink g_raleighBossLinks[];
extern ObjectLink g_mzRubyDodgeColliderLoadLinks[];
extern ObjectLink g_mzRubyDodgeColliderStartLinks[];
extern ObjectLink g_mzRubyBossStartLinks[];
extern ObjectLink g_warpPageLinks[];

#endif
