<img align="right" width="108" alt="OpenThievius icon" src="branding/openthievius.png">

# Sly Cooper and the Thievius Raccoonus (PS2) Decompilation

[![OpenThievius](https://img.shields.io/badge/Project-OpenThievius-2a6db5?logo=github&logoColor=white)](https://github.com/OpenThievius/OpenThievius)
[![Discord](https://img.shields.io/badge/Discord-Join%20Community-5865F2?logo=discord&logoColor=white)](https://discord.gg/58HZCCvxHh)
[![Progress report](https://github.com/OpenThievius/sly1-decomp/actions/workflows/progress.yml/badge.svg)](https://github.com/OpenThievius/sly1-decomp/actions/workflows/progress.yml)
[![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent)](https://bytematch.dev/OpenThievius/sly1-decomp)
[![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions)](https://bytematch.dev/OpenThievius/sly1-decomp)

A complete **decompilation** of the PlayStation 2 game *Sly Cooper and the Thievius Raccoonus* (Sucker Punch Productions, 2002). It covers two releases: NTSC-U v1.00 (`SCUS_971.98`) and PAL (`SCES_509.17`, *Sly Raccoon*). The project is part of **[OpenThievius](https://github.com/OpenThievius/OpenThievius)**.

`make` builds the NTSC-U executable from this repository and the original compiler, with no disc, and `make VERSION=eu` the PAL one. The same C++ also rebuilds the NTSC-U and PAL retail executables byte for byte ([`matching/`](matching/README.md)), but that build needs your disc: its assembly functions and VU microprograms exist only as retail's instructions, which can't be hosted here. `make` uses replacements written for this project instead (`src/asm/`, `src/vu/`).

> [!NOTE]
> The repository contains **no game assets, retail executables or disassembly**. Playing the game requires a legally owned copy of it. Read [`LEGAL.md`](LEGAL.md) before contributing.

---

## Building the game

### Requirements

| Requirement | Notes |
|---|---|
| Python 3.9 or later, `make` and git | |
| GNU binutils for MIPS | `brew install mips-linux-gnu-binutils`, or `binutils-mips-linux-gnu` from the distribution |
| The compiler | SN Systems' GCC 2.95.3, which built the game, and Sony's 2.9-ee-991111, which built its libraries, both from Sony's PlayStation 2 SDK 2.4 |
| [wibo](https://github.com/decompals/wibo) or Wine | Runs the compiler, which is a Windows program |

### Building

1. Clone the repository.
   ```sh
   git clone https://github.com/OpenThievius/sly1-decomp.git
   cd sly1-decomp
   ```

2. Supply the compiler. It is proprietary: the project does not distribute it or say where to get it, and you must obtain it yourself. Link the compiler's `ee/gcc` directory and wibo into the checkout (git ignores both links; [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md) has what the tools expect).
   ```sh
   ln -s /path/to/ee/gcc toolchain
   ln -s /path/to/wibo wibo
   python3 tools/toolchain.py        # finds both and compiles a test unit
   ```

3. Build.
   ```sh
   make                              # built: build/SCUS_971.98
   make VERSION=eu                   # built: build/eu/SCES_509.17, the PAL version
   ```

4. Run it in a PS2 emulator with your disc for the game's data: `pcsx2-qt -elf build/SCUS_971.98 -- <disc image>` (the PAL executable with the PAL disc).

[`docs/BUILDING.md`](docs/BUILDING.md) describes what the build does and how its hand-written parts (`src/asm/`, `src/vu/`) were checked against retail's.

### Editing the source

The source builds like any other: edit or add files in `src/`, run `make`, and it compiles what changed and links `build/SCUS_971.98`. Nothing in the link sits at a fixed address but the program's start, so an edit that grows or shrinks code or data moves everything after it along, and the executable still runs.

```sh
# edit files in src/ ...
make            # built: build/SCUS_971.98
make check      # the source checks and the unit tests (no disc, no compiler)
make clean      # removes build/
```

- **The game's code checksums** (four CRC-32 checks of its own code) are computed after the link, so an edited build does not trip them.
- **A new file** goes after everything else of its kind (code, constants, data, zero-filled data). A static initializer in it does not run: the game's list of initializers is a table in `src/sdk/constructor_list.cpp`.
- **Matching.** `src/` is also the matching build's source: with your disc, `python3 matching/tools/verify.py` prints `MATCH` while it is retail's, or `DIFFER` with the first offset that differs ([`matching/README.md`](matching/README.md)).

---

## Progress

Live figures: **[bytematch.dev/OpenThievius/sly1-decomp](https://bytematch.dev/OpenThievius/sly1-decomp)**.

<!-- progress:begin (matching/tools/progress.py) -->
| Version | Region | Target | Code | Functions | In the committed report |
|---|---|---|---|---|---|
| v1.00 | NTSC-U (North America) | `SCUS_971.98` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | 4,807 of 4,807 functions, 100.00% of code (4,541 exact C, 266 original assembly; 0 C with inline assembly to match) |
| v1.00 | PAL (Europe; En, Fr, De, Es, It) | `SCES_509.17` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | 4,832 of 4,832 functions, 100.00% of code (4,565 exact C, 267 original assembly; 0 C with inline assembly to match) |

A US function counts when the build links its C and still prints `MATCH`; a PAL function when that same C also builds PAL's bytes at its counterpart (`matching/tools/version_check.py`) and PAL's build, linking it, still prints `MATCH`. Original assembly (hand-written code and the linker's leftovers, `matching/docs/ASM_CLASSIFICATION.md`) counts as finished too and is shown apart from the exact C. C with inline assembly (compiled C around a few instructions the compiler cannot emit) is C still to match, with shared helpers (AGENTS.md).
<!-- progress:end -->

## Supported versions

- **NTSC-U** (`SCUS_971.98`) is the primary target.
- **PAL** (`SCES_509.17`, *Sly Raccoon*) uses the same C, with its own definitions where its bytes differ (`src/eu/`): `make VERSION=eu` builds it in its own layout (`layout/eu/`), and the matching build links the same units with PAL's original assembly from its own disassembly and reproduces its bytes exactly. [`matching/docs/VERSIONS.md`](matching/docs/VERSIONS.md) compares the two.
- The E3 prototype of May 2002 is detected by the tools, but nothing is derived from it ([`docs/PROTOTYPE.md`](docs/PROTOTYPE.md)).

### Build facts

- In the matching build, each function lands at its retail address by link order and alignment alone; the linker script holds no address but the program's base. Most are built from C; 311 are built from their original assembly because they were hand-written or are linker leftovers (the game's build defines those it needs in `src/asm/`).
- All of both versions' data counts as complete: the C, the VU microprograms and the alignment padding between them. The game's build makes all of it from C ([`docs/ROADMAP.md`](docs/ROADMAP.md)).
- The game is C++, compiled with SN Systems' GCC 2.95.3 ([`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md)).
- The game data is stored on the disc outside the file system and contains no code ([`docs/DISC.md`](docs/DISC.md)).

---

## Matching

[`matching/`](matching/README.md) holds the second, secondary build: it rebuilds each version's retail executable byte for byte from the disassembly of your own disc and checks it (`MATCH`). It needs a disc image you own (NTSC-U `SCUS-97198`; optionally PAL `SCES-50917`) and splat; its tools, tables, rules and documents live there, and the game's build never reads them. [`matching/README.md`](matching/README.md) has the setup.

---

## Documentation

| Document | Contents |
|---|---|
| [`docs/BUILDING.md`](docs/BUILDING.md) | Building the game, and its hand-written parts |
| [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md) | Compiler, assembler and flags, and how each was measured |
| [`docs/PORTING.md`](docs/PORTING.md) | Location of the PS2-specific code, for porting |
| [`docs/VU_MICROCODE.md`](docs/VU_MICROCODE.md) | The VU microprograms and their assembler |
| [`docs/NAMING.md`](docs/NAMING.md) | How functions, globals and types are named |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | Completed and planned work |
| [`AGENTS.md`](AGENTS.md) | Repository layout, the rules and the usage of every tool |
| [`matching/README.md`](matching/README.md), [`matching/AGENTS.md`](matching/AGENTS.md) | The matching build: setup, verification, the matching rules and its tools |
| [`matching/docs/AGENT_WORKFLOW.md`](matching/docs/AGENT_WORKFLOW.md) | Step-by-step function matching, for people and AI agents |

---

## Contributing

Contributions are accepted in several areas: code readability, research into the game's data formats, tooling and documentation.

- Read [`CONTRIBUTING.md`](CONTRIBUTING.md) and [`AGENTS.md`](AGENTS.md) first (and [`matching/AGENTS.md`](matching/AGENTS.md) for matching work). The core rules: derive everything from the retail executable of your own disc and public hardware documentation, take nothing from anyone else's work, and commit nothing proprietary.
- Claim tasks in the pinned **[Contributor coordination](https://github.com/OpenThievius/sly1-decomp/issues/1)** issue.
- Run `make check` before committing, and with your disc `python3 matching/tools/verify.py` after a change to `src/`.
- Discussion, questions and coordination take place on **[Discord](https://discord.gg/58HZCCvxHh)**.

---

## Credits

sly1-decomp is part of [OpenThievius](https://github.com/OpenThievius/OpenThievius). The decompilation is its contributors' work, derived from the retail executable of a disc they own and from public hardware documentation; nothing comes from other projects or from the prototype ([`LEGAL.md`](LEGAL.md#our-own-work-only)).

Thanks to the developers of [OpenRAC](https://github.com/OpenRAC/OpenRAC), whose PlayStation 2 *Ratchet & Clank* decompilations inspired this project.

Tools (installed by each contributor, not part of the repository):

- [splat](https://github.com/ethteck/splat), [spimdisasm](https://github.com/Decompollaborate/spimdisasm), [rabbitizer](https://github.com/Decompollaborate/rabbitizer): splitting and MIPS disassembly.
- [wibo](https://github.com/decompals/wibo): runs the Windows compiler on Linux and macOS.
- [objdiff](https://github.com/encounter/objdiff): the report format, validated in CI.
- [ByteMatch](https://bytematch.dev): progress tracking.

---

## License

- The repository is dedicated to the public domain under [CC0 1.0 Universal](LICENSE). [`LEGAL.md`](LEGAL.md) explains what this covers.
- It contains no third-party code ([`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)) and nothing proprietary: no game data, no SDK code or headers, no toolchain.
- *Sly Cooper* is a trademark of Sony Interactive Entertainment. Sucker Punch Productions developed the game. This is an unofficial fan project, not affiliated with or endorsed by either company.
