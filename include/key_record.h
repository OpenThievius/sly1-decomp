// SPDX-License-Identifier: CC0-1.0
// The 0x20-byte slots StartStreamVoice (sound_system.cpp) takes as the first parameter: the six at
// g_hideoutChoiceSounds, the one at g_hideoutEnteredEpisodeSound (selection_menus.cpp, SetHideoutChoice) and the one at g_pauseStreamKey.
// Written for this project from what retail's code does (matching/build/swarm/st3/groups.tsv, g1915). The
// labels give the size: g_hideoutChoiceSounds runs 0xC0 bytes, g_hideoutEnteredEpisodeSound and g_pauseStreamKey 0x20. The tables
// of fixed keys are KeyRecords too: g_soundBankKeys (EnsureSoundBankLoaded reads them as wordA ^ maskA and
// wordB ^ maskB), g_memoryCardIconKey and g_streamVoiceKeys.
#ifndef KEY_RECORD_H
#define KEY_RECORD_H

#include "common.h"

struct KeyRecord {
    s32 wordA;             // 0x00: StartStreamVoice (xor maskA gives the id word)
    s32 wordB;             // 0x04: StartStreamVoice (xor maskB; only its non-zero is tested)
    s32 idA;               // 0x08: with idB, what identifies the key (identity_key.h: w[2] ^ w[6];
                           // LoadLevelMusic compares two banks' idA ^ idB)
    s32 noiseA;            // 0x0C: a random word between the masked ones; nothing reads it
    s32 noiseB;            // 0x10: the same
    s32 maskA;             // 0x14: StartStreamVoice
    s32 idB;               // 0x18
    s32 maskB;             // 0x1C: StartStreamVoice
};

typedef char check_KeyRecord[sizeof(KeyRecord) == 0x20 ? 1 : -1];

#ifdef VERSION_EU
// PAL: the key record ids GetLoadedKeyRecord takes (SetHideoutChoice, 0x16B8F8); PAL has no
// default record.
extern s32 g_hideoutChoiceSounds[6];
#else
extern KeyRecord g_hideoutChoiceSounds[6];
extern KeyRecord g_hideoutEnteredEpisodeSound;
#endif
extern KeyRecord g_pauseStreamKey;

#endif
