// SPDX-License-Identifier: CC0-1.0
// Creates the frame semaphore and starts the movie decode thread. PAL: also clears the player's
// reader.
extern u8 D_eu_002CC280[];
extern u8 D_eu_0028CA70[];
extern s32 D_eu_0027F0DC;
void RunMovieDecodeThread(void);

void CreateMovieDecodeThread(void)
{
    ThreadParams l;
    s32 v;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = 0;
    (void)FillMemory(&l, 0, sizeof(l));
    l.entry = RunMovieDecodeThread;
    l.stack = D_eu_002CC280;
    l.gp = D_eu_0028CA70;
    l.stackSize = 0x1000;
    l.priority = 2;
    v = MakeThread(&l);
    D_eu_0027F0DC = v;
    RunThread(v, 0);
}
