// SPDX-License-Identifier: CC0-1.0
// The class of an object (BaseObject::desc): its id and what it derives from; and the list of an object's
// custom properties.
#include "common.h"
#include "base_object.h"
#include "functions/script_machine.h"
#include "functions/object_class.h"
#include "functions/script_value.h"

// Whether the object is of the class or of one under it.
s32 IsObjectOfKind(BaseObject* object, s32 classId)
{
    for (const ClassHead* head = &object->desc->head; head; head = head->parent) {
        if (head->id == classId) {
            return 1;
        }
    }
    return 0;
}

// Makes the object's list of custom properties, a root of the script collector, if it has none.
void EnsureCustomPropertyList(BaseObject* self)
{
    if (!self->customProperties) {
        self->customProperties = NewScriptBindingList();
        AddScriptRootBindingList(&g_scriptCollector, self->customProperties);
    }
}

// The id of the object's class.
void GetObjectClassId(BaseObject* self, s32* out)
{
    *out = self->desc->head.id;
}
