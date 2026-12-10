# The clean build

    python3 tools/build.py --clean        # build/us/clean/SCUS_971.98
    python3 tools/build.py --clean --vu-source FILE   # with another VU section source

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
  What the link needs of retail's layout comes from config/us/clean/ (tools/clean_layout.py),
  never from splat's output: splat's linker script as the skeleton, the names splat gives
  addresses outside its labels, and every data label with its address, its alignment and, where
  it holds only zeros, its size. A label no C global covers is defined from its row as zeros (the
  179 of `.bss` that no C defines, and one 64-byte block of `.rodata`); the build fails if one
  that holds anything else would need it.
  The game's four code checksums are computed again after the link, as for any edited build.
- **Headers.** The ELF header is written from the ELF and MIPS ABI specifications
  (tools/build.py, `CLEAN_ELF_HEADER`), the section header table is left out, and the padding
  after `.gcc_except_table` is zeros.
- **VU microprograms.** The `.vutext` section is assembled by tools/vu.py from
  `src/clean/vu/section.vsm` (docs/VU_MICROCODE.md): the two startup DMA chains and the two blocks
  the draws send, around our own microprograms, which it includes from the files beside it
  (`vu0.vsm`, `vu1_startup.vsm`, `group_main.vsm` and `group_finish.vsm` as one image,
  `alternate.vsm`). It goes where retail's section was. The six names the EE gives the section's
  parts and the 32 VU1 entries it passes to MSCAL (`D_0000XXXX`) take the values of the source's
  labels, through config/names/: the script assigns them no retail value, and the build fails if
  the C refers to one the source does not export. The clipper's guard-band constant, the one
  value the versions' sections differ in, is chosen by `.if VERSION_EU` in the section source.

The clean build takes nothing from your disc's executable, and needs neither the disc nor
anything made from it: a checkout with the `toolchain` link (and `wibo`, or another runner)
builds it. Run `python3 tools/clean_layout.py --check` after `tools/setup_asm.py` to see that
config/us/clean/ still agrees with the disassembly, and `python3 tools/clean_layout.py` to write
it again when splat's configuration changes.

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
| lib/memory_compare.c, memory_copy.c, memory_move.c, memory_set.c, string_compare.c, strncpy.c | CompareMemory, CopyBytes, MoveMemory, FillMemory, CompareStrings, CopyStringBounded | C on 8- and 16-byte words, with one-instruction helpers for the EE's multimedia instructions where C has no form (building a fill pattern, comparing 16 bytes); faster than retail's at the sizes and alignments the game's callers use, much faster on unaligned ones |
| lib/mpeg_motion_compensation.c | the 16 prediction routines, AddAndClampMacroblock, ClampMacroblock | C on 128-bit values with one-instruction helpers for the EE's multimedia instructions, 0.75 to 0.98 times retail's cycles in the cost model below: written one pixel at a time in C, the movies ran several times too slowly to keep up with their sound |
| lib/graph.c | ResetGsPaths, WaitGsPaths, DefineClearPacket | C, with one-instruction helpers for VU0's control registers and `sync` |
| lib/command_channel.cpp, lib/pad.c | WriteBackDataCacheRange, InvalidateDataCacheRange | C around one-instruction `cache` helpers, eight lines to a pair of `sync`s |
| lib/global_constructors.cpp | ResumeFromSavedContext, and the constructor walk at func_001FAD68 | an exception return: a saved context of our own layout (a C struct), restored by a file-scope asm block generated from a register list, its handler entry kept at +0x40 (which the kernel patch installs); the walk in C |
| lib/iop_reset.s | DisableInterrupts, EnableInterrupts and two kernel calls | assembly |
| lib/system_calls.s, patch_installer_1/2/3.s, tlb.s | the kernel call stubs | assembly |
| main/entry.cpp | EnterProgram, EndMainThread, ExitProgram | C, but for a six-instruction prologue that sets `$gp` and a boot stack (nothing in C can run before): the C clears `.bss` and the stack, makes the main thread and heap with kernel calls, then runs the game |
| vu/vu0.vsm, vu1_startup.vsm, group_main.vsm, group_finish.vsm, alternate.vsm | the VU0 programs, the VU1 startup, the group program (prologues, skinning, morphs, lighting, tails; finishing, clipper, range record) and the alternate program (particles, morph targets) | VU microcode of our own structure, assembled by tools/vu.py; no run of five or more instruction pairs equals retail's. The VU0 particle step keeps retail's arithmetic on retail's cycles: FilterParticleVerticesVu0 stores two of its results without waiting for it, so the EE races it |

Each function was checked against retail's: the computing ones by running retail's instructions
in a simulator and the new code side by side on thousands of random and edge-case inputs (equal
in every case), the system ones by a written comparison of what each instruction does. The
microprograms were run side by side in tools/vu.py's simulator on 133 scenarios and on two real
frames of four PCSX2 savestates (`scenarios --variants`, `replay`): equal output everywhere but
the unused w word of some particle packets' ST quadwords, which the GS ignores, and none of the
hardware hazards the simulator checks (docs/VU_MICROCODE.md) in our code that retail lacks.

Speed was measured the same way, side by side. For the EE's C, by a cost model run on the
instructions each executes: two-way in-order issue (at most one load or store, one branch and one
128-bit multimedia operation a cycle), loads usable two cycles after they issue, backward branches
predicted taken, and every access a cache hit; the general shape of the processor, not a measured
timing. Each routine is at least as fast as retail's under it at the sizes the game's callers pass.
For the microprograms, by the simulator's cycles over the programs of the real frames of the
savestates: the group program's first part (transform, skinning, lighting) runs 0.96 times
retail's cycles per frame, its second (finishing, clipping) 0.78 times, the alternate program 0.85
times, all of VU1's programs together 0.89 times, and the VU0 light tests 0.90 times per call on
the savestates' light groups.

## Checking it runs

In PCSX2, boot `build/us/clean/SCUS_971.98` with your disc for its data
(`pcsx2-qt -elf build/us/clean/SCUS_971.98 -- <disc image>`). On 2026-12-09, with the C
replacements, it reached the title screen in the same time as the matching build (19.5 s to the
end of the boot videos, 36 s to frame 1000), ran at 60 frames a second with the game's three
code checks passing (`g_memoryChecksumFailed`, `g_codeChecksumFailed`, `g_movieChecksumFailed`
all 0), and played a movie with the same picture, speed and sound as the matching build. With
our microprograms, the title screen, play in a level (lit and skinned characters, outlines,
particles, the HUD and menus) and a movie looked and played as in the real game, at 59.9 frames a
second with the code checks passing.

The simulator alone was not enough: the first rewrite was equal to retail in it and drew garbage
in PCSX2. The hazards it then learned (docs/VU_MICROCODE.md) came from comparing builds that take
one part of `.vutext` from retail's disassembly in PCSX2: `--vu-source FILE` builds with another
section source, such as one including parts of `build/us/vu/vutext.vsm` (`tools/vu.py disasm`,
never committed).

To find which replacement a difference in behavior comes from, take a file's original assembly
from the disassembly after all: `python3 tools/build.py --clean --retail-asm src/lib/pad.c`
(repeatable).
