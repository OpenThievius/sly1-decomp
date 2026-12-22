// SPDX-License-Identifier: CC0-1.0
// The script list builder and value filter.
#ifndef SCRIPT_LIST_H
#define SCRIPT_LIST_H

#include "common.h"

struct ScriptCell;
struct ScriptListBuilder { s32 type; ScriptCell* head; ScriptCell* tail; };
struct ScriptValueFilter { u32 type; ScriptCell* list; };

#endif
