// SPDX-License-Identifier: CC0-1.0
// The script list builder and value filter.
#ifndef SCRIPT_LIST_H
#define SCRIPT_LIST_H

#include "common.h"

struct ScriptValueNode;
struct ScriptListBuilder { s32 type; ScriptValueNode* head; ScriptValueNode* tail; };
struct ScriptValueFilter { u32 type; ScriptValueNode* list; };

#endif
