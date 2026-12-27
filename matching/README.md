# The matching build

[![Progress report](https://github.com/OpenThievius/sly1-decomp/actions/workflows/progress.yml/badge.svg)](https://github.com/OpenThievius/sly1-decomp/actions/workflows/progress.yml)
[![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent)](https://bytematch.dev/OpenThievius/sly1-decomp)
[![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions)](https://bytematch.dev/OpenThievius/sly1-decomp)

The game builds from the repository alone (`make`, [README](../README.md)). The matching build is
a second build of the same source: from the disassembly of your own disc and the C of `src/`, it
rebuilds each version's **retail executable byte for byte** and checks it. It is how the source
was matched, and it still checks every change.

Two kinds of code exist only as retail's own instructions: the functions written in assembly and
the VU microprograms. This build takes them from the disassembly of your disc; the game's build
uses replacements written for this project (`src/asm/`, `src/vu/`) instead. Every change to `src/`
outside `src/asm/` and `src/vu/` must still print `MATCH` here.

Everything this build needs or makes is under `matching/`. It shares with the game's build the
source (PAL's own code under `VERSION_EU` and the whole files only PAL links, `src/eu/only/`,
included), the headers of `include/` and `config/cflags.tsv`, and imports the shared modules of
`tools/` (the compile, `tools/compile.py`; the versions' link lists and units, `tools/units.py`).
The game's build never reads `matching/`: tests/test_separation.py checks that the modules the
Makefile's tools import never name it, and that the Makefile, the linker scripts and the link
lists of `link/` name nothing under it. Paths below are relative to the repository's root.

| Path | Contents |
|---|---|
| [`AGENTS.md`](AGENTS.md) | the matching rules, the tables and every command of this build |
| `tools/`, `tests/` | its tools (setup, splat, rebuild and verify, check, the searches, the tables, the compile) and their unit tests |
| `config/` | the splat configurations, retail's symbols, the class and function-pointer maps, the results of the PAL checks; the readable names (`names/`), each version's serial and checksums (`versions.json`), the assembly markers (`markers.tsv`), the original assembly each file of `src/asm/` replaces (`asm_files.tsv`), the fields that have no role name (`unnamed.tsv`), the flags of `matching/src/` and retail's flags of the files the game builds with others (`cflags.tsv`), and the globals retail leaves to the linker as common symbols (`commons.txt`) |
| `layout/` | retail's link layout, one folder per version (`us`, `eu`): the functions, the source files and where their sections start, the regions of the executable, the runtime's names, the original assembly and linker leftovers, the linker script's skeleton, the labels, the code checksums, and for PAL its pairing with US's |
| `include/` | `names.h` (the address name of each readable name) and `asm_func.h` (the markers' macros), included before every unit this build compiles, and `macro.inc` (the disassembly listings' label macros) |
| `src/` | the files of retail that hold nothing but original assembly, at their `src/` paths |
| `progress/` | the ByteMatch reports |
| `nonmatching/` | near misses, never linked |
| `docs/` | the matching method ([AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md)), how the compiler builds retail's code ([toolchain/](docs/toolchain/README.md)), the original assembly ([ASM_CLASSIFICATION.md](docs/ASM_CLASSIFICATION.md)), the file edges retail does not prove ([FILE_EDGES.md](docs/FILE_EDGES.md)), the versions ([VERSIONS.md](docs/VERSIONS.md)), retail's VU microprograms and the simulator ([VU_RETAIL.md](docs/VU_RETAIL.md)), the May 2002 prototype ([PROTOTYPE.md](docs/PROTOTYPE.md)) |
| `baserom/`, `asm/`, `assets/`, `build/` | your discs and what is made from them; git ignores them |

> [!NOTE]
> Nothing made from your disc is ever committed: not the executables, the disassembly, splat's
> output or a build ([LEGAL.md](../LEGAL.md)).

## What this build adds to the source

The source in `src/` is written as an ordinary program: its readable names are its symbols, and
it names no address of retail. This build compiles the same files through
`matching/tools/mcompile.py`, which wraps `tools/compile.py` and adds what retail's layout needs:

- **Address names.** `matching/include/names.h` turns each readable name back into its address
  name (`func_XXXXXXXX`, `D_XXXXXXXX`), so that the objects name every symbol as the disassembly
  does. It is generated from the tables of `matching/config/names/`
  (`python3 matching/tools/names.py header`; [docs/NAMING.md](../docs/NAMING.md)) and included
  before every unit, as `matching/include/asm_func.h` is.
- **Markers.** A whole file of retail keeps its original assembly and the linker's leftovers
  between its C functions. `src/` holds no marker for them: `matching/config/markers.tsv`
  records each run of markers (`ASM_FUNC(func_X);`, `LINKER_REMNANT(func_X);`, ...) with the code
  line it follows and the one that follows it, and `matching/tools/markers.py` puts them back
  into the unit this build compiles (`matching/build/<version>/units/`). Adding, moving or
  removing a marker means editing that table; `python3 matching/tools/markers.py check` checks
  that every row still finds its place in `src/`. The files of retail that hold nothing but
  markers (the entry, the memory and string routines, the movies' motion compensation) are under
  `matching/src/`, at their `src/` paths, with their flags in `matching/config/cflags.tsv`; so is
  the constructor list (`src/sdk/constructor_list.cpp`), which the game's build writes from its
  objects instead (`tools/constructors.py`).
- **Common symbols.** Retail leaves some globals to the linker as common symbols, after every
  file's `.bss`; `src/` defines each in the file that uses it, and the game's flags give the files
  with large ones `-fconserve-space`. `matching/config/commons.txt` lists them: `mcompile.py` drops their
  definitions from each unit, so the unit refers to retail's symbol, and
  `matching/config/cflags.tsv` gives those files retail's flags.
- **Retail's assemblers.** Retail's code went through assemblers that never padded a short loop
  that needs no padding and, in Sony's libraries, moved a volatile store into the delay slot of
  the call after it. Where a probe shows that the toolchain's assembler does otherwise,
  `mcompile.py` rewrites its input: for the first with `matching/tools/short_loops.py`, for the
  second, where the toolchain lacks Sony's June-2000 assembler, with
  `matching/tools/volatile_slots.py`. With retail's assemblers it rewrites nothing.
  It also gives what the compiler makes for a file retail's names
  (`matching/layout/us/generated.tsv`, `statics.tsv`), and places each global of a file that is
  not yet whole at its own address (`-fdata-sections`).
  `matching/tools/exact_compile.py` is `tools/compile.py` with those two assembler changes alone,
  under the same conditions: the game's own build, with retail's code.

## Progress

Live figures: **[bytematch.dev/OpenThievius/sly1-decomp](https://bytematch.dev/OpenThievius/sly1-decomp)**.

<!-- progress:begin (matching/tools/progress.py) -->
| Version | Region | Target | Code | Functions | In the committed report |
|---|---|---|---|---|---|
| v1.00 | NTSC-U (North America) | `SCUS_971.98` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | 4,807 of 4,807 functions, 100.00% of code (4,547 exact C, 260 original assembly; 0 C with inline assembly to match) |
| v1.00 | PAL (Europe; En, Fr, De, Es, It) | `SCES_509.17` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | 4,832 of 4,832 functions, 100.00% of code (4,571 exact C, 261 original assembly; 0 C with inline assembly to match) |

A US function counts when the build links its C and still prints `MATCH`; a PAL function when that same C also builds PAL's bytes at its counterpart (`matching/tools/version_check.py`) and PAL's build, linking it, still prints `MATCH`. Original assembly (hand-written code and the linker's leftovers, `matching/docs/ASM_CLASSIFICATION.md`) counts as finished too and is shown apart from the exact C. C with inline assembly (compiled C around a few instructions the compiler cannot emit) is C still to match, with shared helpers (matching/AGENTS.md).
<!-- progress:end -->

## Status

- **Every function of both versions is matched**, and `matching/nonmatching/` holds no near
  misses. Every C function of `src/` builds PAL's bytes at its PAL counterpart too
  (`matching/tools/version_check.py`: 4,571 match; 21 have no PAL counterpart), and every
  function only PAL has is defined (under `VERSION_EU`, or in `src/eu/only/`).
- **All data counts as complete** in both versions: US 431,059 bytes, PAL 464,563. That is the
  globals the C defines (`matching/config/<version>/c_data.tsv`), the alignment padding between
  them and the VU microprograms ([ASM_CLASSIFICATION.md](docs/ASM_CLASSIFICATION.md)).
- **Original assembly**: the functions not made from C and the linker's leftovers, 260 in US
  (`matching/layout/us/original_asm.tsv`, plus PAL's own in `matching/config/eu/original_asm.tsv`).
- **File boundaries**: every byte of code, 0x100000 to 0x211E0C, is in one of the 288 source
  files of `matching/layout/us/files.tsv`, each proved by building it whole. Where retail does not
  prove an edge, [FILE_EDGES.md](docs/FILE_EDGES.md) gives the range it could lie in and why.
- **Declarations** agree with their functions' definitions in parameters and return type
  (`matching/tools/params.py --summary` and `matching/tools/decls.py` report none that differ), so
  the source links with a normal linker.

## Setup

Besides what the game's build needs ([docs/BUILDING.md](../docs/BUILDING.md): Python, GNU
binutils for MIPS, the compiler linked as `toolchain`, wibo), this build needs a disc image you
own: NTSC-U `SCUS-97198`, and optionally PAL `SCES-50917`. The same binutils assemble and link
the disassembly; splat writes it with the n32 register names they read.

1. Register the disc images. Place them in `matching/baserom/` under any name (an `.iso`, or the
   `.img` of a raw CD dump), or pass the folder that holds them. For each version it recognizes,
   the script prints `ok: us matching/baserom/us/SCUS_971.98 ...`
   ([baserom/README.md](baserom/README.md)).
   ```sh
   python3 matching/tools/setup.py            # or: python3 matching/tools/setup.py ~/path/to/discs
   ```

2. Install the Python packages and split the executables (the `eu` line only with the PAL disc).
   splat writes `matching/asm/<version>/`, `matching/assets/<version>/` and its linker script in
   `matching/build/<version>/`.
   ```sh
   python3 -m venv venv && venv/bin/pip install -r matching/tools/requirements.txt
   venv/bin/python matching/tools/setup_asm.py --version us
   venv/bin/python matching/tools/setup_asm.py --version eu    # PAL only
   ```

`matching/tools/classify_asm.py` also needs the SDK's library archives (`ee/lib/libc.a`, `libm.a`) in one
of the toolchain's trees: add the SDK's `ee/gcc` folder to `SLY1_TOOLCHAIN` after the others. No build
reads them.

## Verify

```sh
python3 matching/tools/verify.py                 # MATCH: matching/build/us/SCUS_971.98 sha1 57dc305d... with N functions from C
python3 matching/tools/verify.py --version eu    # PAL only; MATCH: matching/build/eu/SCES_509.17 sha1 f23240fc... with N functions from C
```

`verify.py` runs `matching/tools/rebuild.py`, which compiles the C of `src/` and `matching/src/`
through `mcompile.py`, with the markers back in place and `SLY1_MATCHING` defined, so that each
marker includes that function's original assembly from the disassembly, and links it in retail's
order with the rest of the disassembly. PAL's build compiles PAL's unit of each file, as
`make VERSION=eu` does, and its markers include PAL's own assembly. Each function lands at its
retail address by link order and alignment alone: the linker script holds no address but the
program's base. `verify.py` then compares the output with the retail executable.

- **The check** is `verify.py`'s last line: `MATCH` for retail's bytes, or `DIFFER` with the first
  offset that differs, and exit status 1. Notes before it name the files that no longer have
  retail's shape. Edited source still links: what follows an edit moves along, and the game's
  code checksums are computed again (for unchanged source they come out as retail's words).
- **The tables.** Most of `matching/config/` and `matching/layout/` is written from the
  disassembly by a tool with a `--check` mode (`inventory.py`, `classify_asm.py`, `layout.py`,
  `classes.py`, `tables.py`, `padding.py`, `data_check.py`, `version_check.py`, `progress.py`,
  `nonmatching.py`); `version_check.py` also checks every C function at its PAL counterpart.
  [AGENTS.md](AGENTS.md) lists them all. When splat's configuration changes, run
  `python3 matching/tools/layout.py [--version eu]` after `setup_asm.py` to write
  `matching/layout/` again (for PAL from the pairing of its code with US's), and `--check` to see
  that it still agrees with the disassembly. The program's own constants in `matching/layout/`
  are kept by hand for US: the game's code checksums (`checksums.tsv`, from the code that reads
  them).
- **Markers and names**: `python3 matching/tools/markers.py check` (every marker still finds its
  place in `src/`) and `python3 matching/tools/names.py check` (the name tables and
  `matching/include/names.h` agree).
- **Unit tests**: `python3 -m unittest discover -s matching/tests -t matching/tests` (no disc
  needed; a few also run on your disc's executable when it is there).

### Checks for a change

If you change `src/` (other than `src/asm/` and `src/vu/`) or `matching/`, run these besides
`make check`:

- `python3 -m unittest discover -s matching/tests -t matching/tests`, and
  `python3 matching/tools/markers.py check`;
- after a change to a name table: `python3 matching/tools/names.py header`, then `check`;
- with your disc, after a change to `src/`: `python3 matching/tools/verify.py` (and
  `--version eu`), which must print `MATCH`; `python3 matching/tools/address_check.py` (and
  `--version eu`), which must print `0 problems`; and `python3 matching/tools/version_check.py`,
  whose counts must not change;
- after a change to what is matched or counted: `python3 matching/tools/progress.py`, and commit
  the reports it writes.

## Checking the game's build against retail

`python3 matching/tools/address_check.py [--version eu]` checks the game's build against retail's
executable. It builds the game as the Makefile does, with `COMPILE` set to
`matching/tools/exact_compile.py`, into `matching/build/game/<version>/`, so that the code of
every function the source shares with retail is retail's words. It then links the build's objects
again with their relocations, maps each address the build uses (a call's target, a `%hi`/`%lo`
pair, a pointer or jump table in the data) back to retail's through the objects' symbols (the
readable names through `matching/config/names/`, PAL's through `matching/layout/eu/names.tsv`),
and compares it with what retail holds at the same place. Every other word of a function or of
the data is compared as it is, and a word that holds the address of one of retail's functions as
a plain number is reported: the build moves what it names. Functions of our own writing
(`src/asm/`) have no retail place; `--own` lists what they use. Every other function must be
retail's code, whatever its size (AGENTS.md, "Rules"): one that is not is a problem unless
`matching/config/other_code.tsv` gives the reason. It prints `0 problems` for both versions. It found why the first PAL build did not boot: PAL's table of the third kernel patch's
handlers held retail's addresses as numbers (`0x1FBC30`, `0x1FC000`), as US's once did, so the
kernel's word copy ran in the middle of another function. PAL now builds the shared table, which
takes both addresses from the functions.

Checked on 2026-12-10 against retail's PAL executable: the entry is func_00100008 (the program
header's, filled in after the link), every PAL function but the 151 linker leftovers is defined,
the four code checksums come to zero, and `.vutext` differs from the US build's in the guard-band
word alone (15.8, retail PAL's value). Of the functions built from C, 724 are byte for byte
retail's and 3,839 are retail's but for the addresses in them (calls, `%hi` and `%lo` halves: the
hand-written replacements move what follows them); 2 differ otherwise, as their US counterparts
do in the US build (ResetGameSession and RunConstructorsOnce, which name addresses by sums the
layout changes). Its sections are retail's sizes but for `.text`, which the hand-written
replacements make 0x4B4 bytes longer, and `.vutext`, our own microprograms.

### The replacements of src/asm/ and src/vu/

Each function of `src/asm/` was checked against retail's: the computing ones by running retail's
instructions in a simulator and the new code side by side on thousands of random and edge-case
inputs (equal in every case), the system ones by a written comparison of what each instruction
does. The patch of the TLB's system calls (`g_tlbPatchCode`, 2026-12-24) was run side by side with
retail's on a model of the TLB and COP0's registers: 60,000 calls with random entries, wired counts
and arguments, the refused ones among them, gave the same result, the same 48 entries, the same COP0
registers and the same stores, and every number from 0 to 0xFF finds a handler in both or in
neither. The patch of the alarms (`g_alarmPatchCode` and `g_alarmHandlerCallerCode`, 2026-12-24) was
run the same way on a model of timer 3, INTC and the kernel's way into and out of an alarm's
function: 3,200 sessions of 120 random calls and interrupts, with up to 64 alarms set, times across
the counter's wrap, alarms due together, and functions that set and cancel alarms themselves, gave the
same 1,098,720 events (each result, each function run with its arguments, `$gp`, stack and Status, and the
timer's mode and compare value while it interrupts), and nine faults put into ours were each found.
The two differ in one case the kernel should never meet: on an interrupt with no alarm set, retail's
runs a stale one and ours turns the interrupt off. In PCSX2 2.8.2 on 2026-12-24 both patches were
in the kernel's memory in both builds. The US build (BIOS 1.60) formatted a memory card, played into
the first level and saved, its card waits running on the alarm patch; the PAL build (BIOS 1.60) ran
past the boot videos; and each, made to end through TerminateProgram, came back to the console's
menu, for which the TLB patch writes the entries. Neither patch has run on a console. The
microprograms of `src/vu/` were run side by side with retail's in the VU simulator
([VU_RETAIL.md](docs/VU_RETAIL.md)).

Speed was measured the same way, side by side. For the EE's C, by a cost model run on the
instructions each executes: two-way in-order issue (at most one load or store, one branch and one
128-bit multimedia operation a cycle), loads usable two cycles after they issue, backward branches
predicted taken, and every access a cache hit; the general shape of the processor, not a measured
timing. Each routine is at least as fast as retail's under it at the sizes the game's callers pass
(the movies' motion compensation 0.75 to 0.98 times retail's cycles). The microprograms' cycles
are in VU_RETAIL.md.

In PCSX2 on 2026-12-09, the US game build with the C replacements reached the title screen in the
same time as the matching build (19.5 s to the end of the boot videos, 36 s to frame 1000), and
played a movie with the same picture, speed and sound.

To find which replacement a difference in behavior comes from, build the game with a file's
original assembly taken from the disassembly:
`python3 matching/tools/rebuild.py --game --retail-asm src/sdk/command_channel.cpp` (repeatable;
a file of the column `shared` of `matching/config/asm_files.tsv`), into
`matching/build/game/SCUS_971.98`. For the microprograms, `python3 matching/tools/build.py
--vu-source FILE` links the game's source in retail's layout (the tables of
`matching/layout/<version>/`) with another section source, such as one including parts of
retail's (`python3 matching/tools/vu_retail.py disasm`, never committed), into
`matching/build/layout/<version>/`.

## The matching rules

Only retail's bytes inside a build that is identical to retail count as a match. Functions are
plain C++, with a short list of named exceptions. [AGENTS.md](AGENTS.md) has the rules in full,
and [docs/AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md) the method, step by step.

## Credits

- [splat](https://github.com/ethteck/splat), [spimdisasm](https://github.com/Decompollaborate/spimdisasm), [rabbitizer](https://github.com/Decompollaborate/rabbitizer): splitting and MIPS disassembly.
- [objdiff](https://github.com/encounter/objdiff): the report format, validated in CI.
- [ByteMatch](https://bytematch.dev): progress tracking.
- [decomp-permuter](https://github.com/simonlindholm/decomp-permuter): the permuter the near-miss tools drive (fetched into the gitignored `matching/tools/ext/`, never committed).
