// SPDX-License-Identifier: CC0-1.0
// Runs the startup initialisers behind a load-progress display (RunStartupInitializers in
// main_loop.cpp). PAL starts the steps left at 29 (every initialiser counted) and updates the bar
// only once the GIF channel is set up (g_gifChannel non-zero).
struct DmaChannel;
extern DmaChannel* g_gifChannel;
void RunStartupInitializers(void)
{
    ProgressFrame frame;
    u32 i;
    s32 stepsLeft;

    // The progress bar's colours (red lowest): the part done blue, the rest grey, then yellow
    // and red as updates stall.
    frame.barColor.rgb = 0x7F0000;
    frame.color0.rgb = 0x3F3F3F;
    frame.color1.rgb = 0x3F3F;
    frame.color2.rgb = 0x3F;
    InitLoadProgress(&frame.progress, (U32P*)&frame.barColor, (U32P*)&frame.color0, (U32P*)&frame.color1, (U32P*)&frame.color2);
    stepsLeft = STARTUP_INITIALIZER_COUNT;
    SetScreenOwner(SCREEN_OWNER_STARTUP);
    BeginLoadProgress(&frame.progress);
    i = 0;
    do {
        if (g_gifChannel != 0) {
            UpdateLoadProgress(&frame.progress, stepsLeft);
        }
        g_startupInitializers[i]();
        i++;
        stepsLeft--;
    } while (i < STARTUP_INITIALIZER_COUNT);
    UpdateLoadProgress(&frame.progress, 0);
    EndLoadProgress(&frame.progress);
    ClearScreenOwner(SCREEN_OWNER_STARTUP);
}
