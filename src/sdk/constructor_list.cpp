// SPDX-License-Identifier: CC0-1.0
// The constructor list g_constructorList that RunConstructorsOnce walks: its count (0x12), the static
// initializers of the files that have one (their _GLOBAL_$I$ functions), then a zero; after it,
// in the same run of words, the destructor list (its count, 3, the three exit functions, a zero)
// and the count of the frame information list (6), whose six objects g_frameInfoList lists, ending in
// a zero, to the end of .data. g_destructorFunctions, the destructor list's first function, is a label inside
// g_constructorList (tlb.cpp takes its address): only an object starting there would be aligned to 8,
// which 0x27B184 is not. Its name is ours, after that role (it was the window file 001F8000.cpp).
#include "common.h"
#include "functions/portrait_arc.h"
#include "functions/frame_info_registration.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"

extern u8 g_frameInfoObject0[], g_frameInfoObject1[], g_frameInfoObject2[], g_frameInfoObject3[], g_frameInfoObject4[], g_frameInfoObject5[];

extern "C" void ConstructScriptMachineStaticsAtStartup();
extern "C" void ConstructValuePoolsAtStartup();
extern "C" void ConstructBinocucomStaticsAtStartup();
extern "C" void ConstructCameraStaticColorAtStartup();
extern "C" void ConstructDefaultOutlineColorAtStartup();
extern "C" void ConstructBoxStylesAtStartup();
extern "C" void ConstructMenuBoxStyleAtStartup();
extern "C" void ConstructSprintCaptionStyleAtStartup();
extern "C" void ConstructWarpTextStyleGlobalsAtStartup();
extern "C" void ConstructTriangleGroupColorsAtStartup();
extern "C" void ConstructMovieRingSinkAtStartup();
extern "C" void ConstructSwitchedColliderDefaultsAtStartup();
extern "C" void ConstructScratchpadTransfersAtStartup();
extern "C" void ConstructWorldLoadRequestGlobalAtStartup();
extern "C" void DestroyScriptMachineStaticsAtExit();
extern "C" void DestroyValuePoolsAtExit();

void* g_constructorList[26] = {
    (void*)0x12, (void*)ConstructScriptMachineStaticsAtStartup, (void*)ConstructValuePoolsAtStartup, (void*)ConstructBinocucomStaticsAtStartup,
    (void*)ConstructCameraStaticColorAtStartup, (void*)ResetPacketWriters, (void*)ConstructDefaultOutlineColorAtStartup, (void*)ConstructBoxStylesAtStartup,
    (void*)ConstructTriangleGroupColorsAtStartup, (void*)ConstructMovieRingSinkAtStartup, (void*)ConstructSwitchedColliderDefaultsAtStartup, (void*)ConstructMenuBoxStyleAtStartup,
    (void*)ConstructScreenTextStylesAtStartup, (void*)ConstructScratchpadTransfersAtStartup, (void*)ConstructSprintCaptionStyleAtStartup, (void*)ConstructWorldLoadRequestGlobalAtStartup,
    (void*)ConstructGrayColorAtStartup, (void*)ConstructWarpTextStyleGlobalsAtStartup, (void*)RegisterProgramFrameInfo, NULL,
    (void*)3, (void*)DestroyScriptMachineStaticsAtExit, (void*)DestroyValuePoolsAtExit, (void*)ReleaseProgramFrameInfo, NULL,
    (void*)6
};

// The frame information of the six objects that have it (the libraries' C++ files: allocate.cpp,
// exception.cpp, new_handler.cpp, type_info.cpp and the two before them), which
// RegisterProgramFrameInfo hands to the runtime, ending in a zero.
u8* g_frameInfoList[7] = { g_frameInfoObject0, g_frameInfoObject1, g_frameInfoObject2, g_frameInfoObject3, g_frameInfoObject4, g_frameInfoObject5, NULL };
