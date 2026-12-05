// SPDX-License-Identifier: CC0-1.0
// PAL picks an id from a word table and resolves it with a PAL-only function instead of indexing 32-byte slots.
extern s32 g_randomVoiceIds[];
KeyRecord* GetLoadedKeyRecord(s32 id);

// With a 20 in 100 chance, when voices are enabled and none is playing, opens one of six stream
// voice keys at random (by its id in PAL's table) and marks the voice pending.
void StartRandomStreamVoice(TargetFollower* self)
{
    s32 roll;
    s32* voiceIds;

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
    voiceIds = g_randomVoiceIds;
    roll = RandomIntInRange(0, 6);
    OpenKeyRecord(GetLoadedKeyRecord(voiceIds[roll]));
    self->voicePending = 1;
}
