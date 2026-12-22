// SPDX-License-Identifier: CC0-1.0
// The script list a property's getter fills (BuildScriptListFromCallback).
#ifndef SCRIPT_LIST_H
#define SCRIPT_LIST_H

#include "common.h"

struct ScriptCell;

struct ScriptListBuilder {
    s32 type;               // the elements' property type (ScriptArgKind)
    ScriptCell* head;       // null while the list is empty
    ScriptCell* tail;
};

#endif
