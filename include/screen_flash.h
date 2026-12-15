// SPDX-License-Identifier: CC0-1.0
// Class 0x91, the screen flash: a timed full-screen color that fades in, holds and fades out, which
// only a script starts (StartScriptScreenFlash, property 0x10B). The 0x60-byte record DrawScreenFill
// and UpdateScreenFlash (effect_spawner.cpp) take as the first parameter (RemoveFromList takes it
// out of its list): a method table at +0, three colors and the times to go from the first to the
// second, hold the second and go to the third, then the start time. The levels use it for:
// - the checkpoint's photo flash: 43 of the 51 signal repeaters hold one (pale blue to a near-white
//   flash at about 70%, 0.14 s in all); the repeater's activation animation shows a model of its
//   own for a moment, and that model's script starts the flash when it is added to the tree;
// - the Stun power-up's flash bang: one under Sly in every level that places him (white from full
//   to 40% in 0.08 s, gone 0.2 s later), started by a clip event of his stun animation (stunAnim);
// - explosions of A Perilous Ascent, Duel by the Dragon, Rapid Fire Assault and The King of the
//   Hill (blue to white to black, at 26% or 13%, over 1.2 s), started by the explosive's script;
// - short pale-yellow flashes started by a state graph's animations in A Stealthy Approach,
//   Prowling the Grounds, Into the Machine, Sinking Peril and A Strange Reunion [inference:
//   lightning, four of them on the Isle of Wrath];
// - a one-frame black in Last Call and a white flash under Mz. Ruby in A Deadly Dance.
// Written for this project from what the game's code does. The views end at 0x60; no code shows
// the size.
#ifndef SCREEN_FLASH_H
#define SCREEN_FLASH_H

#include "shapes.h"

struct ScreenFlash;
typedef void (*DrawHook)(ScreenFlash* self, void* camera, s32 transform);

struct ScreenFlash {
    DrawHook* methods;      // 0x00: its method table (RunWorldFrameLists calls slot DRAW_HOOK_SLOT to draw it)
    u8 reserved[0x3C - 0x04];
    Rgba4 startColor;       // 0x3C: UpdateScreenFlash
    Rgba4 holdColor;        // 0x40
    Rgba4 endColor;         // 0x44
    f32 fadeInTime;         // 0x48: startColor to holdColor
    f32 holdTime;           // 0x4C
    f32 fadeOutTime;        // 0x50: holdColor to endColor
    f32 startTime;          // 0x54: UpdateScreenFlash subtracts it from the clock; StartScreenFlash sets it
    s32 mode;               // 0x58: 0 or 1; picks the request's mode (1 or 0x10)
    s32 running;            // 0x5C: StartScreenFlash sets 1, UpdateScreenFlash clears it at the end
};

#endif
