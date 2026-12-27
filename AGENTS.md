# Instructions for agents

These are the rules for any AI agent (Claude, Codex or another) that works here. Read this page
to the end before you change a file. Then read README.md, CONTRIBUTING.md, LEGAL.md and
docs/ROADMAP.md. Work on the matching build, under `matching/`, has rules of its own on top of
these: read [matching/AGENTS.md](matching/AGENTS.md) before that work.

## The project in brief

- The game: *Sly Cooper and the Thievius Raccoonus* for the PS2, decompiled to C++.
- First target: NTSC-U, `SCUS_971.98`. Second target: PAL, `SCES_509.17`.
- The May 2002 prototype: the tools can identify it, but we never take anything from it
  (matching/docs/PROTOTYPE.md).
- The compiler: SN Systems' GCC 2.95.3 for the PS2, and Sony's 2.9-ee-991111 for the libraries
  (docs/TOOLCHAIN.md).
- `make` (docs/BUILDING.md) builds `build/us/SCUS_971.98` from the repository and your compiler
  alone, with no disc. It compiles the C and C++ of `src/`, the hand-written files of `src/asm/`
  and the VU microprograms of `src/vu/`, and links the files `link/us.txt` lists, in that order,
  with the linker scripts of `link/`. `make VERSION=eu` builds PAL's `build/eu/SCES_509.17` from
  the same source, with `VERSION_EU` defined (PAL's code is written in the shared files under that
  macro), linking `link/eu.txt`, which adds the whole files only PAL links (`src/eu/only/`).
- `src/` is also the source of the matching build ([matching/README.md](matching/README.md)),
  which rebuilds the retail executables byte for byte. Every change to `src/`, except `src/asm/`
  and `src/vu/`, follows the matching rules (matching/AGENTS.md). Nothing in the game's build
  reads `matching/` (tests/test_separation.py checks this).

### Where things live

Paths are relative to the repository's root.

