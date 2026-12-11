# Building the game

    make                                       # build/SCUS_971.98, the NTSC-U version
    make VERSION=eu                            # build/eu/SCES_509.17, the PAL version
    make check                                 # the source checks and the unit tests
    make clean                                 # removes build/
    python3 tools/build.py --vu-source FILE    # builds with another VU section source

`make` runs `tools/build.py`. It compiles the C and C++ of `src/` that changed, builds the files of
`src/asm/`, assembles the VU microprograms of `src/vu/`, links everything into
`build/SCUS_971.98` and prints `built: build/SCUS_971.98`. It needs no disc: the repository and
your compiler are enough. The result is the game, but not retail's executable byte for byte: the
functions retail wrote in assembly and the microprograms are our own here (below).

## What you need

| Requirement | Notes |
|---|---|
| Python 3.9 or later, and `make` | |
| GNU binutils for MIPS | `brew install mips-linux-gnu-binutils`, or `binutils-mips-linux-gnu` from your distribution; another prefix through `MIPS_PREFIX` |
| The compiler, linked as `toolchain` | SN Systems' GCC 2.95.3, which built the game, and Sony's 2.9-ee-991111, which built its libraries, both from Sony's PlayStation 2 SDK 2.4 ([TOOLCHAIN.md](TOOLCHAIN.md)). They are proprietary: you must obtain them yourself |
| [wibo](https://github.com/decompals/wibo) or Wine, linked as `wibo` | runs the compiler, which is a Windows program |

```sh
ln -s /path/to/ee/gcc toolchain
ln -s /path/to/wibo wibo
python3 tools/toolchain.py        # finds both and compiles a test unit
make                              # built: build/SCUS_971.98
```

To play it, a PS2 emulator boots it with your disc for the game's data ("Checking that it runs").

## How it works

- **Compiling.** Each file of `src/` is compiled with its compiler and flags from
  `config/cflags.tsv` ([TOOLCHAIN.md](TOOLCHAIN.md)).
- **Functions written in assembly.** Retail has functions its developers wrote in assembly
  (`layout/us/original_asm.tsv`, kind `handwritten`). Their file in `src/` marks each with
  `ASM_FUNC`, which expands to nothing (include/asm_func.h), and a file of `src/asm/` defines it
  instead. `config/asm_files.tsv` has one row per file of `src/asm/`, naming the file of `src/`
  whose `ASM_FUNC` functions it defines (`src/asm/memory_copy.c` for `src/sdk/memory_copy.cpp`),
  in link order. A C or C++ file is compiled with that file's compiler and flags; a `.s` file is
  assembled with GNU as. Other files there (an editor's backup, a note) are ignored. The build
  fails if a C, C++ or `.s` file of `src/asm/` has no row, if a row names a file that does not
  exist, if an assembly function is left undefined (including one named by address
  inside another, such as func_001FAD68 inside ResumeFromSavedContext), or if two files define the
  same one.
- **Linker leftovers.** The 151 leftovers of stripped functions (`LINKER_REMNANT`, kind `remnant`)
  are left out: nothing reaches them.
- **Layout.** The files are linked in retail's order, from the tables of `layout/us/`, and no
  address is pinned but the program's start: each section follows the one before it at its
  object's own alignment, and the sections of `src/asm/` go after the last code. A data label that
  no C global covers is defined as zeros of its size; the build fails if such a label holds
  anything else. Each such label keeps the alignment of its retail address (up to the section's
  128 bytes) wherever the build moves it: a run of these labels starts on its address's
  alignment, and a new run starts at each label aligned further than that. The linker script
  sets the names the program entry uses (`_bss_start`, `_stack`, `_stack_size`, `_end`).
- **Headers and checksums.** The ELF header is written from the ELF and MIPS ABI specifications
  (`ELF_HEADER` in tools/build.py), with no section header table. The game checks its own code
  with four CRC-32 sums (`layout/us/checksums.tsv`); the build computes them again after the link.
- **VU microprograms.** tools/vu.py assembles the `.vutext` section from `src/vu/section.vsm`
  ([VU_MICROCODE.md](VU_MICROCODE.md)): the two DMA chains sent at startup and the two blocks the
  draws send, around our own microprograms, which it includes from the files beside it. The
  section goes where retail's was. The six names the EE gives the section's parts and the 32 VU1
  entries it passes to MSCAL (`D_0000XXXX`) take the values of the source's labels, through
  config/names/: the build fails if the C refers to one the source does not export.

The tables of `layout/us/` and `layout/eu/` hold retail's layout, never its bytes: the functions,
the source files and where their sections start, every data label with its address, alignment
and (where it holds only zeros) its size, the names given to addresses outside every label,
splat's linker script as the skeleton, the code checksums (`checksums.tsv`) and where the program
entry clears memory and puts the main thread's stack (`program.tsv`). Most are generated from
retail's executable; the rest, such as US's code checksums, are written by hand.

## Editing the source

Edit or add files in `src/` and run `make`: it compiles what changed and links the executable
again. Since only the program's start is fixed, code or data that grows or shrinks moves
everything after it, and the executable still runs; the code checksums are computed for the new
code.

- **A new file** goes after everything else of its kind (code, constants, data, zero-filled
  data). A static initializer in it does not run: the game's list of initializers is a table in
  `src/sdk/constructor_list.cpp`.

## The PAL version

`make VERSION=eu` (`python3 tools/build.py --version eu`) builds `build/eu/SCES_509.17` from the
same source, into `build/eu/`, with nothing from a disc either (`VersionFlow` in
tools/c_layout.py):

- **Its units.** Each file of `src/` PAL links is compiled as PAL's unit for it
  (tools/version_units.py): the file with `VERSION_EU` defined, which selects what the file writes
  for PAL under that macro, and its headers' per-version types and constants, whether or not the
  file's own text names PAL.
  The file says where PAL differs at the smallest unit that holds the difference: a type laid out
  per version in its header, a constant named per version, a few lines of a body, a whole
  definition (PAL's first, then US's after `#else`), and what only one version has under
  `#ifdef VERSION_EU` or `#ifndef VERSION_EU`, each where that version has it
  (matching/docs/VERSIONS.md, "PAL's own C"). The older form, being retired file by file, gives a
  PAL function a definition file of its own in `src/eu/<file>/`, built in place of the shared one,
  with the functions only PAL has defined so placed after the function that precedes them in PAL;
  both forms work in one unit. A function PAL does not have (no row of `layout/eu/map.tsv` pairs
  it) and that the file does not leave out itself is left out by the tool: a class's method
  entirely, a free function as its declaration, since PAL's code still calls the function that
  replaces it by that name. A file PAL does not link (src/sdk/substring.cpp) is left out, and the
  files only PAL links (`src/eu/only/`) are built as units of their own. The files of `src/asm/`
  and the VU section source are shared; the section is assembled with `VERSION_EU`, which changes
  only the clipper's guard-band constant.
- **Its names.** The source names every function and global by its US address. As each object is
  built, its names are changed to PAL's: every address name to the PAL address
  `layout/eu/names.tsv` gives it, a name only PAL has (`func_eu_X`, `D_eu_X`) to `func_X` or
  `D_X`, and the section `-fdata-sections` gives a global with it. A global that no pairing places
  (data no PAL code reads) goes where its file's section starts in PAL, plus its offset there. Any
  other name with no PAL address fails the build. The link then places everything in PAL's layout,
  as the US build does in its own.
- **Its layout.** `layout/eu/` holds what `layout/us/` holds, at PAL's addresses: PAL's functions
  and their pairing with US's (`functions.tsv`, `map.tsv`), each source file's range and sections
  (`files.tsv`), the runtime routines, the names of compiler-made functions and the code checksums
  (`libcalls.tsv`, `generated.tsv`, `checksums.tsv`), the names (`names.tsv`), and splat's script,
  symbols and labels of PAL's executable. Where a C global starts or ends inside one of splat's
  labels, the build cuts the label there.
- **Its data** is all C, as in US: every label no C global covers is zeros.

The PAL build's `.vutext` differs from the US build's in the guard-band word alone (15.8 in PAL,
18.1 in US).

## The files of src/asm/

They replace retail's assembly, and what binds them is doing what retail's function does. Plain C where C can say it; assembly, inline or in a `.s` file, only for
what C cannot express (system calls, `di` and `ei`, cache operations, `eret`, COP0 and VU0
control registers, and the program entry, which runs before any C can) or cannot do fast enough
for the game (the movies' motion compensation). Each function is written from what it does, never
pasted from the disassembly, with a comment saying so and why any assembly is needed. Only public
sources are cited, never Sony's manuals, which are confidential.

| File | Functions | How |
|---|---|---|
| memory_compare.c, memory_copy.c, memory_move.c, memory_set.c, string_compare.c, strncpy.c | CompareMemory, CopyBytes, MoveMemory, FillMemory, CompareStrings, CopyStringBounded | C on 8- and 16-byte words, with one-instruction helpers for the EE's multimedia instructions where C has no form (building a fill pattern, comparing 16 bytes); faster than retail's at the sizes and alignments the game uses, much faster on unaligned data |
| mpeg_motion_compensation.c | the 16 prediction routines, AddAndClampMacroblock, ClampMacroblock | C on 128-bit values with one-instruction helpers for the EE's multimedia instructions, as fast as retail's or faster. Written one pixel at a time in C, the movies ran several times too slowly to keep up with their sound |
| graph.c | ResetGsPaths, WaitGsPaths, DefineClearPacket | C, with one-instruction helpers for VU0's control registers and `sync` |
| command_channel.cpp, pad.c | WriteBackDataCacheRange, InvalidateDataCacheRange | C around one-instruction `cache` helpers, eight lines between each pair of `sync`s |
| global_constructors.cpp | ResumeFromSavedContext, and the constructor walk at func_001FAD68 | an exception return: a saved context in our own layout (a C struct), restored by a file-scope asm block generated from a register list, with its handler entry kept at +0x40 (where the kernel patch installs it); the walk in C |
| iop_reset.s | DisableInterrupts, EnableInterrupts and two kernel calls | assembly |
| system_calls.s, patch_installer_1/2/3.s, tlb.s | the kernel call stubs | assembly |
| entry.cpp | EnterProgram, EndMainThread, ExitProgram | C, but for a six-instruction prologue that sets `$gp` and a boot stack (no C can run before it): the C clears `.bss` and the stack, creates the main thread and the heap with kernel calls, then runs the game |
| src/vu/: vu0.vsm, vu1_startup.vsm, group_main.vsm, group_finish.vsm, alternate.vsm | the VU0 programs, the VU1 startup, the group program (prologues, skinning, morphs, lighting, tails; finishing, clipper, range record) and the alternate program (particles, morph targets) | VU microcode of our own structure, assembled by tools/vu.py; no run of five or more instruction pairs equals retail's. The VU0 particle step keeps retail's arithmetic and timing: FilterParticleVerticesVu0 stores two of its results without waiting for it, so the EE races it |

Each replacement was checked against retail's function, for its results and for its speed.

## Checking that it runs

In PCSX2, boot `build/SCUS_971.98` with your disc for its data
(`pcsx2-qt -elf build/SCUS_971.98 -- <disc image>`). On 2026-12-09, with the C replacements, it
reached the end of the boot videos in 19.5 s and frame 1000 in 36 s, ran at 60 frames a second
with the game's three code checks passing (`g_memoryChecksumFailed`, `g_codeChecksumFailed` and
`g_movieChecksumFailed` all 0), and played a movie with the right picture, speed and sound. With
our microprograms, the title screen, play in a level (lit and skinned characters, outlines,
particles, the HUD and menus) and a movie looked and played as in the real game, at 59.9 frames a
second, with the code checks passing.

The PAL build, `build/eu/SCES_509.17` with the PAL disc, was run the same way on 2026-12-10: the
title screen, a level and a movie looked and played as in the real game, at 50 frames a second,
with the code checks passing.

`--vu-source FILE` builds with another section source in place of `src/vu/section.vsm`, to compare
two sets of microprograms in an emulator.
