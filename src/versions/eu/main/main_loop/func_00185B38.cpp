// SPDX-License-Identifier: CC0-1.0
// Runs the startup initialisers behind a load-progress display (RunStartupInitializers in
// main_loop.cpp). PAL starts the steps left at 29 (every initialiser counted) and updates the bar
// only while D_eu_0026321C is non-zero.
struct DmaChannel;
extern DmaChannel* D_eu_0026321C;
void RunStartupInitializers(void)
{
    ProgressFrame frame;
    u32 i;
    s32 stepsLeft;
    StartupFn* initializers;

    // The progress bar's colours (red lowest): the part done blue, the rest grey, then yellow
    // and red as updates stall.
    frame.barColor.rgb = 0x7F0000;
    frame.color0.rgb = 0x3F3F3F;
    frame.color1.rgb = 0x3F3F;
    frame.color2.rgb = 0x3F;
    (void)InitLoadProgress(&frame.progress, (U32P*)&frame.barColor, (U32P*)&frame.color0, (U32P*)&frame.color1, (U32P*)&frame.color2);
    stepsLeft = STARTUP_INITIALIZER_COUNT;
    SetScreenOwner(SCREEN_OWNER_STARTUP);
    BeginLoadProgress(&frame.progress);
    initializers = (StartupFn*)g_startupInitializers;
    i = 0;
    do {
        if (D_eu_0026321C != 0) {
            UpdateLoadProgress(&frame.progress, stepsLeft);
        }
        initializers[i]();
        i++;
        stepsLeft--;
    } while (i < STARTUP_INITIALIZER_COUNT);
    UpdateLoadProgress(&frame.progress, 0);
    EndLoadProgress(&frame.progress);
    ClearScreenOwner(SCREEN_OWNER_STARTUP);
}
