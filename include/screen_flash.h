// SPDX-License-Identifier: CC0-1.0
// the screen flash: a timed full-screen color that fades in, holds and fades out, which only a
// script starts (StartScriptScreenFlash, property 0x10B). The 0x60-byte record DrawScreenFill and
// UpdateScreenFlash (effect_spawner.cpp) take as the first parameter (RemoveFromList takes it out
// of its list): a method table at +0, three colors and the times to go from the first to the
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
// - a one-frame black in Last Call and a white flash under Mz. Ruby in A Deadly Dance. The record
//   is 0x60 bytes.
#ifndef SCREEN_FLASH_H
#define SCREEN_FLASH_H

#include "shapes.h"
#include "base_object.h"    // ListLink

struct ScreenFlash;
typedef void (*DrawHook)(ScreenFlash* self, void* camera, s32 transform);

// Where a screen flash's full-screen fill is drawn (ScreenFlash::mode, UpdateScreenFlash).
enum ScreenFlashMode {
    SCREEN_FLASH_BACKGROUND = 0,    // behind the scene, in DRAW_GROUP_BACKGROUND
    SCREEN_FLASH_OVERLAY = 1,       // over the scene, in DRAW_GROUP_OVERLAY
};

struct ScreenFlash {
    DrawHook* methods;      // its method table (RunWorldFrameLists calls slot DRAW_HOOK_SLOT to draw it)
    u8 reserved[48];
    ListLink link;          // in World::runningScreenFlashes (StartScreenFlash)
    Rgba startColor;       // UpdateScreenFlash
    Rgba holdColor;
    Rgba endColor;
    f32 fadeInTime;         // startColor to holdColor
    f32 holdTime;
    f32 fadeOutTime;        // holdColor to endColor
    f32 startTime;          // UpdateScreenFlash subtracts it from the clock; StartScreenFlash sets it
    s32 mode;               // a ScreenFlashMode: the draw group of its fill
    s32 running;            // StartScreenFlash sets 1, UpdateScreenFlash clears it at the end
};

#endif
