// SPDX-License-Identifier: CC0-1.0
// Class 0x48 (descriptor g_tikiTorchClass, 0x560 bytes), a tiki torch of Piranha Lake: when it starts
// (StartTikiTorch) it resolves the three objects of its link table (g_tikiTorchLinks) and adds
// one to the swamp skiff's count of torches; the skiff's flamethrower lights it
// (ControlSwampSkiff). Written for this project from what retail's code does (matching/config/us/classes.tsv).
#ifndef TIKI_TORCH_H
#define TIKI_TORCH_H

#include "collider.h"

struct PointObject;

struct TikiTorch : Collider {
    s32 lit;                // 0x550: set when the skiff's flamethrower has lit it (ControlSwampSkiff);
                            //       FindUnlitTorchAhead passes it over
    PointObject* aimPoint;  // 0x554: linked (id 0x3E5): the point the flamethrower aims at, in its
                            //       parent's frame (FindUnlitTorchAhead, ControlSwampSkiff)
    BaseObject* flame;      // 0x558: linked (id 0x3E4): put into its parent's list (add-to-parent) when it is lit
    RecordMember* flameMember; // 0x55C: linked (id 0x3E6): the flamethrower record's member while the skiff
                            //       aims at it (ControlSwampSkiff)
};

typedef char check_TikiTorch[sizeof(TikiTorch) == 0x560 ? 1 : -1];

#endif