| Path | Contents | Written by |
| --- | --- | --- |
| `Makefile` | `make` (`VERSION=eu` for PAL), `make check`, `make clean` | by hand |
| `link/us.txt`, `link/eu.txt` | the files each version links, in link order | by hand |
| `link/sly1.ld`, `link/aliases.ld` | the linker script: the sections and the stack, heap and `_gp` symbols (`sly1.ld`), and the names the compiler's runtime goes by (`aliases.ld`) | by hand |
| `config/cflags.tsv` | the compiler and the flags for each source file | by hand |
| `config/modern_baseline.tsv` | the port errors each file may still have in the modern compiler's check | `tools/modern_check.py --baseline` |
| `include/` | headers of our own | by hand |
|`include/functions/<file>.h`|prototypes of all functions a source file defines and `extern` declarations of its globals (but those a header of `include/` declares itself, ahead of the type), spelled as in the definition (with `noreturn` where the file's own prototype says so): those only PAL has under `#ifdef VERSION_EU`, and PAL's own signature of a function both have under `#ifdef VERSION_EU` with US's under `#else`. Files include these and do not declare other files' functions or globals themselves, nor their own ahead of the definition, but for a global whose type is the file's own, which no header can declare (`tools/headers.py left` lists them); the few declarations whose type must differ from the definition's, because retail's code needs the caller's view, stay with that caller (`VIEWED` and `OWN_DECLARATIONS` in `tools/headers.py`; matching/docs/VERSIONS.md, rule 4)|`tools/headers.py write`|
| `src/game/<name>.cpp` | the game's C++, one file per source file of the original game | you |
| `src/sdk/<name>.{c,cpp}` | Sony's libraries and the compiler's runtime, with the compiler named per file in `config/cflags.tsv` (docs/TOOLCHAIN.md) | you |
| `src/libm/<name>.c` | the math library, compiled with Sony's Linux 2.9-ee-991111-01 (docs/TOOLCHAIN.md) | you |
| `src/game/`, `src/sdk/` under `VERSION_EU` | PAL's code, in the shared file at the smallest unit that differs: a few lines of a body, a whole definition (`#ifdef VERSION_EU`, PAL's, `#else`, US's, `#endif`), what only one version has (`#ifdef`/`#ifndef VERSION_EU` where that version has it); types and constants that differ are defined per version in their headers or at the file's top (matching/docs/VERSIONS.md, "PAL's own C") | you |
| `src/eu/only/` | whole files only PAL links | you |
|`src/asm/<file>.{c,cpp,s}`|the build's definitions of the functions the original wrote in assembly, written from what they do, its own patches for the console's kernel, and `launch_patch.cpp`, which stands in for a file the build leaves out (docs/BUILDING.md)|you|
| `src/vu/*.vsm` | the build's VU microprograms, our own, and the `.vutext` section around them (docs/VU_MICROCODE.md) | you |
| `tools/`, `tests/` | the build's tools, the checks of the source, and their unit tests | by hand |
| `docs/` | building, porting, the game's structure and data, the VU microcode, naming, plans | by hand |
| `matching/` | the matching build: the original's layout, the names' evidence tables, its tools, docs and near misses (matching/AGENTS.md) | |
| `build/`, `toolchain`, `wibo` | the build's output, and the links to your compiler and its runner | never committed |

## Commands

| Command | Purpose |
| --- | --- |
| `make` | compiles what changed and links `build/us/SCUS_971.98` (with `.elf` and `.map` beside it), then fills in the game's code checksums (`tools/checksums.py`). Prints `built: build/us/SCUS_971.98` (docs/BUILDING.md) |
| `make VERSION=eu` | the same for PAL: `build/eu/SCES_509.17` |
|`make check`|the fast checks of the source: `tools/modern_check.py --check`, the unit tests (`tests/test_headers.py` checks what `tools/headers.py check` does) and `tests/check_repository.py`; needs no disc and none of the game's compilers|
| `make clean` | removes `build/` |
| `python3 tools/compile.py SRC OUT [-D NAME]` | compiles one file with its flags from `config/cflags.tsv`, writing `OUT.d` beside it (the Makefile's `COMPILE`) |
| `python3 tools/toolchain.py` | locates each release's compilers and the assembler (`SLY1_TOOLCHAIN`: the SDK's `ee/gcc` tree or a folder of native trees, docs/TOOLCHAIN.md) and the runner for Windows ones (`SLY1_RUNNER`, wibo, wine), then compiles a test unit with each |
| `python3 tools/vu.py asm SOURCE.vsm -o OUT.bin [--version us]` | assembles VU microcode in our source syntax (docs/VU_MICROCODE.md) |
| `python3 tools/headers.py write\|check\|left` | generates the headers in include/functions/ from the definitions, checks that they agree and that no file writes their declarations again (CI, through tests/test_headers.py), or lists the definitions no header declares, with the reason |
| `python3 tools/modern_check.py [--check]` | syntax-only compile of the source with a modern Clang, finding code a port's compiler would refuse (CI holds this at zero; docs/PORTING.md lists what a port must still rewrite) |
| `python3 -m unittest discover -s tests` | unit tests for the build's tools (CI) |
| `python3 tools/proprietary.py [--since COMMIT]` | searches everything git would commit for game data or proprietary material, and with `--since` what each commit after COMMIT holds (CI) |
| `python3 tests/check_repository.py` | runs `proprietary.py` and the license-header check (CI) |

The matching build's commands, including the readable names' tables, are in matching/AGENTS.md.

## Matching rules

They are in [matching/AGENTS.md](matching/AGENTS.md). They bind every change to `src/` except
`src/asm/` and `src/vu/`, whichever build you work in.

## Our own names and types

Retail is stripped, so we choose every function, type, field and file name ourselves, from what
retail's code does.

- Functions and globals have readable names in the source; each name has its evidence in the
  matching build's tables (docs/NAMING.md).
- Never use an internal name you remember from the original game's source, its prototype or
  another project. A Hungarian prefix such as `psw`, `plo` or `grf` is a sign of one.
- Names of the game's public content (characters, items, levels, moves and modes, as players know
  them) are allowed for what the code is shown to be, with evidence tying the code to it, marked
  `[inference]` where it rests on behavior alone (docs/NAMING.md, "Where a name comes from").
- The single exception is a name spelled by retail's own bytes: the type-name strings of the C++
  runtime's type information in retail's `.rodata` (`9bad_alloc` is the class `bad_alloc`). Use it
  only where a source file needs it, since the compiler writes that string from the class name
  (docs/NAMING.md). Never a name recalled from the game or another project.

## Coordinating work

The pinned [Contributor coordination](https://github.com/OpenThievius/sly1-decomp/issues/1) issue
coordinates matching work. It is a noticeboard. It is not a task queue and not a record of what is
done: `master` is the authority.

- **One comment per contributor.** Before you match anything or give work to agents, check that
  your contributor has exactly one comment in the issue, and add it if missing. Edit that comment
  in place. Never edit another person's comment.
- **Your own reservations only.** Put the scope first: one or a few source files
  (`src/game/agent.cpp`), then single functions where a file scope would be too large. Do not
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

- **The game's build compiles to retail's code.** `make` and `make VERSION=eu` must give, for
  every function of `src/` outside `src/asm/` and the VU section (`src/vu/`), retail's code word
  for word at the build's own addresses, as the matching build does. A function may differ only
  for an explicit reason, written in `matching/config/other_code.tsv` (the function, its file and
  why, such as a flag the game's build needs that retail's compile did not use). Run
  `python3 matching/tools/address_check.py` (and `--version eu`) after any change to `src/` or to
  the build: it fails on a function that differs with no such row (docs/BUILDING.md, "Where the
  code differs from retail's"). The files of `src/asm/` and `src/vu/` are our own code and are
  not held to retail's.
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
  only if what you then write is wholly your own, reasoned from retail's bytes (matching/docs/PROTOTYPE.md).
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
