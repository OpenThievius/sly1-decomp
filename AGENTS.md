# Instructions for agents

These are the rules for any AI agent (Claude, Codex or another) that works here. Read this page
to the end before you change a file. Then read README.md, CONTRIBUTING.md, LEGAL.md and
docs/ROADMAP.md. Work on the matching build, under `matching/`, has rules of its own on top of
these: read [matching/AGENTS.md](matching/AGENTS.md) before that work.

## The project in brief

- The game: *Sly Cooper and the Thievius Raccoonus* for the PS2, decompiled to C++.
- First target: NTSC-U, `SCUS_971.98`. Second target: PAL, `SCES_509.17`.
- The May 2002 prototype: the tools can identify it, but we never take anything from it
  (docs/PROTOTYPE.md).
- The compiler: SN Systems' GCC 2.95.3 for the PS2, and Sony's 2.9-ee-991111 for the libraries
  (docs/TOOLCHAIN.md).
- `make` (docs/BUILDING.md) builds `build/SCUS_971.98` from the repository and your compiler
  alone, with no disc. It links the C and C++ of `src/`, the hand-written files of `src/asm/` and
  the VU microprograms of `src/vu/` in retail's layout (`layout/us/`). Its linker script holds no
  address but the program's base. `make VERSION=eu` builds PAL's `build/eu/SCES_509.17` from the
  same source, with `VERSION_EU` defined (PAL's code is written in the shared files under that
  macro; the per-function files of `src/eu/` that remain are being retired), in PAL's layout
  (`layout/eu/`).
- `src/` is also the source of the matching build ([matching/README.md](matching/README.md)).
  Every change to `src/`, except `src/asm/` and `src/vu/`, follows the matching rules
  (matching/AGENTS.md). Nothing in the game's build reads `matching/`
  (tests/test_separation.py checks this).

### Where things live

Paths are relative to the repository's root.

| Path | Contents | Written by |
| --- | --- | --- |
| `Makefile` | `make` (`VERSION=eu` for PAL), `make check`, `make clean` | by hand |
| `config/versions.json` | each version's serial, role, and disc and executable checksums | by hand, rarely |
| `config/cflags.tsv` | the compiler and the flags for each source file | by hand |
| `config/asm_files.tsv` | which shared file's original assembly functions each file of `src/asm/` defines, in link order | by hand |
| `layout/us/` | what the build knows of retail's link layout, never retail's bytes (docs/BUILDING.md): the functions (`functions.tsv`), the source files and where their sections start (`files.tsv`), the regions of the executable (`layout.tsv`), the runtime routines and vtables the compiler names (`libcalls.tsv`), retail's names for compiler-made functions and function-local statics (`generated.tsv`, `statics.tsv`), the original assembly and linker leftovers (`original_asm.tsv`), the linker script's skeleton (`script.ld`), names for addresses outside every label (`symbols.tsv`), the data labels (`labels.tsv`), the game's code checksums (`checksums.tsv`) and the program entry's constants (`program.tsv`) | the matching build's tools (matching/AGENTS.md); `generated.tsv`, `statics.tsv`, `files.tsv` and `checksums.tsv` by hand |
| `layout/eu/` | the same for PAL, at PAL's addresses, with its functions' pairing with US's (`map.tsv`) and PAL's address of every name the source gives by a US address (`names.tsv`); US's `statics.tsv` and `original_asm.tsv` apply (docs/BUILDING.md, "The PAL version") | the matching build's tools; `layout.tsv` by hand |
| `config/names/`, `include/names.h` | readable names for functions and globals named by address, each with evidence: one table per source file, laid out as `src/` is (`config/names/game/agent.tsv`), one for globals (`data.tsv`), and the macros made from them (docs/NAMING.md) | by hand; `names.h` by `tools/names.py header` |
| `config/unnamed.tsv` | the globals and fields still named by address or offset, each with the reason (docs/NAMING.md) | by hand |
| `config/modern_baseline.tsv` | the port errors each file may still have in the modern compiler's check | `tools/modern_check.py --baseline` |
| `include/` | headers of our own | by hand |
| `include/functions/<file>.h` | prototypes of all functions a source file defines, spelled as in the definition, those only PAL has under `#ifdef VERSION_EU`. Game files include these and do not declare other files' functions themselves, but for a function only PAL has whose definition is still a file of `src/eu/`: its PAL callers declare it in their `VERSION_EU` block (matching/docs/VERSIONS.md) | `tools/headers.py write` |
| `include/macro.inc` | label macros for assembly listings, for GNU as | by hand |
| `src/game/<name>.cpp` | the game's C++, one file per source file found in retail; `layout/us/files.tsv` gives each file's code range and the start of its data | you |
| `src/sdk/<name>.{c,cpp}` | Sony's libraries and the compiler's runtime, with the compiler named per file in `config/cflags.tsv` (docs/TOOLCHAIN.md) | you |
| `src/libm/<name>.c` | the math library, compiled with Sony's Linux 2.9-ee-991111-01 (docs/TOOLCHAIN.md) | you |
| `src/game/`, `src/sdk/` under `VERSION_EU` | PAL's code, in the shared file at the smallest unit that differs: a few lines of a body, a whole definition (`#ifdef VERSION_EU`, PAL's, `#else`, US's, `#endif`), what only one version has (`#ifdef`/`#ifndef VERSION_EU` where that version has it); types and constants that differ are defined per version in their headers or at the file's top (matching/docs/VERSIONS.md, "PAL's own C") | you |
| `src/eu/<dir>/<file>/<function>.cpp` | the older form, being retired file by file: a PAL-only definition of a function (or of a global, `D_XXXXXXXX.cpp`) whose PAL bytes differ, built in PAL's unit of the shared file (`tools/version_units.py`). Add none; a file moved to the convention leaves no folder here | you |
| `src/eu/only/` | whole files only PAL links | you |
| `src/asm/<file>.{c,cpp,s}` | the build's definitions of a file's original assembly functions, written from what they do (docs/BUILDING.md) | you |
| `src/vu/*.vsm` | the build's VU microprograms, our own, and the `.vutext` section around them (docs/VU_MICROCODE.md) | you |
| `tools/`, `tests/` | the build's tools, the checks of the source, and their unit tests | by hand |
| `tools/symbols.py` | the common name map that lets source-reading tools use either name of a symbol | by hand |
| `docs/` | building, porting, the game's structure and data, the VU microcode, naming, plans | by hand |
| `matching/` | the matching build: its tools, tables, docs and near misses (matching/AGENTS.md) | |
| `build/`, `toolchain`, `wibo` | the build's output, and the links to your compiler and its runner | never committed |

