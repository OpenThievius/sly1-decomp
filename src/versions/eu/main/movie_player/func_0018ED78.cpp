// SPDX-License-Identifier: CC0-1.0
// Feeds the decoder once without waiting; always 1. PAL: also calls UpdateMovieStream on the
// player's stream.
s32 FeedMovieDecoderWithoutWaiting(void* decoder, s32 message, MoviePlayer* player)
{
    FeedMovieDecoder(player, 0);
    UpdateMovieStream(&player->stream);
    return 1;
}
