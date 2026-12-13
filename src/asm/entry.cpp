// SPDX-License-Identifier: CC0-1.0
// The build's original-assembly functions of src/game/entry.cpp: the program's entry
// EnterProgram, the exit ExitProgram, and EndMainThread, the main thread's return address.
// Written for this project from what retail's entry does (the C library's start-up of a PS2
// program: clear .bss, make the main thread and the heap, start the kernel library, run the
// game), in our own structure.
//
// EnterProgram is the ELF's entry point. It is a short assembly prologue, because nothing of C
// can run before $gp and $sp hold something, and because C cannot change $sp under itself:
//   1. $gp gets the program's global pointer (g_globalPointer), and $sp a boot stack, the
//      BOOT_STACK_SIZE bytes above _end: memory past the program that nothing uses yet (the
//      heap starts there, and is set up later). No stack of the program's own exists yet: the
//      main thread's lies in .bss, which is cleared next.
//   2. SetUpMainThread (C, on the boot stack) clears .bss and makes the main thread, and
//      returns the stack pointer the kernel gives it.
//   3. $sp takes that stack pointer, and the prologue jumps to RunProgram (C), which does all
//      the rest and never returns.
// The order of step 2 is the kernel's: the main thread's stack and the block the kernel writes
// the program's arguments into (g_programArguments) both lie in .bss, so .bss is cleared before
// the kernel makes the thread, not after [inference: the kernel fills the block as it makes the
// thread; the entry only reads it afterwards].
//
// The kernel calls without a stub in src/sdk/system_calls.cpp (system calls 0x3C, 0x3D and
// 0x23) have stubs of the same form here, at file scope: C cannot issue `syscall`.
//
// Symbols the linker script defines (tools/c_layout.py; retail's values in brackets):
//   _bss_start   start of .bss, 16-byte aligned                                  [0x27B300]
//   _stack       lowest address of the main thread's stack, inside .bss           [0x62C700]
//   _stack_size  the stack's size, an absolute symbol                             [0x20000]
//   _end         _stack + _stack_size: the end of .bss and the start of the heap  [0x64C700]
//
// The assembler the compiler runs (GNU as 2.9-ee-991111b) knows registers by number only: $2 is
// $v0, $3 $v1, $28 $gp, $29 $sp and $31 $ra.
#include "common.h"
#include "functions/command_channel.h"
#include "functions/iop_reset.h"
#include "functions/main_loop.h"

#define STRINGIFY_(x) #x
#define STRINGIFY(x) STRINGIFY_(x)

// The boot stack's size: SetUpMainThread's frame and the stub it calls need far less.
#define BOOT_STACK_SIZE 0x400

extern "C" u8 _bss_start[];
extern "C" u8 _stack[];
extern "C" u8 _stack_size[];
extern "C" u8 _end[];

extern u8 g_globalPointer[];

// The block the kernel writes the program's arguments into when it makes the main thread: their
// count, then the words RunMainLoop takes (an address of them, as RunMainLoop declares it), with
// room for the 0x148 bytes the kernel may write.
struct ProgramArguments {
    s32 count;
    s32 words[81];
};
extern "C" {
ProgramArguments g_programArguments __attribute__((aligned(128)));
}

extern "C" s32 EnableInterrupts(void);
extern "C" void SyncDataCache(s32 mode);
extern "C" void EndMainThread(void);

// System call 0x3C: makes the calling program's main thread with the global pointer, the stack
// (base and size) and the argument block given, returning to `end` when its code returns, and
// gives back the stack pointer the thread is to use.
extern "C" u8* KernelSetUpMainThread(u8* globalPointer, u8* stack, s32 stackSize,
                                     ProgramArguments* arguments, void (*end)(void));
// System call 0x3D: the heap starts at `start`; a size of -1 gives it the rest of memory
// [inference: the kernel's meaning of -1, as retail passes it].
extern "C" void KernelSetUpHeap(u8* start, s32 size);
// System call 0x23: ends the calling thread. It does not return.
extern "C" void KernelEndThread(void) __attribute__((noreturn));

// One kernel call: the call number into $v1, `syscall`, the result back in $v0, as the stubs of
// src/asm/system_calls.s. The arguments stay in $4 to $8 where the caller put them.
#define KERNEL_CALL(name, number) \
    "\t.align 3\n" \
    #name ":\n" \
    "\tli $3, " #number "\n" \
    "\tsyscall\n" \
    "\tjr $31\n" \
    "\tnop\n"

__asm__(
    "\t.text\n"
    "\t.set noreorder\n"
    // EnterProgram (see the top of the file).
    "\t.globl EnterProgram\n"
    "\t.type EnterProgram, @function\n"
    "\t.align 3\n"
    "EnterProgram:\n"
    "\tla $28, g_globalPointer\n"                            // $gp: g_globalPointer
    "\tla $29, _end + " STRINGIFY(BOOT_STACK_SIZE) "\n" // $sp: the boot stack
    "\tjal SetUpMainThread\n"
    "\tnop\n"
    "\tmove $29, $2\n"                                  // $sp: the main thread's
    "\tj RunProgram\n"
    "\tnop\n"
    "\t.size EnterProgram, . - EnterProgram\n"
    KERNEL_CALL(KernelSetUpMainThread, 0x3C)
    KERNEL_CALL(KernelSetUpHeap, 0x3D)
    KERNEL_CALL(KernelEndThread, 0x23)
    "\t.set reorder\n");

// Sets every byte of [start, end) to zero; both are 8-byte aligned.
static void ZeroRange(u8* start, u8* end)
{
    for (u64* at = (u64*)start; at < (u64*)end; at++)
        *at = 0;
}

// EnterProgram's first part, on the boot stack: clears .bss (the main thread's stack and the
// argument block with it), then makes the main thread and returns its stack pointer.
extern "C" u8* SetUpMainThread(void)
{
    ZeroRange(_bss_start, _end);
    return KernelSetUpMainThread(g_globalPointer, _stack, (s32)_stack_size, &g_programArguments,
                                 EndMainThread);
}

// EnterProgram's second part, on the main thread's stack. The order is retail's:
//   - the boot stack is cleared, so that the heap's start holds zeros as retail leaves it (its
//     clear of .bss runs 16 bytes past _end) and nothing of the boot stack stays behind;
//   - the heap is set up before the kernel library starts, which may use it [inference];
//   - the whole data cache is written back once the clears above are done;
//   - interrupts are enabled only once the kernel library has installed its handlers;
//   - RunMainLoop gets the arguments the kernel wrote. It never returns; were it to, the
//     program would end with status 0 (retail passes on whatever RunMainLoop leaves in $v0).
extern "C" void RunProgram(void)
{
    ZeroRange(_end, _end + BOOT_STACK_SIZE);
    KernelSetUpHeap(_end, -1);
    InitKernelLibrary();
    SyncDataCache(0);
    EnableInterrupts();
    RunMainLoop(g_programArguments.count, (s32)g_programArguments.words);
    TerminateProgram(0);
}

// Ends the program with status 0, whatever status it is given (the C library's abort passes 1),
// as retail does.
extern "C" void ExitProgram(s32 status)
{
    TerminateProgram(0);
}

// Where the main thread goes if its code returns (it never does: RunProgram leaves through
// TerminateProgram). Ends the thread.
extern "C" void EndMainThread(void)
{
    KernelEndThread();
}
