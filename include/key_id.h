// SPDX-License-Identifier: CC0-1.0
// Two words ClearKeyId clears (FillMemory, 8 bytes), and which OpenSectorStreamRange and
// OpenBufferedSectorStreamRange take as their second parameter: the identity of an IdentityKey (identity_key.h),
// words 0 ^ 5 and 1 ^ 7 of it (WriteMemoryCardKeyedFile and PlayMovie inline the filling).
// WriteMemoryCardKeyedFile, PlayMovie, EnsureSoundBankLoaded and RunPendingWorldLoad keep one on their stacks.
// Written for this project from what the game's code does.
#ifndef KEY_ID_H
#define KEY_ID_H

#include "common.h"

struct KeyId {
    union {
        s32 first;          // WriteMemoryCardKeyedFile, EnsureSoundBankLoaded (s32), OpenBufferedSectorStreamRange (the start sector)
        u32 k0;             // PlayMovie (u32)
    };
    union {
        s32 second;
        u32 k1;
    };
};

typedef char check_KeyId[sizeof(KeyId) == 8 ? 1 : -1];

#endif
