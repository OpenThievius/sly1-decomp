// SPDX-License-Identifier: CC0-1.0
// Decoder callback 4: feeds the decoder once without waiting; always 1. PAL: also tops up the
// player's audio stream.
s32 FeedMovieDecoderWithoutWaiting(void* decoder, s32 message, MoviePlayer* player)
{
    FeedMovieDecoder(player, 0);
    UpdateMovieStream(&player->stream);
    return 1;
}
