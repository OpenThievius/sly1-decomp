// SPDX-License-Identifier: CC0-1.0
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
        u8* coinCaption = (u8*)&g_coinCountCaption;
        u8* timer = (u8*)&g_timerElement;
        g_camera = 0;
        g_coloredTriangleSet = 0;
        g_stepScale = 1.0f;
        ((PackedWord*)(coinCaption + 0x584))->v = 0;
        ((PackedWord*)(timer + 0x590))->v = 0;
        g_controlBlockingElementCount = 0;
        *(s32*)(coinCaption + 0x588) = 0;
        *(s32*)(timer + 0x59C) = 0;
    }
}
