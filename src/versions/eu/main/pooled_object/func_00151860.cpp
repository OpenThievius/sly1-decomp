// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (US 0x324).

void ShowStepSequenceText(void* value, SwitchedCollider* object)
{
    if (object != 0) {
        object->desc05()->receiveNode(object, value);
    } else {
        ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = value;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}
