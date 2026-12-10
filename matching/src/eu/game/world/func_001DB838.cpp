// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's ResetWorldSubsystems: the coin counter's and the timer's callback words lie 0x310 later
// than in US.
void ResetWorldSubsystems(s32 world)
{
    if (world != 0) {
        ActivateSwitchedColliderIndex(-1);
        g_switchedColliderCount = 0;
        g_player = 0;
        g_padSelectFlags = 0;
        UpdatePadRouting();
        ClearCameraObjectList(g_camera);
        ClearAimSpotList();
        ClearPointObjectList();
        ClearTargetVectorList();
        ClearObjectLists();
        StopAllSoundsAndWait();
        ResetScreenResources();
        ShutDownScriptValuePools();
        ResetElementStack(&g_elementStack);
        ResetFrontMemory();
        // Drop the coin counter's and the timer's callbacks (onDone and its argument, onWarn and
        // onEnd); the first word of each is written unaligned
        PalCounterCaption* coinCaption = (PalCounterCaption*)&g_coinCountCaption;
        PalTimerElement* timer = (PalTimerElement*)&g_timerElement;
        g_camera = 0;
        g_coloredTriangleSet = 0;
        g_stepScale = 1.0f;
        ((PackedWord*)&coinCaption->onDone)->v = 0;
        ((PackedWord*)&timer->onWarn)->v = 0;
        g_controlBlockingElementCount = 0;
        coinCaption->doneArg = 0;
        timer->onEnd = 0;
    }
}
