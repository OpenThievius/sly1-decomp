// SPDX-License-Identifier: CC0-1.0
// The constructor list g_constructorList that RunConstructorsOnce walks: its count (0x12), the static
// initializers of the files that have one (their _GLOBAL_$I$ functions), then a zero; after it,
// in the same run of words, the destructor list (its count, 3, the three exit functions, a zero)
// and the count of the frame information list (6), whose six objects g_frameInfoList lists, ending in
// a zero. g_destructorFunctions, the destructor list's first function, is a label inside
// g_constructorList (tlb.cpp takes its address). Its name is ours, after that role.
#include "common.h"
#include "functions/frame_info_registration.h"

extern u8 g_frameInfoObject0[], g_frameInfoObject1[], g_frameInfoObject2[], g_frameInfoObject3[], g_frameInfoObject4[], g_frameInfoObject5[];

void ConstructScreenTextStylesAtStartup();
extern "C" void ConstructScriptMachineStaticsAtStartup();
extern "C" void ConstructValuePoolsAtStartup();
extern "C" void ConstructBinocucomStaticsAtStartup();
extern "C" void ConstructCameraStaticColorAtStartup();
extern "C" void ConstructPortraitStaticColorAtStartup();
extern "C" void ResetPacketWriters();
extern "C" void ConstructDefaultOutlineColorAtStartup();
extern "C" void ConstructSelectionMenuStaticsAtStartup();
extern "C" void ConstructPauseMenuStaticsAtStartup();
extern "C" void ConstructSprintCaptionStyleAtStartup();
extern "C" void ConstructWarpMenuStaticsAtStartup();
extern "C" void ConstructLogoColorsAtStartup();
extern "C" void ConstructMovieRingSinkAtStartup();
extern "C" void ConstructControllableDefaultsAtStartup();
extern "C" void ConstructScratchpadTransfersAtStartup();
extern "C" void ConstructWorldLoadRequestGlobalAtStartup();
extern "C" void DestroyScriptMachineStaticsAtExit();
extern "C" void DestroyValuePoolsAtExit();

void* g_constructorList[26] = {
    (void*)0x12, (void*)ConstructScriptMachineStaticsAtStartup, (void*)ConstructValuePoolsAtStartup, (void*)ConstructBinocucomStaticsAtStartup,
    (void*)ConstructCameraStaticColorAtStartup, (void*)ResetPacketWriters, (void*)ConstructDefaultOutlineColorAtStartup, (void*)ConstructSelectionMenuStaticsAtStartup,
    (void*)ConstructLogoColorsAtStartup, (void*)ConstructMovieRingSinkAtStartup, (void*)ConstructControllableDefaultsAtStartup, (void*)ConstructPauseMenuStaticsAtStartup,
    (void*)ConstructScreenTextStylesAtStartup, (void*)ConstructScratchpadTransfersAtStartup, (void*)ConstructSprintCaptionStyleAtStartup, (void*)ConstructWorldLoadRequestGlobalAtStartup,
    (void*)ConstructPortraitStaticColorAtStartup, (void*)ConstructWarpMenuStaticsAtStartup, (void*)RegisterProgramFrameInfo, NULL,
    (void*)3, (void*)DestroyScriptMachineStaticsAtExit, (void*)DestroyValuePoolsAtExit, (void*)ReleaseProgramFrameInfo, NULL,
    (void*)6
};

// The frame information of the six objects that have it (the libraries' C++ files: allocate.cpp,
// exception.cpp, new_handler.cpp, type_info.cpp and the two before them), which
// RegisterProgramFrameInfo hands to the runtime, ending in a zero.
u8* g_frameInfoList[7] = { g_frameInfoObject0, g_frameInfoObject1, g_frameInfoObject2, g_frameInfoObject3, g_frameInfoObject4, g_frameInfoObject5, NULL };
