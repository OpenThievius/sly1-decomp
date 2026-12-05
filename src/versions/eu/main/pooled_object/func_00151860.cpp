// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the caption box's child is at 0x5B0 (US 0x324).

void ShowStepSequenceText(void* value, SwitchedCollider* object)
{
    if (object != 0) {
        object->desc05()->receiveNode(object, value);
    } else {
        ((PalCaptionBox*)&g_typedTextCaptionBox)->child = value;
        PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
    }
}
