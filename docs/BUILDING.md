# Building the game

    make                                          # build/SCUS_971.98
    make VERSION=eu                               # build/eu/SCES_509.17, the PAL version
    python3 tools/build.py --vu-source FILE       # with another VU section source
    make check                                    # the source checks and the unit tests
    make clean                                    # removes build/

`make` runs `tools/build.py`, which builds the US executable of the game, `build/SCUS_971.98`, from
the C of `src/`, the files of `src/asm/` and the VU microprograms of `src/vu/`. It compiles only
what changed and ends with `built: build/SCUS_971.98`. `make VERSION=eu` builds the PAL executable,
`build/eu/SCES_509.17`, from the same source the same way ("The PAL version" below). It takes no code from a disassembly and
nothing from your disc: a checkout with the `toolchain` link (and `wibo`, or another runner)
builds it. It is not retail's executable and is never checked against it; it is the same game.

The matching build (matching/README.md) is the other build of the same C: it takes the functions
that are original assembly (layout/us/original_asm.tsv) from the disassembly of your disc, so that
the executable is retail's byte for byte. Nothing in this build reads `matching/`
(tests/test_separation.py checks that the modules tools/build.py imports never name it).

## What you need

| Requirement | Notes |
|---|---|
| Python 3.9 or later, and `make` | |
| GNU binutils for MIPS | `brew install mips-linux-gnu-binutils`, or `binutils-mips-linux-gnu` from the distribution; another prefix through `MIPS_PREFIX` |
| The compiler, linked as `toolchain` | SN Systems' GCC 2.95.3, which built the game, and Sony's 2.9-ee-991111, which built its libraries, both from Sony's PlayStation 2 SDK 2.4 (docs/TOOLCHAIN.md). They are proprietary: you must obtain them yourself |
| [wibo](https://github.com/decompals/wibo) or Wine, linked as `wibo` | runs the compiler, which is a Windows program |

```sh
ln -s /path/to/ee/gcc toolchain
ln -s /path/to/wibo wibo
python3 tools/toolchain.py        # finds both and compiles a test unit
make                              # built: build/SCUS_971.98
```

To run it, a PS2 emulator boots it with your disc for the game's data ("Checking it runs").

## What it does

- **Original assembly.** Every whole file (layout/us/files.tsv) is compiled with nothing defined
  for its markers: `ASM_FUNC` and the linker remnants' markers are empty (include/asm_func.h).
  Each function marked `ASM_FUNC` is defined instead by a file of `src/asm/`. The mapping is
  config/asm_files.tsv: one row per file of `src/asm/`, naming the shared file whose `ASM_FUNC`
  functions it defines (`src/asm/memory_copy.c` defines the original assembly of
  `src/sdk/memory_copy.cpp`), in link order. A C or C++ file is compiled with its shared file's
  compiler and flags; a `.s` file is assembled with GNU as. The build fails if a file of
  `src/asm/` has no row, if a row names a file that does not exist, if the files leave out an
  original assembly function (or one splat names by address, such as func_001FAD68 inside
  ResumeFromSavedContext), or if two define the same one.
- **Linker remnants.** The 152 leftovers of stripped functions are left out: nothing reaches them.
- **Layout.** The link is the matching build's (tools/c_layout.py), with no address pins: each file
  follows the one before it, each section at its object's own alignment, and the functions of
  `src/asm/` go after the last code. The program entry's names (`_bss_start`, `_stack`,
  `_stack_size`, `_end`) are set by the script. What the link needs of retail's layout comes from
  layout/us/ (written by the matching build's matching/tools/layout.py), never from splat's output:
  splat's linker script as the skeleton, the names splat gives addresses outside its labels, and
  every data label with its address, its alignment and, where it holds only zeros, its size. A
  label no C global covers is defined from its row as zeros (the 179 of `.bss` that no C defines,
  and one 64-byte block of `.rodata`); the build fails if one that holds anything else would need
  it. The three sections retail starts further on than their object asks
  (matching/config/us/link_align.tsv) keep their object's alignment here: what asked for more was
  the original assembly at their start, which this build moves to `src/asm/`.
  The game's four code checksums are computed again after the link, as for any edited build.
- **Headers.** The ELF header is written from the ELF and MIPS ABI specifications
  (tools/build.py, `ELF_HEADER`), the section header table is left out, and the padding after
  `.gcc_except_table` is zeros.
- **VU microprograms.** The `.vutext` section is assembled by tools/vu.py from
  `src/vu/section.vsm` (docs/VU_MICROCODE.md): the two startup DMA chains and the two blocks
  the draws send, around our own microprograms, which it includes from the files beside it
  (`vu0.vsm`, `vu1_startup.vsm`, `group_main.vsm` and `group_finish.vsm` as one image,
  `alternate.vsm`). It goes where retail's section was. The six names the EE gives the section's
  parts and the 32 VU1 entries it passes to MSCAL (`D_0000XXXX`) take the values of the source's
  labels, through config/names/: the script assigns them no retail value, and the build fails if
  the C refers to one the source does not export. The clipper's guard-band constant, the one
  value the versions' sections differ in, is chosen by `.if VERSION_EU` in the section source.

The source builds like any other: edit or add files in `src/`, run `make`, and it compiles what
changed and links `build/SCUS_971.98`. Nothing in the link sits at a fixed address but the
program's start, so an edit that grows or shrinks code or data moves everything after it along,
and the executable still runs.

- **The game's code checksums** (four CRC-32 checks of its own code) are computed after the
  link, so an edited build does not trip them.
- **A new file** goes after everything else of its kind (code, constants, data, zero-filled
  data). A static initializer in it does not run: the game's list of initializers is a table in
  `src/sdk/constructor_list.cpp`.
- **The matching rules** (matching/AGENTS.md) still bind every change to `src/` but `src/asm/` and
  `src/vu/`: the matching build must print `MATCH` after it.

When splat's configuration changes, the matching build writes layout/us/ again:
`python3 matching/tools/layout.py` after `matching/tools/setup_asm.py`, and
`python3 matching/tools/layout.py --check` to see that it still agrees with the disassembly
(`--version eu` for layout/eu/). Each version's layout also holds the program's own constants: the
game's code checksums (`checksums.tsv`: by hand for US, from the code that reads them) and where the
program entry clears and puts the main thread's stack (`program.tsv`, from retail's section headers).

