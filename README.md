<img align="right" width="108" alt="OpenThievius icon" src="branding/openthievius.png">

# Sly Cooper and the Thievius Raccoonus (PS2) Decompilation

[![OpenThievius](https://img.shields.io/badge/Project-OpenThievius-2a6db5?logo=github&logoColor=white)](https://github.com/OpenThievius/OpenThievius)
[![Discord](https://img.shields.io/badge/Discord-Join%20Community-5865F2?logo=discord&logoColor=white)](https://discord.gg/58HZCCvxHh)
[![Progress report](https://github.com/OpenThievius/sly1-decomp/actions/workflows/progress.yml/badge.svg)](https://github.com/OpenThievius/sly1-decomp/actions/workflows/progress.yml)
[![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent)](https://bytematch.dev/OpenThievius/sly1-decomp)
[![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions)](https://bytematch.dev/OpenThievius/sly1-decomp)

A complete **matching decompilation** of the PlayStation 2 game *Sly Cooper and the Thievius Raccoonus* (Sucker Punch Productions, 2002). The primary target is `SCUS_971.98`, NTSC-U v1.00. The project is part of **[OpenThievius](https://github.com/OpenThievius/OpenThievius)**.

Compiling the C++ source with the game's original compiler reproduces the retail executable byte for byte. All functions of both supported versions match, and names and types are readable throughout. The matching build is maintained as a regression test during ongoing cleanup and development of the native port.

> [!NOTE]
> The repository contains **no game assets, retail executables or disassembly**. Building requires a legally owned copy of the game. Read [`LEGAL.md`](LEGAL.md) before contributing.

---

## Progress

Live figures: **[bytematch.dev/OpenThievius/sly1-decomp](https://bytematch.dev/OpenThievius/sly1-decomp)**.

<!-- progress:begin (tools/progress.py) -->
| Version | Region | Target | Code | Functions | In the committed report |
|---|---|---|---|---|---|
| v1.00 | NTSC-U (North America) | `SCUS_971.98` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCUS_971.98)](https://bytematch.dev/OpenThievius/sly1-decomp/SCUS_971.98) | 4,807 of 4,807 functions, 100.00% of code (4,540 exact C, 267 original assembly; 0 C with inline assembly to match) |
| v1.00 | PAL (Europe; En, Fr, De, Es, It) | `SCES_509.17` | [![Code](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Code&measure=matched_code_percent&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | [![Functions](https://bytematch.dev/OpenThievius/sly1-decomp.svg?mode=shield&label=Functions&measure=matched_functions&version=SCES_509.17)](https://bytematch.dev/OpenThievius/sly1-decomp/SCES_509.17) | 4,831 of 4,831 functions, 100.00% of code (4,564 exact C, 267 original assembly; 0 C with inline assembly to match) |

A US function counts when the build links its C and still prints `MATCH`; a PAL function when that same C also builds PAL's bytes at its counterpart (`tools/version_check.py`). Original assembly (hand-written code and the linker's leftovers, `docs/ASM_CLASSIFICATION.md`) counts as finished too and is shown apart from the exact C. C with inline assembly (compiled C around a few instructions the compiler cannot emit) is C still to match, with shared helpers (AGENTS.md).
<!-- progress:end -->

## Supported versions

- **NTSC-U** (`SCUS_971.98`) is the primary target.
- **PAL** (`SCES_509.17`, *Sly Raccoon*) uses the same C; its bytes are reproduced exactly from its own assembly. [`docs/VERSIONS.md`](docs/VERSIONS.md) compares the two.
- The E3 prototype of May 2002 is detected by the tools, but nothing is derived from it ([`docs/PROTOTYPE.md`](docs/PROTOTYPE.md)).

### Build facts

- Each function lands at its retail address by link order and alignment alone; the linker script holds no address but the program's base. Most are built from C; 311 are built from their original assembly because they were hand-written or are linker leftovers.
- 99.97% of the US data is C. Part of the PAL data is still built from its disassembly ([`docs/ROADMAP.md`](docs/ROADMAP.md)).
- The game is C++, compiled with SN Systems' GCC 2.95.3 ([`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md)).
- The game data is stored on the disc outside the file system and contains no code ([`docs/DISC.md`](docs/DISC.md)).

---

## Quick start

### Requirements

| Requirement | Notes |
|---|---|
| Python 3.9 or later, and git | |
| GNU binutils for MIPS | `brew install mips-linux-gnu-binutils`, or `binutils-mips-linux-gnu` from the distribution |
| [wibo](https://github.com/decompals/wibo) or Wine | Runs the compiler, which is a Windows program |
| A disc image you own | NTSC-U `SCUS-97198`; optionally PAL `SCES-50917` |

### Building

1. Clone the repository.
   ```sh
   git clone https://github.com/OpenThievius/sly1-decomp.git
   cd sly1-decomp
   ```

2. Register the disc images. Place them in `baserom/` under any name (an `.iso`, or the `.img` of a raw CD dump), or pass the folder that contains them. For each recognized version the script prints `ok: us baserom/us/SCUS_971.98 ...`.
   ```sh
   python3 tools/setup.py            # or: python3 tools/setup.py ~/path/to/discs
   ```

3. Install the Python packages and split the executables (the `eu` line only with the PAL disc).
   ```sh
   python3 -m venv venv && venv/bin/pip install -r tools/requirements.txt
   venv/bin/python tools/setup_asm.py --version us
   venv/bin/python tools/setup_asm.py --version eu    # PAL only
   ```

4. Supply the compiler. The build needs SN Systems' GCC 2.95.3, which built the game, and Sony's 2.9-ee-991111, which built its libraries, both from Sony's PlayStation 2 SDK 2.4. They are proprietary: the project does not distribute them or say where to get them, and you must obtain them yourself. Link the compiler's `ee/gcc` directory and wibo into the checkout (git ignores both links; [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md) has what the tools expect).
   ```sh
   ln -s /path/to/ee/gcc toolchain
   ln -s /path/to/wibo wibo
   python3 tools/toolchain.py        # finds both and compiles a test unit
   ```

5. Build and verify. `tools/verify.py` runs the build and prints `MATCH` when the output is identical to the retail executable.
   ```sh
   python3 tools/verify.py                 # MATCH: build/us/SCUS_971.98 sha1 57dc305d... with N functions from C
   python3 tools/verify.py --version eu    # PAL only; MATCH: build/eu/SCES_509.17 sha1 f23240fc...
   ```

### Editing the source

The source builds like any other: edit or add files in `src/`, run `tools/build.py`, and it compiles what changed and links `build/us/SCUS_971.98`. Nothing in the link sits at a fixed address but the program's start, so an edit that grows or shrinks code or data moves everything after it along, and the executable still runs. Checking it against retail is a separate step.

```sh
# edit files in src/ ...
python3 tools/build.py      # built: build/us/SCUS_971.98
python3 tools/verify.py     # DIFFER: ... (MATCH once the source is retail's again)
```

- **The check** is `tools/verify.py`'s last line: `MATCH` for retail's bytes, or `DIFFER` with the first offset that differs, and exit status 1. Notes before it name the files that no longer have retail's shape.
- **The game's code checksums** (four CRC-32 checks of its own code) are computed after the link, so an edited build does not trip them; for retail's source they come out as retail's words.
- **A new file** goes after everything else of its kind (code, constants, data, zero-filled data). A static initializer in it does not run: the game's list of initializers is a table in `src/lib/constructor_list.cpp`.

---

## Documentation

| Document | Contents |
|---|---|
| [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md) | Compiler, assembler and flags, and how each was measured |
| [`docs/AGENT_WORKFLOW.md`](docs/AGENT_WORKFLOW.md) | Step-by-step function matching, for people and AI agents |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | Completed and planned work |
| [`docs/PORTING.md`](docs/PORTING.md) | Location of the PS2-specific code, for porting |
| [`AGENTS.md`](AGENTS.md) | Repository layout and the usage of every tool |

---

## Contributing

Contributions are accepted in several areas: code readability, research into the game's data formats, the native port, tooling and documentation.

- Read [`CONTRIBUTING.md`](CONTRIBUTING.md) and [`AGENTS.md`](AGENTS.md) first. The core rules: derive everything from the retail executable of your own disc and public hardware documentation, take nothing from anyone else's work, and commit nothing proprietary.
- Claim tasks in the pinned **[Contributor coordination](https://github.com/OpenThievius/sly1-decomp/issues/1)** issue.
- Run `python3 -m unittest discover -s tests` and `python3 tests/check_repository.py` before committing.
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
