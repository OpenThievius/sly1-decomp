// SPDX-License-Identifier: CC0-1.0
// PAL's StartStreamedVoice takes one more argument (a 0 before the final 1).
s32 StartStreamedVoice(s32 location, s32 word1, s32 word2Low, s32 word3Low, s32 word2High, s32 word3High, s32 word4, s32 word5, s32 word6, s32 word7);

void OpenKeyRecord(KeyRecord* self)
{
    if (g_streamVoiceLocked != 0) {
        return;
    }
    // The stream's disc location, each word kept XORed with a mask; none, no stream.
    KeyId l;
    KeyId* p;
    if (HasStreamVoice() != 0) {
        StopStreamVoice();
    }
    p = &l;
    ClearKeyId(p);
    s32 r = 0;
    if (self != 0) {
        s32 b = self->wordB ^ self->maskB;
        p->second = b;
        l.first = self->wordA ^ self->maskA;
        r = b != 0;
    }
    if (r == 0) {
        return;
    }
    s32 h = StartStreamedVoice(l.first, 0, 0, 0, 0x400, 0, 2, 0, 0, 1);
    if (h == 0) {
        return;
    }
    g_streamVoice = h;
    g_streamVoicePending = 1;
    RequestStreamCallback(h, ClearStreamVoicePending, (u32)h);
}
