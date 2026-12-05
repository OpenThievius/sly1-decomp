// SPDX-License-Identifier: CC0-1.0
// Creates the frame semaphore and starts the movie decode thread (CreateMovieDecodeThread in
// movie_player.cpp), with PAL's stack, global pointer and thread id.
extern u8 D_eu_002CC280[];
extern u8 D_eu_0028CA70[];
extern s32 D_eu_0027F0DC;
void RunMovieDecodeThread(void);

void CreateMovieDecodeThread(void)
{
    ThreadParams params;
    s32 thread;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = 0;
    (void)FillMemory(&params, 0, sizeof(params));
    params.entry = RunMovieDecodeThread;
    params.stack = D_eu_002CC280;
    params.gp = D_eu_0028CA70;
    params.stackSize = MOVIE_DECODE_THREAD_STACK_SIZE;
    params.priority = MOVIE_DECODE_THREAD_PRIORITY;
    thread = MakeThread(&params);
    D_eu_0027F0DC = thread;
    RunThread(thread, 0);
}