The build's tools take their paths from `tools/versions.py`.

## Commands

| Command | Purpose |
| --- | --- |
| `make` (or `python3 tools/build.py [-j N] [--vu-source FILE]`) | compiles what changed and links `build/SCUS_971.98`, edited or not: an edit moves what follows it, and the game's code checksums are computed again. Prints `built: build/SCUS_971.98` (docs/BUILDING.md) |
| `make VERSION=eu` (or `python3 tools/build.py --version eu`) | the same for PAL: `build/eu/SCES_509.17` (docs/BUILDING.md, "The PAL version") |
| `make check` | the fast checks of the source (`tools/headers.py check`, `tools/modern_check.py --check`), the unit tests and `tests/check_repository.py`; needs no disc and no compiler |
| `make clean` | removes `build/` |
| `python3 tools/toolchain.py` | locates the compiler (`SLY1_TOOLCHAIN`) and the runner for it (`SLY1_RUNNER`, wibo, wine), then compiles a test unit |
| `python3 tools/vu.py asm SOURCE.vsm -o OUT.bin [--version us]` | assembles VU microcode in our source syntax (docs/VU_MICROCODE.md) |
| `python3 tools/headers.py write\|check` | generates the headers in include/functions/ from the definitions, or checks that they agree (CI, through tests/test_headers.py) |
| `python3 tools/modern_check.py [--check]` | syntax-only compile of the source with a modern Clang, finding code a port's compiler would refuse (CI holds this at zero; docs/PORTING.md lists what a port must still rewrite) |
| `python3 tools/names.py header\|check\|apply` | readable names: `header` turns `config/names/` into `include/names.h` (moving each row to its proper table), `check` checks the tables' rules (a slow scan of every identifier; tests/test_names.py checks the tables in CI), and `apply [--dry-run] [FILE ...]` puts the readable names into declarations and definitions (docs/NAMING.md) |
| `python3 -m unittest discover -s tests` | unit tests for the build's tools (CI) |
| `python3 tools/proprietary.py` | searches everything git would commit for game data or proprietary material |
| `python3 tests/check_repository.py` | runs `proprietary.py` and the license-header check (CI) |

