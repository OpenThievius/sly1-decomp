// SPDX-License-Identifier: CC0-1.0
// PAL picks an id from g_streamVoiceKeys, a word table of key record ids in PAL (target_follower.cpp),
// and resolves it with a PAL-only function instead of indexing 32-byte slots.
const char* GetLoadedKeyRecord(u32 i);

// With a 20 in 100 chance, when voices are enabled and none is playing, opens one of the stream
// voice keys at random (by its id in PAL's table) and marks the voice pending.
void StartRandomStreamVoice(TargetFollower* self)
{
    s32 roll;
    const s32* voiceIds;

    if (self->voiceEnabled == 0) {
        return;
    }
    if (HasStreamVoice() != 0) {
        return;
    }
    roll = RandomIntInRange(0, 100);
    if (roll >= 20) {
        return;
    }
    voiceIds = g_streamVoiceKeys;
    roll = RandomIntInRange(0, 6);
    OpenKeyRecord((KeyRecord*)GetLoadedKeyRecord(voiceIds[roll]));
    self->voicePending = 1;
}
