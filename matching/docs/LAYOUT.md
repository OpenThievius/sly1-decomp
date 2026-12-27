# The layout build

`python3 matching/tools/build.py [--version eu]` links the game's source at retail's addresses,
with the disassembly's runs where no C covers retail, into `matching/build/layout/<version>/`.
It is the matching build's view of the same source the top-level `make` builds
(docs/BUILDING.md), and it reads the tables below. This page keeps what the top-level docs said
about it before the top level became an ordinary project.

## Retail's assembly functions

Retail has functions its developers wrote in assembly (`matching/layout/us/original_asm.tsv`,
kind `handwritten`). The matching build marks each in its file of `src/` with `ASM_FUNC`, which
expands to nothing (`matching/include/asm_func.h`); the markers live in
`matching/config/markers.tsv` and `matching/tools/markers.py restore` puts them back. A file of
`src/asm/` defines each such function instead, and `matching/config/asm_files.tsv` has one row per
file of `src/asm/`, naming the file of `src/` whose `ASM_FUNC` functions it defines
(`src/asm/memory_copy.c` for `src/sdk/memory_copy.cpp`, a file that holds only markers and lives in `matching/src/`), in link order. The layout build fails if
a C, C++ or `.s` file of `src/asm/` has no row, if a row names a file that does not exist, if an
assembly function is left undefined (including one named by address inside another, such as the
constructor walk inside ResumeFromSavedContext), or if two files define the same one.

The 151 leftovers of stripped functions (`LINKER_REMNANT`, kind `remnant`) are left out: nothing
reaches them.

## Layout

The files are linked in retail's order, from the tables of `matching/layout/us/`, and no address
is pinned but the program's start: each section follows the one before it at its object's own
alignment, and the sections of `src/asm/` go after the last code. A data label that no C global
covers is defined as zeros of its size. One that holds anything else has to be data that a file of
`src/asm/` defines (a patch for the kernel, matching/docs/ASM_CLASSIFICATION.md), which goes after
the last `.data`, or data nothing in the build names, which is left out; else the build fails. A
shared file that one of `src/asm/` stands in for (`whole` in `matching/config/asm_files.tsv`:
src/sdk/launch_patch.cpp) has no place. Each label of zeros keeps the alignment of its retail address
(up to the section's 128 bytes) wherever the build moves it: a run of these labels starts on its
address's alignment, and a new run starts at each label aligned further than that.

The ELF header is written from the ELF and MIPS ABI specifications (`ELF_HEADER` in
matching/tools/build.py), with no section header table. The code checksums are
`matching/layout/us/checksums.tsv`. The six names the EE gives the VU section's parts and the 32
VU1 entries it passes to MSCAL take the values of the VU source's labels, through
`matching/config/names/`: the build fails if the C refers to one the source does not export.
`--vu-source FILE` builds with another section source in place of `src/vu/section.vsm`, to compare
two sets of microprograms in an emulator.

The tables of `matching/layout/us/` and `matching/layout/eu/` hold retail's layout, never its
bytes: the functions (`functions.tsv`), the source files and where their sections start
(`files.tsv`), the regions of the executable (`layout.tsv`), the runtime routines and vtables the
compiler names (`libcalls.tsv`), retail's names for compiler-made functions and function-local
statics (`generated.tsv`, `statics.tsv`), the original assembly and linker leftovers
(`original_asm.tsv`), splat's linker script as the skeleton (`script.ld`), the names given to
addresses outside every label (`symbols.tsv`), every data label with its address, alignment and
(where it holds only zeros) its size (`labels.tsv`), the code checksums (`checksums.tsv`) and
where the program entry clears memory and puts the main thread's stack (`program.tsv`). Most are
generated from retail's executable; the rest, such as US's code checksums and `generated.tsv`,
`statics.tsv` and `files.tsv`, are written by hand.

## The PAL version

`python3 matching/tools/build.py --version eu` builds PAL in its layout (`VersionFlow` in
matching/tools/c_layout.py):

- **Its units.** Each file of `src/` PAL links is compiled as PAL's unit for it
  (matching/tools/version_units.py): the file with `VERSION_EU` defined. A function PAL does not
  have (no row of `matching/layout/eu/map.tsv` pairs it) is left out under `#ifndef VERSION_EU`
  in its file, which keeps its declaration where PAL's code still calls the function that
  replaces it by that name (`matching/tools/version_check.py --check` fails where a file does
  not).
- **Its names.** The matching build names every function and global by its US address. As each
  object is built, its names are changed to PAL's: every address name to the PAL address
  `matching/layout/eu/names.tsv` gives it, a name only PAL has (`func_eu_X`, `D_eu_X`) to
  `func_X` or `D_X`, and the section `-fdata-sections` gives a global with it. A global that no
  pairing places (data no PAL code reads) goes where its file's section starts in PAL, plus its
  offset there. Any other name with no PAL address fails the build.
- **Its layout.** `matching/layout/eu/` holds what `matching/layout/us/` holds, at PAL's
  addresses: PAL's functions and their pairing with US's (`functions.tsv`, `map.tsv`), each
  source file's range and sections (`files.tsv`), the runtime routines, the names of
  compiler-made functions and the code checksums (`libcalls.tsv`, `generated.tsv`,
  `checksums.tsv`), the names (`names.tsv`), and splat's script, symbols and labels of PAL's
  executable. US's `statics.tsv` and `original_asm.tsv` apply. Where a C global starts or ends
  inside one of splat's labels, the build cuts the label there.

## The assembler's corrections

The matching compile (matching/tools/mcompile.py, through `correct` of
matching/tools/exact_compile.py) corrects for two differences there may be between the toolchain's
assemblers and the ones that built retail. Each correction depends on the assembler a file goes
through, which a probe tests, and with assemblers that work as retail's did neither is made:

- **matching/tools/short_loops.py**, on every compiled file whose assembler miscounts. The SDK's
  as.exe miscounts a loop's length where its internal list of code fragments
  breaks (roughly every 4 KB of code) and then pads loops that need no padding. The tool
  assembles each loop by itself, writes the nops it gets there into the text, and points the
  branch at a forward alias of its label so that the assembler adds none of its own. An
  assembler that counts across the break needs none of this: the tool assembles a probe once
  per assembler (`miscounts`) and leaves the text alone when the probe's loop gets no padding.
- **Sony's library assembler**, on every file compiled with 2.9-ee-991111 but src/sdk/graph.c.
  Sony's libraries went through an assembler, Sony's own June-2000 build of 2.9-ee-991111-01's,
  that moved a volatile store or load (or the end of a 64-to-32-bit truncation) into the delay
  slot of the next call or return; 2.9-ee-991111b's leaves a `nop` there. Where
  tools/toolchain.py finds that assembler (slot_filling_assembler), tools/compile.py gives it those
  files in both builds; elsewhere matching/tools/volatile_slots.py makes the same moves in the text. The graphics
  library went through one that, as 2.9-ee-991111b's, moves nothing: ResetGsPaths
  (func_002018E8) keeps its last volatile store before its return and the slot empty, and the
  rest of that file's code is the same either way.
