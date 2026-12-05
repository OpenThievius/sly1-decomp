// SPDX-License-Identifier: CC0-1.0
// The decode thread's loop (RunMovieDecodeThread in movie_player.cpp). PAL: the thread counts its
// passes and draws the picture a second time on two passes of every three only (50 Hz).
struct DmaChannel;
extern DmaChannel* D_eu_0026321C;
extern "C" s32 AwaitSemaphore(s32 sema);
void SendGsPacketAndWait(DmaChannel* channel, void* b);
void ApplyPendingDisplayFlip(void);
void FlipDisplayFrame(void);

void RunMovieDecodeThread(void)
{
    s32 i = 0;
    MoviePlayer* g = &g_moviePlayer;
    for (;;) {
        i++;
        g->threadStep = 0;
        AwaitSemaphore(g->frameSemaphore);
        g->threadStep = 1;
        SendGsPacketAndWait(D_eu_0026321C, g->uploadPacket);
        g->threadStep = 2;
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(D_eu_0026321C, g->drawPacket);
        FlipDisplayFrame();
        if (i % 3 != 0) {
            SendGsPacketAndWait(D_eu_0026321C, g->drawPacket);
            FlipDisplayFrame();
        }
    }
}
