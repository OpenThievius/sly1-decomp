// SPDX-License-Identifier: CC0-1.0
// The vtable entry record.
#ifndef VTABLE_ENTRY_H
#define VTABLE_ENTRY_H

#include "common.h"

struct VtableEntry { s32 delta; void (*fn)(); };

#endif
