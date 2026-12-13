/* SPDX-License-Identifier: CC0-1.0 */
/* Names the compiler uses for what the source defines under a name of its own, and names the
   source uses for what the compiler makes. us.ld and eu.ld include this script. */

/* The compiler's runtime: GCC 2.95 calls these routines by fixed names (soft-float doubles,
   64-bit division, the C++ exception and allocation support, the fill it clears an aggregate
   with); src/sdk/ defines them under names that say what they do. */
PROVIDE(dpadd = AddDoubles);
PROVIDE(dpsub = SubtractDoubles);
PROVIDE(dpmul = MultiplyDoubles);
PROVIDE(dpcmp = CompareDoubles);
PROVIDE(dptofp = ConvertDoubleToFloat);
PROVIDE(fptodp = ConvertFloatToDouble);
PROVIDE(litodp = ConvertS32ToDouble);
PROVIDE(__divdi3 = DivideSigned64);
PROVIDE(__moddi3 = RemainderSigned64);
PROVIDE(__udivdi3 = DivideUnsigned64);
PROVIDE(__umoddi3 = RemainderUnsigned64);
PROVIDE(memset = FillMemory);
PROVIDE(__builtin_new = AllocateObjectMemory__FUi);
PROVIDE(__builtin_vec_new = AllocateOrThrow__FUi);
PROVIDE(__builtin_delete = FreeObjectMemory__FPv);
PROVIDE(__pure_virtual = HandleAbstractCall);
PROVIDE(__eh_alloc = AllocateRuntimeBlockOrTerminate__FUi);
PROVIDE(__cp_push_exception = PushThrownException__FPvPC9type_infoT0);
PROVIDE(__cp_pop_exception = PopThrownException__FP15ThrownException);
PROVIDE(__throw = RethrowActiveException);
PROVIDE(__rethrow = RethrowActiveException);
PROVIDE(__start_cp_handler = BeginCatchHandler__Fv);
PROVIDE(__uncatch_exception = AbandonCatchHandler__Fv);
PROVIDE(__check_eh_spec = CheckExceptionSpecification__FiPPv);
PROVIDE(__terminate = InvokeTerminateHandler__Fv);
PROVIDE(terminate__Fv = InvokeTerminateHandler__Fv);

/* The static initializers and finalizers GCC writes at the end of a file with global objects
   (named after the file's first global), which g_constructorList (src/sdk/constructor_list.cpp)
   runs at start and at exit. */
ConstructScriptMachineStaticsAtStartup = "_GLOBAL_$I$g_markStacks";
DestroyScriptMachineStaticsAtExit = "_GLOBAL_$D$g_markStacks";
ConstructValuePoolsAtStartup = "_GLOBAL_$I$g_valueNodePool";
DestroyValuePoolsAtExit = "_GLOBAL_$D$g_valueNodePool";
ConstructBinocucomStaticsAtStartup = "_GLOBAL_$I$g_binocucomStickLabelOffset";
ConstructCameraStaticColorAtStartup = "_GLOBAL_$I$g_cameraResetPosition";
ConstructDefaultOutlineColorAtStartup = "_GLOBAL_$I$g_defaultOutlineColor";
ConstructBoxStylesAtStartup = "_GLOBAL_$I$StartSouvenirDisplay__FP15SouvenirDisplay";
ConstructTriangleGroupColorsAtStartup = "_GLOBAL_$I$g_triangleGroupGray";
ConstructMovieRingSinkAtStartup = "_GLOBAL_$I$g_contactListObjectLinks";
ConstructSwitchedColliderDefaultsAtStartup = "_GLOBAL_$I$g_followZRamp";
ConstructMenuBoxStyleAtStartup = "_GLOBAL_$I$g_pauseMenuCandidates";
ConstructScratchpadTransfersAtStartup = "_GLOBAL_$I$g_sprTransfers";
ConstructSprintCaptionStyleAtStartup = "_GLOBAL_$I$g_levelCredits0100";
ConstructWorldLoadRequestGlobalAtStartup = "_GLOBAL_$I$g_followCameraMoveCooldown";
ConstructWarpTextStyleGlobalsAtStartup = "_GLOBAL_$I$g_warpMenuUnavailableScale";

/* The exception frame information of the six files built with exceptions, which g_frameInfoList
   (src/sdk/constructor_list.cpp) hands the runtime: GCC names each after the file's first
   global. */
g_frameInfoObject0 = "_GLOBAL_$F$AllocateOrThrow__FUi";
g_frameInfoObject1 = "_GLOBAL_$F$g_terminateHandler";
g_frameInfoObject2 = "_GLOBAL_$F$InvokeTerminateHandler__Fv";
g_frameInfoObject3 = "_GLOBAL_$F$g_noThrow";
g_frameInfoObject4 = "_GLOBAL_$F$_$_9type_info";
g_frameInfoObject5 = "_GLOBAL_$F$before__C9type_infoRC9type_info";

/* Fields of src/game/common_globals.cpp's globals that the source names on their own: each value
   pool's payload base (FreeListPool's second word), and the episodes of the saved progress. */
g_vectorPayloadBase = g_vectorPayloadPool + 4;
g_matrixPayloadBase = g_matrixPayloadPool + 4;
g_quadraticPayloadBase = g_quadraticPayloadPool + 4;
g_pairPayloadBase = g_pairPayloadPool + 4;
g_triplePayloadBase = g_triplePayloadPool + 4;
g_saveEpisodes = g_saveDataBlock + 0x10;
