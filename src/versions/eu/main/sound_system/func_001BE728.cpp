// SPDX-License-Identifier: CC0-1.0
// PAL's StartStreamedVoice takes one more argument (a 0 before the final 1).
s32 StartStreamedVoice(s32 location, s32 word1, s32 word2Low, s32 word3Low, s32 word2High, s32 word3High, s32 word4, s32 word5, s32 word6, s32 word7);

void OpenKeyRecord(KeyRecord* self)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    // The stream's disc location; none, no stream. (Reached through a pointer, as retail keeps
    // its address in a register; naming the local directly changes the code.)
    KeyId location;
    KeyId* key;
    if (HasStreamVoice() != 0) {
        StopStreamVoice();
    }
    key = &location;
    ClearKeyId(key);
    s32 hasLocation = 0;
    if (self != 0) {
        hasLocation = DecodeKeyLocation(key, self) != 0;
    }
    if (hasLocation == 0) {
        return;
    }
    s32 voice = StartStreamedVoice(location.first, 0, 0, 0, VOICE_FULL_VOLUME, 0, 2, 0, 0, 1);
    if (voice == 0) {
        return;
    }
    g_streamVoice = voice;
    g_streamVoicePending = 1;
    RequestStreamCallback(voice, ClearStreamVoicePending, (u32)voice);
}
