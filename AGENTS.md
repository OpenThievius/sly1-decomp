# Instructions for agents

These are the rules for any AI agent (Claude, Codex or another) that works here. Read this page
to the end before you change a file. After it, read README.md, CONTRIBUTING.md, LEGAL.md and
docs/ROADMAP.md. Matching functions, and anything else under `matching/`, has rules of its own on
top of these: read [matching/AGENTS.md](matching/AGENTS.md) before that work.

## The project in brief

- The game: *Sly Cooper and the Thievius Raccoonus* for the PS2, decompiled to C++.
- First target: NTSC-U, `SCUS_971.98`. Second target: PAL, `SCES_509.17`.
- The May 2002 prototype: the tools can identify it, but we never take anything from it
  (docs/PROTOTYPE.md).
- Language and compiler: the game is **C++**, compiled with SN Systems' GCC 2.95.3 for the PS2
  (docs/TOOLCHAIN.md).
- Two builds share the source:
  - **The game's build** (`make`, docs/BUILDING.md) builds `build/SCUS_971.98` from the
    repository and your compiler alone: no disc, nothing copied from one. It links the C of `src/`,
    the hand-written files of `src/asm/` and the VU microprograms of `src/vu/` in retail's layout
    (`layout/us/`), with no address in its linker script but the program's base. `make VERSION=eu`
    builds PAL's, `build/eu/SCES_509.17`, the same way from the same source, with PAL's own
    definitions (`src/eu/`), in PAL's layout (`layout/eu/`).
  - **The matching build** (`matching/`, secondary) rebuilds each version's retail executable byte
    for byte from the disassembly of your own disc and the same C. Both versions print `MATCH`,
    each linking the C (PAL's units with its own definitions), and every C function lands at its
    retail address by order and alignment alone. Nothing in the game's build reads `matching/` (tests/test_separation.py).
- **`src/` is the matching build's source too.** Every change to it (but `src/asm/` and `src/vu/`)
  follows matching/AGENTS.md's matching rules, and the matching build must still print `MATCH`
  after it.

### Where things live

Paths are relative to the repository's root.

| Path | Contents | Written by |
| --- | --- | --- |
| `Makefile` | `make` (`VERSION=eu` for PAL), `make check`, `make clean` | by hand |
| `config/versions.json` | each version's serial, role, and disc and executable checksums | by hand, rarely |
| `config/cflags.tsv` | the compiler and the flags for each source file | by hand |
| `layout/us/` | what the build knows of retail's link layout, never retail's bytes (docs/BUILDING.md): the functions (`functions.tsv`), the real source files with where each one's sections start (`files.tsv`), the regions of the executable (`layout.tsv`), the runtime routines and vtables the compiler names (`libcalls.tsv`), retail's names for compiler-made functions and function-local statics (`generated.tsv`, `statics.tsv`), the original assembly and linker leftovers (`original_asm.tsv`), splat's linker script as the skeleton (`script.ld`), the names given to addresses outside every label (`symbols.tsv`), the data labels (`labels.tsv`), the game's code checksums (`checksums.tsv`) and the program entry's constants (`program.tsv`) | the matching build's tools (matching/AGENTS.md); `generated.tsv`, `statics.tsv`, `files.tsv` and `checksums.tsv` by hand |
| `layout/eu/` | the same for PAL, at PAL's addresses, with its functions' pairing with US's (`map.tsv`) and PAL's address of every name the source gives by a US address (`names.tsv`); no `statics.tsv` or `original_asm.tsv` (US's apply) (docs/BUILDING.md, "The PAL version") | `matching/tools/layout.py --version eu`; `functions.tsv` and `map.tsv` by `matching/tools/inventory.py`, `layout.tsv` by hand |
| `tools/symbols.py` | the common name map that lets source-reading tools use either name of a symbol | by hand |
| `config/names/`, `include/names.h` | readable names for functions and globals that are named by address, each with evidence. One table per source file, laid out as `src/` and `src/` are (`config/names/game/value.tsv`), one for globals (`data.tsv`), and the macros made from them (docs/NAMING.md) | by hand; `names.h` by `tools/names.py header` |
| `include/functions/<file>.h` | prototypes of all functions a source file defines, spelled as in the definition. Game files include these and do not declare other files' functions themselves | `tools/headers.py write` |
| `src/game/XXXXXXXX.cpp` | matched game C++, one file for each 16 KiB window of `.text` | you |
| `src/game/<name>.cpp`, `layout/us/files.tsv` | a real source file, found in retail and proved by building it as a whole (matching/docs/AGENT_WORKFLOW.md). The table gives its code range and the start of its data | you, by hand |
| `src/sdk/XXXXXXXX.cpp` | matched library code in the same windows, compiled with Sony's 2.9-ee-991111, named per file in `config/cflags.tsv` (docs/TOOLCHAIN.md) | you |
| `src/eu/<file>/<function>.cpp` | a PAL-only definition of a function (or a global, `D_XXXXXXXX.cpp`) whose PAL bytes are different, built in PAL's unit of the shared file (tools/version_units.py, matching/docs/VERSIONS.md) | you |
| `src/eu/only/` | whole files only PAL links (`matching/config/eu/files_only.tsv`) | you |
| `src/libm/XXXXXXXX.cpp` | the math library (0x204F68–0x2093F0) in the same windows, compiled with Sony's Linux 2.9-ee-991111-01 when the toolchain includes it (docs/TOOLCHAIN.md) | you |
| `include/` | headers of our own | by hand |
| `src/asm/<file>.{c,cpp,s}`, `config/asm_files.tsv` | the build's definitions of a file's original assembly functions, written from what they do; not the matching build's source (docs/BUILDING.md). The table names the shared file whose `ASM_FUNC` functions each defines, in link order | you |
| `src/vu/*.vsm` | the build's VU microprograms, our own, and the `.vutext` section around them (docs/VU_MICROCODE.md) | you |
| `config/modern_baseline.tsv` | the port errors each file may still have in the modern compiler's check | `tools/modern_check.py --baseline` |
| `tools/`, `tests/` | the build's tools and the checks of the source, and their unit tests | by hand |
| `docs/` | building, porting, the game's structure and data, the VU microcode, naming, research and decisions | by hand |
| `include/macro.inc` | label macros for the disassembly, for GNU as (splat's built-in ones are turned off) | by hand |
| `matching/` | the matching build: its tools, tables, docs and near misses (matching/AGENTS.md) | |
| `progress/<version>/report.json`, the README table | the ByteMatch data | `matching/tools/progress.py` |
| `build/`, `toolchain`, `wibo`, `include/labels.inc`, `include/include_asm.h` | what the build makes, and the links to your compiler and its runner (the last two are left over from older splat runs) | never committed |

The build's tools take their paths from `tools/versions.py`.

## Commands

| Command | Purpose |
| --- | --- |
| `make` (or `python3 tools/build.py [-j N] [--vu-source FILE]`) | builds what changed and links `build/SCUS_971.98`, the game with no code from a disassembly, edited or not (an edit moves what follows; the game's code checksums are computed again); prints `built: build/SCUS_971.98` (docs/BUILDING.md) |
| `make VERSION=eu` (or `python3 tools/build.py --version eu`) | the same for PAL: `build/eu/SCES_509.17` (docs/BUILDING.md, "The PAL version") |
| `make check` | the fast checks of the source (`tools/headers.py check`, `tools/modern_check.py --check`), the unit tests and `tests/check_repository.py`; no disc and no compiler needed |
| `make clean` | removes `build/` |
| `python3 tools/toolchain.py` | locates the compiler (`SLY1_TOOLCHAIN`) and the runner for it (`SLY1_RUNNER`, wibo, wine), then compiles a test unit |
| `python3 tools/vu.py asm SOURCE.vsm -o OUT.bin [--version us]` | assembles VU microcode in our source syntax (docs/VU_MICROCODE.md) |
| `python3 tools/headers.py write\|check` | generates the headers in include/functions/ from the definitions, or checks that they agree (CI, via tests/test_headers.py) |
| `python3 tools/modern_check.py [--check]` | syntax-only compile of the source with a modern Clang, finding code a port's compiler would refuse (CI holds this at zero; docs/PORTING.md lists what a port must still rewrite) |
| `python3 tools/names.py header\|check\|apply` | readable names: `header` turns `config/names/` into `include/names.h` (moving each row to its proper table), `check` checks the tables' rules (a slow scan of every identifier; tests/test_names.py checks the tables in CI), and `apply [--dry-run] [FILE ...]` puts the readable names into declarations and definitions (docs/NAMING.md) |
| `python3 -m unittest discover -s tests` | unit tests for the build's tools (CI) |
| `python3 tools/proprietary.py` | searches everything git would commit for game data or proprietary material |
| `python3 tests/check_repository.py` | runs `proprietary.py` and the license-header check (CI) |

The matching build's commands (setup from your disc, splat, `verify.py`, the matching and search
tools, the tables' `--check`s, `progress.py`) are in matching/AGENTS.md.

## Matching rules

They are in [matching/AGENTS.md](matching/AGENTS.md), "Matching rules": what counts as a match,
plain C++ and its helpers, the named exceptions, assembly at file scope, `volatile`,
`do { } while (0)`, unused locals, flags, pragmas, globals and near misses; and, in "Which model
does what", how workers and models share matching work. They bind every change to `src/` (but
`src/asm/` and `src/vu/`), whichever build you work in.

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
  only where a proved file needs it, since the compiler writes that string from the class name
  (docs/NAMING.md). Never a name recalled from the game or another project.

## Coordinating work

The pinned [Contributor coordination](https://github.com/OpenThievius/sly1-decomp/issues/1) issue
coordinates matching work. It is a noticeboard. It is not a task queue and not a record of what is
done: `master` is the authority.

- **One comment per contributor.** Before you match anything or give work to agents, check that
  your contributor has exactly one comment in the issue, and add it if missing. Edit that comment
  in place. Never edit another person's comment.
- **Your own reservations only.** Put the scope first: one or a few source files
  (`src/game/00118000.cpp`), then single functions where a file scope would be too large. Do not
  copy or summarize other people's reservations.
- **A cap of 500 unfinished functions per contributor**, counting all branches, worktrees and
  agents. Functions already on `master` are not counted; local matches and open pull requests are.
- **Read the other comments first** and do not overlap. Another person's scope belongs to them;
  ask in a comment if you need it.
- **A reservation ends** once its functions are on `master`, or when you release them in your
  comment.
- **Agents** check their contributor's comment and the remaining allowance before they start or
  assign work. They never grow a reservation beyond 500, and never touch any other comment.

## Rules

- **Everything is our own derivation.** Everything here is derived from the retail executable of
  your own disc and from public hardware documentation; nothing is taken from anyone else's work:
  no code, symbol maps, splits, names or notes from other decompilations or ports of this game,
  and no third-party code. Never use Sony's SDK source, samples or headers, or any leaked or NDA
  material, even as a reference.
- **The toolchain's archives have two uses, and only these.** `matching/tools/classify_asm.py` reads the
  source-file name (`.S` or `.c`) recorded by a member of the toolchain's `libc.a` or `libm.a`, to
  classify a function as original assembly (matching/docs/ASM_CLASSIFICATION.md). For the compiler's
  runtime, a member of the toolchain's `libgcc.a` may be read for the same source-file kind and
  compared word for word with retail (relocations masked) to confirm where one of the runtime's
  files ends (matching/docs/toolchain/still-to-qualify.md, "The runtime's files"). Nothing else is read
  from the archives, and nothing from them enters the repository.
- **Nothing from the prototype.** No code, data, symbol names, signatures, types, field names or
  file lists from it, and no tool that extracts them. You may look at it to understand a function
  only if what you then write is wholly your own, reasoned from retail's bytes (docs/PROTOTYPE.md).
  If unsure, treat it as copied and leave it out.
- **No proprietary material, ever**: disc images, executables, `matching/asm/`, `matching/assets/`, build output,
  dumps, the compiler or any SDK binary, SDK headers, or symbolic links to a toolchain or disc.
  Not in a commit, on a branch or in a pull request. `tools/proprietary.py` checks this (it runs
  from `tests/check_repository.py` and in CI). Never weaken it to let a file through.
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
