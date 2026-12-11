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

Everything this build needs or makes is under `matching/`. It shares the source (PAL's own code
under `VERSION_EU` and the whole files only PAL links, `src/eu/only/`, included), the headers,
`config/` and `layout/` with the game's build, and imports the shared modules of `tools/`. The
game's build never reads `matching/` (tests/test_separation.py checks that the modules
tools/build.py imports never name it). Paths below are relative to the repository's root.

| Path | Contents |
|---|---|
| [`AGENTS.md`](AGENTS.md) | the matching rules, the tables and every command of this build |
| `tools/`, `tests/` | its tools (setup, splat, rebuild and verify, check, the searches, the tables) and their unit tests |
| `config/` | the splat configurations, retail's symbols, the class and function-pointer maps, the results of the PAL checks |
| `nonmatching/` | near misses, never linked |
| `docs/` | the matching method ([AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md)), how the compiler builds retail's code ([toolchain/](docs/toolchain/README.md)), the original assembly ([ASM_CLASSIFICATION.md](docs/ASM_CLASSIFICATION.md)), the versions ([VERSIONS.md](docs/VERSIONS.md)), retail's VU microprograms and the simulator ([VU_RETAIL.md](docs/VU_RETAIL.md)) |
| `baserom/`, `asm/`, `assets/`, `build/` | your discs and what is made from them; git ignores them |

> [!NOTE]
> Nothing made from your disc is ever committed: not the executables, the disassembly, splat's
> output or a build ([LEGAL.md](../LEGAL.md)).

## Progress

