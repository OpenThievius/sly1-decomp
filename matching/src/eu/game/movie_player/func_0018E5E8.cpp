// SPDX-License-Identifier: CC0-1.0
// Creates the frame semaphore and starts the movie decode thread (CreateMovieDecodeThread in
// movie_player.cpp), with PAL's stack, global pointer and thread id.
void RunMovieDecodeThread(void);

void CreateMovieDecodeThread(void)
{
    ThreadParams params;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = 0;
    FillMemory(&params, 0, sizeof(params));
    params.entry = RunMovieDecodeThread;
    params.stack = g_movieDecodeThreadStack;
    params.gp = g_globalPointer;
    params.stackSize = MOVIE_DECODE_THREAD_STACK_SIZE;
    params.priority = MOVIE_DECODE_THREAD_PRIORITY;
    g_movieDecodeThread = MakeThread(&params);
    RunThread(g_movieDecodeThread, 0);
}
