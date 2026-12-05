// SPDX-License-Identifier: CC0-1.0
// PAL: also calls UpdateMovieStream on the block at a2 + 0x80
s32 FeedMovieDecoderWithoutWaiting(void* a0, s32 a1, MoviePlayer* a2)
{
    FeedMovieDecoder(a2, 0);
    UpdateMovieStream(&a2->stream);
    return 1;
}
