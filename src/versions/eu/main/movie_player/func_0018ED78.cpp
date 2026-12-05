// SPDX-License-Identifier: CC0-1.0
// PAL: also calls UpdateMovieStream on the player's stream (+0x80)
s32 FeedMovieDecoderWithoutWaiting(void* decoder, s32 message, MoviePlayer* player)
{
    FeedMovieDecoder(player, 0);
    UpdateMovieStream(&player->stream);
    return 1;
}
