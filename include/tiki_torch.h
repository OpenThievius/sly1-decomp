// SPDX-License-Identifier: CC0-1.0
// Class 0x48 (descriptor D_0021FC28, 0x560 bytes), a tiki torch of Piranha Lake: when it starts
// (StartTikiTorch) it resolves the three objects of its link table (g_tikiTorchLinks) and adds
// one to the swamp skiff's count of torches; the skiff's flamethrower lights it
// (ControlSwampSkiff). Written for this project from what retail's code does (config/us/classes.tsv).
#ifndef TIKI_TORCH_H
#define TIKI_TORCH_H

#include "collider.h"

struct TikiTorch : Collider {
    u8 pad550[4];
    void* f554;             // 0x554: loaded (id 0x3E5)
    void* f558;             // 0x558: loaded (id 0x3E4)
    void* f55C;             // 0x55C: loaded (id 0x3E6)
};

typedef char check_TikiTorch[sizeof(TikiTorch) == 0x560 ? 1 : -1];

#endif