## The PAL version

`make VERSION=eu` (`python3 tools/build.py --version eu`) builds `build/eu/SCES_509.17` from the
same source, into `build/eu/`, with nothing from a disc either (tools/c_layout.py, `VersionFlow`):

- **Its units.** Each shared file of `src/` is compiled as PAL's unit for it
  (tools/version_units.py, matching/docs/VERSIONS.md): its text with `VERSION_EU` defined and
  PAL's own definitions of `src/eu/<file>/` in place of the shared ones (the functions only PAL
  has after the function PAL puts before them). A function of the file that PAL does not have (no
  row of layout/eu/map.tsv pairs it) is left out: a class's method entirely, a free function as its
  declaration, since PAL's code still calls the function that takes its place by that name. A file
  PAL does not link (src/sdk/substring.cpp) is left out, and the whole files only PAL links
  (`src/eu/only/`) are built as their own units. The hand-written files of `src/asm/` and the VU
  section source are the same; the section is assembled with `VERSION_EU`, which changes the
  clipper's guard-band constant alone.
- **Its names.** The source names every function and global by its US address. Each object is
  renamed, as it is built, to PAL's: every address name to the PAL address layout/eu/names.tsv
  gives it, a name only PAL has (`func_eu_X`, `D_eu_X`) to `func_X`, `D_X`, and the section
  `-fdata-sections` gives a global with it. A global a whole file defines that no pairing places
  (data no PAL code reads) is where the file's section starts in PAL plus its offset there. Any
  other name PAL has no address for fails the build. The link then places everything in PAL's
  layout as the US build places its own.