Live figures: **[bytematch.dev/OpenThievius/sly1-decomp](https://bytematch.dev/OpenThievius/sly1-decomp)**.

<!-- progress:begin (matching/tools/progress.py) -->
| Version | Region | Target | Code | Functions | In the committed report |
|---|---|---|---|---|---|
| v1.00 | NTSC-U (North America) | `SCUS_971.98` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | 4,807 of 4,807 functions, 100.00% of code (4,541 exact C, 266 original assembly; 0 C with inline assembly to match) |
| v1.00 | PAL (Europe; En, Fr, De, Es, It) | `SCES_509.17` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | 4,832 of 4,832 functions, 100.00% of code (4,565 exact C, 267 original assembly; 0 C with inline assembly to match) |

A US function counts when the build links its C and still prints `MATCH`; a PAL function when that same C also builds PAL's bytes at its counterpart (`matching/tools/version_check.py`) and PAL's build, linking it, still prints `MATCH`. Original assembly (hand-written code and the linker's leftovers, `matching/docs/ASM_CLASSIFICATION.md`) counts as finished too and is shown apart from the exact C. C with inline assembly (compiled C around a few instructions the compiler cannot emit) is C still to match, with shared helpers (matching/AGENTS.md).
<!-- progress:end -->

## Status

- **Every function of both versions is matched**, and `matching/nonmatching/` holds no near
  misses. Every C function of `src/` builds PAL's bytes at its PAL counterpart too
  (`matching/tools/version_check.py`: 4,565 match; 21 have no PAL counterpart), and every
  function only PAL has is defined (under `VERSION_EU`, or in `src/eu/only/`).
- **All data counts as complete** in both versions: US 431,059 bytes, PAL 464,563. That is the
  globals the C defines (`matching/config/<version>/c_data.tsv`), the alignment padding between
  them and the VU microprograms ([ASM_CLASSIFICATION.md](docs/ASM_CLASSIFICATION.md)).
- **Original assembly**: the functions not made from C and the linker's leftovers, 266 in US
  (`layout/us/original_asm.tsv`, plus PAL's own in `matching/config/eu/original_asm.tsv`).
- **File boundaries**: every byte of code, 0x100000 to 0x211E0C, is in one of the 198 source
  files of `layout/us/files.tsv`, each proved by building it whole. Where retail does not prove an
  edge, the file's head says so and gives the range it could lie in.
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

## Verify

```sh
python3 matching/tools/verify.py                 # MATCH: matching/build/us/SCUS_971.98 sha1 57dc305d... with N functions from C
python3 matching/tools/verify.py --version eu    # PAL only; MATCH: matching/build/eu/SCES_509.17 sha1 f23240fc... with N functions from C
```

`verify.py` runs `matching/tools/rebuild.py`, which compiles the C of `src/` with `SLY1_MATCHING`
defined, so that each `ASM_FUNC` marker includes that function's original assembly from the
disassembly, and links it in retail's order with the rest of the disassembly. PAL's build
compiles PAL's unit of each file, as `make VERSION=eu` does, and its markers include PAL's own
assembly. Each function lands at its retail address by link order and alignment alone: the linker
script holds no address but the program's base. `verify.py` then compares the output with the
retail executable.

- **The check** is `verify.py`'s last line: `MATCH` for retail's bytes, or `DIFFER` with the first
  offset that differs, and exit status 1. Notes before it name the files that no longer have
  retail's shape. Edited source still links: what follows an edit moves along, and the game's
  code checksums are computed again (for unchanged source they come out as retail's words).
- **The tables.** Most of `matching/config/` and `layout/` is written from the disassembly by a
  tool with a `--check` mode (`inventory.py`, `classify_asm.py`, `layout.py`, `classes.py`,
  `tables.py`, `padding.py`, `data_check.py`, `version_check.py`, `progress.py`,
  `nonmatching.py`); `version_check.py` also checks every C function at its PAL counterpart.
  [AGENTS.md](AGENTS.md) lists them all. When splat's configuration changes, run
  `python3 matching/tools/layout.py [--version eu]` after `setup_asm.py` to write `layout/` again
  (for PAL from the pairing of its code with US's), and `--check` to see that it still agrees
  with the disassembly. The program's own constants in `layout/` are kept by hand for US: the
  game's code checksums (`checksums.tsv`, from the code that reads them).
- **Unit tests**: `python3 -m unittest discover -s matching/tests -t matching/tests` (no disc
  needed; a few also run on your disc's executable when it is there).

### Checks for a change

If you change `src/` (other than `src/asm/` and `src/vu/`) or `matching/`, run these besides
`make check`:

- `python3 -m unittest discover -s matching/tests -t matching/tests`;
- with your disc, after a change to `src/`: `python3 matching/tools/verify.py` (and
  `--version eu`), which must print `MATCH`, and `python3 matching/tools/version_check.py`,
  whose counts must not change;
- after a change to what is matched or counted: `python3 matching/tools/progress.py`, and commit
  the reports it writes.

## Checking the game's build against retail

`python3 matching/tools/address_check.py [--version eu]` checks a finished game build (`make`,
`make VERSION=eu`) against retail's executable. It links the build's objects again with their
relocations, maps each address the build uses (a call's target, a `%hi`/`%lo` pair, a pointer or
jump table in the data) back to retail's through the names that spell a retail address, and
compares it with what retail holds at the same place. Every other word of a function or of the
data is compared as it is, and a word that holds the address of one of retail's functions as a
plain number is reported: the build moves what it names. Functions of our own writing
(`src/asm/`) have no retail place; `--own` lists what they use. It prints `0 problems` for both
versions. It found why the first PAL build did not boot: PAL's table of the third kernel patch's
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
does. The microprograms of `src/vu/` were run side by side with retail's in the VU simulator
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
`python3 matching/tools/rebuild.py --game --retail-asm src/sdk/pad.c` (repeatable), into
`matching/build/game/SCUS_971.98`. For the microprograms, `python3 tools/build.py --vu-source FILE`
builds with another section source, such as one including parts of retail's
(`python3 matching/tools/vu_retail.py disasm`, never committed).

## The matching rules

Only retail's bytes inside a build that is identical to retail count as a match. Functions are
plain C++, with a short list of named exceptions. [AGENTS.md](AGENTS.md) has the rules in full,
and [docs/AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md) the method, step by step.

## Credits

- [splat](https://github.com/ethteck/splat), [spimdisasm](https://github.com/Decompollaborate/spimdisasm), [rabbitizer](https://github.com/Decompollaborate/rabbitizer): splitting and MIPS disassembly.
- [objdiff](https://github.com/encounter/objdiff): the report format, validated in CI.
- [ByteMatch](https://bytematch.dev): progress tracking.
- [decomp-permuter](https://github.com/simonlindholm/decomp-permuter): the permuter the near-miss tools drive (fetched into the gitignored `matching/tools/ext/`, never committed).
