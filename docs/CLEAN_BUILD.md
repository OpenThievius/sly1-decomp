# The clean build

    python3 tools/build.py --clean        # build/us/clean/SCUS_971.98

The matching build (`tools/build.py`, checked by `tools/verify.py`) takes the functions that are
original assembly (config/us/original_asm.tsv) from the disassembly of your disc, so that the
executable is retail's byte for byte. The clean build is a second build of the US executable that
takes no code from the disassembly. It is not retail's executable and is never checked against it;
it is the same game, from the C of `src/` and the files of `src/clean/`.

## What it changes

- **Original assembly.** Every whole file is compiled with `SLY1_CLEAN` defined, which makes
  `ASM_FUNC` and the linker remnants' markers empty (include/asm_func.h). Each function marked
  `ASM_FUNC` is defined instead by a file of `src/clean/`, at the path of its shared file:
  `src/clean/lib/memory_copy.c` defines the original assembly of `src/lib/memory_copy.cpp`. A C or
  C++ file is compiled with its shared file's compiler and flags; a `.s` file is assembled with
  GNU as. `tools/build.py --clean` fails if a file of `src/clean/` leaves out an original assembly
  function (or one splat names by address, such as func_001FAD68 inside ResumeFromSavedContext),
  or if two define the same one.
- **Linker remnants.** The 152 leftovers of stripped functions are left out: nothing reaches them.
- **Layout.** The link is the matching build's (tools/c_layout.py), with no address pins: each
  file follows the one before it, and the functions of `src/clean/` go after the last code. The
  program entry's names (`_bss_start`, `_stack`, `_stack_size`, `_end`) are set by the script.
  The game's four code checksums are computed again after the link, as for any edited build.
- **Headers.** The ELF header is written from the ELF and MIPS ABI specifications
  (tools/build.py, `CLEAN_ELF_HEADER`), the section header table is left out, and the padding
  after `.gcc_except_table` is zeros.

What the clean build still takes from your disc is the `.vutext` section: the VU
microprograms (21,840 bytes), which are not C and which the renderer needs.

## The files of src/clean/

They are not the matching build's source, and the matching rules (AGENTS.md, "Plain C++") do
not bind them: what binds them is doing what retail's function does. Plain C where C can say it;
assembly, inline or a `.s` file, only for what C cannot express (system calls, `di`/`ei`, cache
operations, `eret`, COP0 and VU0 control registers, and the program entry, which runs before any
C can) or cannot do fast enough for the game (the movies' motion compensation). Each function is
written from what it does, never pasted from the disassembly, with a comment saying so and why
any assembly is needed. Only public sources are cited: never Sony's manuals, which are
confidential.

| File | Functions | How |
|---|---|---|
| lib/memory_compare.c, memory_copy.c, memory_move.c, memory_set.c, string_compare.c, strncpy.c | CompareMemory, CopyBytes, MoveMemory, FillMemory, CompareStrings, CopyStringBounded | C; 8-byte words where retail uses 16 |
| lib/mpeg_motion_compensation.c | the 16 prediction routines, AddAndClampMacroblock, ClampMacroblock | C on 128-bit values with one-instruction helpers for the EE's multimedia instructions (within 1.08 times retail's instruction count): written one pixel at a time in C, the movies ran several times too slowly to keep up with their sound |
| lib/graph.c | ResetGsPaths, WaitGsPaths, DefineClearPacket | C, with one-instruction helpers for VU0's control registers and `sync` |
| lib/command_channel.cpp, lib/pad.c | WriteBackDataCacheRange, InvalidateDataCacheRange | C around one-instruction `cache` helpers |
| lib/global_constructors.cpp | ResumeFromSavedContext, and the constructor walk at func_001FAD68 | an exception return: a saved context of our own layout (a C struct), restored by a file-scope asm block generated from a register list, its handler entry kept at +0x40 (which the kernel patch installs); the walk in C |
| lib/iop_reset.s | DisableInterrupts, EnableInterrupts and two kernel calls | assembly |
| lib/system_calls.s, patch_installer_1/2/3.s, tlb.s | the kernel call stubs | assembly |
| main/entry.cpp | EnterProgram, EndMainThread, ExitProgram | C, but for a six-instruction prologue that sets `$gp` and a boot stack (nothing in C can run before): the C clears `.bss` and the stack, makes the main thread and heap with kernel calls, then runs the game |

Each function was checked against retail's: the computing ones by running retail's instructions
in a simulator and the new code side by side on thousands of random and edge-case inputs (equal
in every case), the system ones by a written comparison of what each instruction does.

## Checking it runs

In PCSX2, boot `build/us/clean/SCUS_971.98` with your disc for its data
(`pcsx2-qt -elf build/us/clean/SCUS_971.98 -- <disc image>`). On 2026-12-09 it reached the title
screen in the same time as the matching build (19.5 s to the end of the boot videos, 36 s to
frame 1000), ran at 60 frames a second with the game's three code checks passing
(`g_memoryChecksumFailed`, `g_codeChecksumFailed`, `g_movieChecksumFailed` all 0), and played a
movie with the same picture, speed and sound as the matching build.

To find which replacement a difference in behavior comes from, take a file's original assembly
from the disassembly after all: `python3 tools/build.py --clean --retail-asm src/lib/pad.c`
(repeatable).
