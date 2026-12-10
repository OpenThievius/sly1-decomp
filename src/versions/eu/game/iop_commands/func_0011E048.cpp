// SPDX-License-Identifier: CC0-1.0
// PAL packs one more word (a9) and passes size 0x20 instead of 0x1C.
struct WidePackedCommandArgs { s32 w0; s32 w1; s32 w2; s32 w3; s32 w4; s32 w5; s32 w6; s32 w7; };

s32 StartStreamedVoice(s32 location, s32 word1, s32 word2Low, s32 word3Low, s32 word2High, s32 word3High, s32 word4, s32 word5, s32 word6, s32 word7)
{
    WidePackedCommandArgs args;
    args.w0 = location;
    args.w1 = word1;
    args.w2 = (word2High << 16) | (word2Low & 0xFFFF);
    args.w3 = (word3High << 16) | (word3Low & 0xFFFF);
    args.w4 = word4;
    args.w5 = word5;
    args.w6 = word6;
    args.w7 = word7;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
