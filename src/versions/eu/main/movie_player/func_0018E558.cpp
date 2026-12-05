// SPDX-License-Identifier: CC0-1.0
// The decode thread's loop (RunMovieDecodeThread in movie_player.cpp). PAL: the thread counts its
// pictures and shows a picture for a second frame on two pictures of every three only: 25
// pictures a second become 50 frames as 2, 2, 1 [inference: the movies run at 25 pictures].
struct DmaChannel;
extern DmaChannel* D_eu_0026321C;
extern "C" s32 AwaitSemaphore(s32 sema);
void SendGsPacketAndWait(DmaChannel* channel, void* b);
void ApplyPendingDisplayFlip(void);
void FlipDisplayFrame(void);

void RunMovieDecodeThread(void)
{
    s32 pictures = 0;
    MoviePlayer* player = &g_moviePlayer;
    for (;;) {
        pictures++;
        player->threadStep = MOVIE_THREAD_IDLE;
        AwaitSemaphore(player->frameSemaphore);
        player->threadStep = MOVIE_THREAD_UPLOADING;
        SendGsPacketAndWait(D_eu_0026321C, player->uploadPacket);
        player->threadStep = MOVIE_THREAD_DRAWING;
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(D_eu_0026321C, player->drawPacket);
        FlipDisplayFrame();
        if (pictures % 3 != 0) {
            SendGsPacketAndWait(D_eu_0026321C, player->drawPacket);
            FlipDisplayFrame();
        }
    }
}
