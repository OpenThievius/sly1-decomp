// SPDX-License-Identifier: CC0-1.0
// PAL: StartStreamedVoice takes one more argument (a tenth, zero).
s32 StartStreamedVoice(s32 location, s32 word1, s32 word2Low, s32 word3Low, s32 word2High, s32 word3High, s32 word4, s32 word5, s32 word6, s32 word7);

void StartLockedStreamVoice(KeyRecord* self)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    if (self == 0) {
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
    if (DecodeKeyLocation(key, self) == 0) {
        return;
    }
    s32 voice = StartStreamedVoice(key->first, 0, 0, 0, VOICE_FULL_VOLUME, 0, 2, 0, 0, 0);
    if (voice == 0) {
        return;
    }
    g_streamVoice = voice;
    g_streamVoiceLocked = 1;
    g_streamVoicePending = 0;
    // Duck every channel but channel 2 to one half (UpdateSoundEmitters restores them). Three
    // calls: a shared helper taking the factor stops GCC keeping 0.5 in one register.
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, VOLUME_CHANNEL_MUSIC, 0.5f);
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 0, 0.5f);
    SetVolumeChannelFactor(VOLUME_ROW_STREAM_DUCK, 3, 0.5f);
}