- **Its layout.** layout/eu/ holds what layout/us/ holds, at PAL's addresses, written by
  `python3 matching/tools/layout.py --version eu` from the pairing of PAL's code with US's (the
  matching build's checks of the C at PAL's addresses): PAL's functions and their pairing
  (`functions.tsv`, `map.tsv`, from matching/tools/inventory.py), each whole file's range and
  sections (`files.tsv`), the runtime routines, retail's names for what the compiler makes and the
  code checksums (`libcalls.tsv`, `generated.tsv`, `checksums.tsv`, US's translated), the names
  (`names.tsv`), and splat's script, symbols and labels of PAL's disassembly. PAL's labels are
  splat's alone: where a C global starts or ends inside one (no code names that address), the
  build cuts it there.
- **Its data** is all C, as in US: every label no C global covers is zeros.

Checked without hardware on 2026-12-10 against retail's PAL executable: the entry is
func_00100008 (the program header's, filled in after the link), every PAL function but the 151
linker leftovers is defined, the four code checksums come to zero, and `.vutext` differs from the
US build's in the guard-band word alone (15.8, retail PAL's value). Of the functions built from C,
724 are byte for byte retail's and 3,839 are retail's but for the addresses in them (calls, `%hi`
and `%lo` halves: the hand-written replacements move what follows them); 2 differ otherwise, as
their US counterparts do in the US build (ResetGameSession and RunConstructorsOnce, which name
addresses by sums the layout changes). Its sections are retail's sizes but for `.text`, which the
hand-written replacements make 0x4B4 bytes longer, and `.vutext`, our own microprograms.

`python3 matching/tools/address_check.py [--version eu]` checks a finished build's addresses
against retail's executable (so it needs your disc). It links the build's objects again with their
relocations, maps each address the build uses (a call's target, a `%hi`/`%lo` pair, a pointer or
jump table in the data) back to retail's through the names that spell a retail address, and
compares it with what retail holds at the same place. Every other word of a function or of the
data is compared as it is, and a word that holds the address of one of retail's functions as a
plain number is reported: the build moves what it names. Functions of our own writing (src/asm/)
have no retail place; `--own` lists what they use. It reports nothing for either version. It found
why the first PAL build did not boot: PAL's table of the third kernel patch's handlers held
retail's addresses as numbers (`0x1FBC30`, `0x1FC000`), as US's once did, so the kernel's word
copy ran in the middle of another function. PAL now builds the shared table, which takes both
addresses from the functions.

## The files of src/asm/

They are not the matching build's source, and the matching rules (matching/AGENTS.md, "Plain
C++") do not bind them: what binds them is doing what retail's function does. Plain C where C can
say it; assembly, inline or a `.s` file, only for what C cannot express (system calls, `di`/`ei`,
cache operations, `eret`, COP0 and VU0 control registers, and the program entry, which runs before
any C can) or cannot do fast enough for the game (the movies' motion compensation). Each function
is written from what it does, never pasted from the disassembly, with a comment saying so and why
any assembly is needed. Only public sources are cited: never Sony's manuals, which are
confidential.

| File | Functions | How |
|---|---|---|
| memory_compare.c, memory_copy.c, memory_move.c, memory_set.c, string_compare.c, strncpy.c | CompareMemory, CopyBytes, MoveMemory, FillMemory, CompareStrings, CopyStringBounded | C on 8- and 16-byte words, with one-instruction helpers for the EE's multimedia instructions where C has no form (building a fill pattern, comparing 16 bytes); faster than retail's at the sizes and alignments the game's callers use, much faster on unaligned ones |
| mpeg_motion_compensation.c | the 16 prediction routines, AddAndClampMacroblock, ClampMacroblock | C on 128-bit values with one-instruction helpers for the EE's multimedia instructions, 0.75 to 0.98 times retail's cycles in the cost model below: written one pixel at a time in C, the movies ran several times too slowly to keep up with their sound |
| graph.c | ResetGsPaths, WaitGsPaths, DefineClearPacket | C, with one-instruction helpers for VU0's control registers and `sync` |
| command_channel.cpp, pad.c | WriteBackDataCacheRange, InvalidateDataCacheRange | C around one-instruction `cache` helpers, eight lines to a pair of `sync`s |
| global_constructors.cpp | ResumeFromSavedContext, and the constructor walk at func_001FAD68 | an exception return: a saved context of our own layout (a C struct), restored by a file-scope asm block generated from a register list, its handler entry kept at +0x40 (which the kernel patch installs); the walk in C |
| iop_reset.s | DisableInterrupts, EnableInterrupts and two kernel calls | assembly |
| system_calls.s, patch_installer_1/2/3.s, tlb.s | the kernel call stubs | assembly |
| entry.cpp | EnterProgram, EndMainThread, ExitProgram | C, but for a six-instruction prologue that sets `$gp` and a boot stack (nothing in C can run before): the C clears `.bss` and the stack, makes the main thread and heap with kernel calls, then runs the game |
| src/vu/: vu0.vsm, vu1_startup.vsm, group_main.vsm, group_finish.vsm, alternate.vsm | the VU0 programs, the VU1 startup, the group program (prologues, skinning, morphs, lighting, tails; finishing, clipper, range record) and the alternate program (particles, morph targets) | VU microcode of our own structure, assembled by tools/vu.py; no run of five or more instruction pairs equals retail's. The VU0 particle step keeps retail's arithmetic on retail's cycles: FilterParticleVerticesVu0 stores two of its results without waiting for it, so the EE races it |

Each function was checked against retail's: the computing ones by running retail's instructions
in a simulator and the new code side by side on thousands of random and edge-case inputs (equal
in every case), the system ones by a written comparison of what each instruction does. The
microprograms were run side by side in the matching build's VU simulator
(matching/tools/vu_retail.py) on 133 scenarios and on two real frames of four PCSX2 savestates
(`scenarios --variants`, `replay`): equal output everywhere but the unused w word of some particle
packets' ST quadwords, which the GS ignores, and none of the hardware hazards the simulator checks
(docs/VU_MICROCODE.md) in our code that retail lacks.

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

In PCSX2, boot `build/SCUS_971.98` with your disc for its data
(`pcsx2-qt -elf build/SCUS_971.98 -- <disc image>`). On 2026-12-09, with the C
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
section source, such as one including parts of `matching/build/us/vu/vutext.vsm`
(`python3 matching/tools/vu_retail.py disasm`, never committed).

To find which replacement a difference in behavior comes from, the matching build builds the game
with a file's original assembly taken from the disassembly after all:
`python3 matching/tools/rebuild.py --game --retail-asm src/sdk/pad.c` (repeatable), into
`matching/build/game/SCUS_971.98`.
