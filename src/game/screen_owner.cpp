// SPDX-License-Identifier: CC0-1.0
// Which part of the game has the screen (screen_owner.h).
#include "common.h"
#include "kernel_calls.h"
#include "screen_owner.h"
#include "functions/screen_owner.h"

s32 g_screenOwner = SCREEN_OWNER_NONE;

// Hands the screen over to another part of the game (ScreenOwner), once the data cache is written back.
void SetScreenOwner(s32 owner)
{
    if (g_screenOwner != owner) {
        SyncCache(CACHE_WRITE_BACK_DATA);
        g_screenOwner = owner;
    }
}

// Leaves the screen without an owner, whoever had it.
void ClearScreenOwner(s32 owner)
{
    g_screenOwner = SCREEN_OWNER_NONE;
}
