/* SPDX-License-Identifier: CC0-1.0 */
/* Names the compiler uses for what the source defines under a name of its own, and names the
   source uses for what the compiler makes. link/sly1.ld includes this script. */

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

/* Fields of globals that the source names on their own: each value
   pool's payload base (FreeListPool's second word), and the episodes of the saved progress. */

/* Three fields that some functions read as variables of their own: read as members, the compiler
   schedules their loads against the stores around them otherwise. */
g_gameTime = g_gameClock + 0x4;                 /* GameClock::time */
g_padConnectionMode = g_padRecord + 0x14;       /* PadRecord::connectionMode */
g_memoryCardNewestSlot = g_memoryCard + 0x4F48; /* MemoryCard::newestSlot */
