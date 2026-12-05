// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (US 0x324).

// The Binocucom screen in its PAL layout.
#define g_palBinocucomScreen (*(PalBinocucomScreen*)&g_binocucomScreen)

// Opens the sequence's text box; see the US definition.
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host)
{
    if (host != 0) {
        host->desc05()->receiveNode(host, sequence);
    } else {
        g_palBinocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}