The matching build's commands are in matching/AGENTS.md.

## Matching rules

They are in [matching/AGENTS.md](matching/AGENTS.md). They bind every change to `src/` except
`src/asm/` and `src/vu/`, whichever build you work in.

## Our own names and types

Retail is stripped, so we choose every function, type, field and file name ourselves, from what
retail's code does.

- Functions and globals keep their address names. Readable names are macros from `config/names/`,
  each with evidence; docs/NAMING.md describes the convention.
- Never use an internal name you remember from the original game's source, its prototype or
  another project. A Hungarian prefix such as `psw`, `plo` or `grf` is a sign of one.
- Names of the game's public content (characters, items, levels, moves and modes, as players know
  them) are allowed for what the code is shown to be, with evidence tying the code to it, marked
  `[inference]` where it rests on behavior alone (docs/NAMING.md, "Where a name comes from").
- The single exception is a name spelled by retail's own bytes: the type-name strings of the C++
  runtime's type information in retail's `.rodata` (`9bad_alloc` is the class `bad_alloc`). Use it
  only where a source file needs it, since the compiler writes that string from the class name
  (docs/NAMING.md). Never a name recalled from the game or another project.

## Rules

- **Everything is our own derivation.** Everything here is derived from the retail executable of
  your own disc and from public hardware documentation; nothing is taken from anyone else's work:
  no code, symbol maps, splits, names or notes from other decompilations or ports of this game,
  and no third-party code. Never use Sony's SDK source, samples or headers, or any leaked or NDA
  material, even as a reference.
- **The toolchain's archives have two uses, and only these.** The source-file name (`.S` or `.c`)
  recorded by a member of the toolchain's `libc.a` or `libm.a` may be read, to classify a function
  as original assembly (matching/docs/ASM_CLASSIFICATION.md). For the compiler's runtime, a member
  of the toolchain's `libgcc.a` may be read for the same source-file kind and compared word for
  word with retail (relocations masked) to confirm where one of the runtime's files ends
  (matching/docs/toolchain/still-to-qualify.md, "The runtime's files"). Nothing else is read from
  the archives, and nothing from them enters the repository.
- **Nothing from the prototype.** No code, data, symbol names, signatures, types, field names or
  file lists from it, and no tool that extracts them. You may look at it to understand a function
  only if what you then write is wholly your own, reasoned from retail's bytes (docs/PROTOTYPE.md).
  If unsure, treat it as copied and leave it out.
- **No proprietary material, ever**: disc images, executables, `matching/asm/`,
  `matching/assets/`, build output, dumps, the compiler or any SDK binary, SDK headers, or symbolic
  links to a toolchain or disc. Not in a commit, on a branch or in a pull request.
  `tools/proprietary.py` checks this (it runs from `tests/check_repository.py` and in CI). Never
  weaken it to let a file through.
- **License.** The whole repository is CC0 1.0 Universal (LICENSE). Every source file carries
  `SPDX-License-Identifier: CC0-1.0` at its top, and the check enforces it.
- **English, in American spelling,** for everything that lands here: docs, comments, commit
  messages, tool output and readable names (`color`, `center`, `gray`, `initializer`, `normalize`,
  `behavior`, `license`, `canceled`, `labeled`; docs/NAMING.md). The game's own text and quoted
  legal text stay as they are.
- **Do not delete what you did not create**, and do not touch other people's uncommitted work.
- **The branch is `master`.** Never rewrite its history and never force-push to it.

## Commits

The rules (CONTRIBUTING.md, "Commits"):

- Use Conventional Commits with a scope: `feat(us): ...`, `fix(tools): ...`, `docs: ...`,
  `build: ...`, `chore: ...`. The summary states what the change does or what is now true, in lower
  case and with no full stop.
- Write a prose body wrapped at 72 columns, covering what changed, why, and what you verified (the
  commands and their output).
- Make each commit one logical change, and leave the tools and checks working after each.
- Add no `Co-authored-by:` trailers or other attribution lines for AI tools.
- Push or open pull requests only when asked to.
