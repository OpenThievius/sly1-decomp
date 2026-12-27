<img align="right" width="108" alt="OpenThievius icon" src="branding/openthievius.png">

# Sly Cooper and the Thievius Raccoonus (PS2) Decompilation

[![OpenThievius](https://img.shields.io/badge/Project-OpenThievius-2a6db5?logo=github&logoColor=white)](https://github.com/OpenThievius/OpenThievius)
[![Discord](https://img.shields.io/badge/Discord-Join%20Community-5865F2?logo=discord&logoColor=white)](https://discord.gg/58HZCCvxHh)

A complete **decompilation** of the PlayStation 2 game *Sly Cooper and the Thievius Raccoonus* (Sucker Punch Productions, 2002) to C++. It covers two releases: NTSC-U v1.00 (`SCUS_971.98`) and PAL (`SCES_509.17`, *Sly Raccoon*). The project is part of **[OpenThievius](https://github.com/OpenThievius/OpenThievius)**.

`make` builds the NTSC-U executable from this repository and the original compiler, with no disc; `make VERSION=eu` builds the PAL one. A second build, the matching build in [`matching/`](matching/README.md), rebuilds both retail executables byte for byte from the same C++, which proves the source is the game's own code, compiled as the original was. It holds everything about the original executables' addresses and layout. It needs your disc, because there the assembly functions and VU microprograms are retail's own instructions, which can't be hosted here. `make` uses replacements written for this project instead (`src/asm/`, `src/vu/`).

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
| [wibo](https://github.com/decompals/wibo) or Wine | Runs the compiler where it is a Windows program (the SDK's); native Linux builds of the compilers need none ([`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md)) |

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
   make                              # built: build/us/SCUS_971.98
   make VERSION=eu                   # built: build/eu/SCES_509.17, the PAL version
   ```

4. Run it in a PS2 emulator with your disc for the game's data: `pcsx2-qt -elf build/us/SCUS_971.98 -- <disc image>` (the PAL executable with the PAL disc).

[`docs/BUILDING.md`](docs/BUILDING.md) describes what the build does and how its hand-written parts (`src/asm/`, `src/vu/`) were checked against retail's.

### Editing the source

Edit or add files in `src/` and run `make`: it compiles what changed and links `build/us/SCUS_971.98`. Only the program's start has a fixed address, so when code or data grows or shrinks, everything after it moves and the executable still runs.

```sh
make            # built: build/us/SCUS_971.98
make check      # the source checks and the unit tests (no disc, no compiler)
make clean      # removes build/
```

- **The game's code checksums** (four CRC-32 checks of its own code) are computed after the link, so an edited build does not trip them.
- **A new file** gets a line in the link list, `link/us.txt` (and `link/eu.txt` if PAL links it), where its code belongs. Its static initializers run at start-up: the build lists every file's (`tools/constructors.py`).

---

## Supported versions

- **NTSC-U** (`SCUS_971.98`) is the primary target.
- **PAL** (`SCES_509.17`, *Sly Raccoon*) uses the same source, with its own code where its bytes differ written under `VERSION_EU`, and the one library only it links in `src/eu/only/`. `make VERSION=eu` builds it.
- The tools recognize the May 2002 prototype, but nothing is derived from it ([`matching/docs/PROTOTYPE.md`](matching/docs/PROTOTYPE.md)).

The game is C++, compiled with SN Systems' GCC 2.95.3 ([`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md)). Its data is stored on the disc outside the file system and contains no code ([`docs/DISC.md`](docs/DISC.md)).

---

## Documentation

| Document | Contents |
|---|---|
| [`docs/BUILDING.md`](docs/BUILDING.md) | Building the game, and its hand-written parts |
| [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md) | Compiler, assembler and flags, and how each was measured |
| [`docs/PORTING.md`](docs/PORTING.md) | Where the PS2-specific code is, for porting |
| [`docs/VU_MICROCODE.md`](docs/VU_MICROCODE.md) | The VU microprograms and their assembler |
| [`docs/DISC.md`](docs/DISC.md), [`docs/OBJECTS.md`](docs/OBJECTS.md) | The disc's data formats, and the level data's object classes and events |
| [`docs/NAMING.md`](docs/NAMING.md) | How functions, globals and types are named |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | Completed and planned work |
| [`AGENTS.md`](AGENTS.md) | Repository layout, the rules and every tool |

---

## Contributing

Contributions are welcome in several areas: code readability, research into the game's data formats, tooling and documentation.

- Read [`CONTRIBUTING.md`](CONTRIBUTING.md) and [`AGENTS.md`](AGENTS.md) first. The core rules: derive everything from the retail executable of your own disc and public hardware documentation, take nothing from anyone else's work, and commit nothing proprietary.
- Claim tasks in the pinned **[Contributor coordination](https://github.com/OpenThievius/sly1-decomp/issues/1)** issue.
- Run `make check` before committing.
- Discussion, questions and coordination take place on **[Discord](https://discord.gg/58HZCCvxHh)**.

---

## Credits

sly1-decomp is part of [OpenThievius](https://github.com/OpenThievius/OpenThievius). The decompilation is its contributors' work, derived from the retail executable of a disc they own and from public hardware documentation; nothing comes from other projects or from the prototype ([`LEGAL.md`](LEGAL.md#our-own-work-only)).

Thanks to the developers of [OpenRAC](https://github.com/OpenRAC/OpenRAC), whose PlayStation 2 *Ratchet & Clank* decompilations inspired this project.

The build runs the Windows compiler with [wibo](https://github.com/decompals/wibo) on Linux and macOS; each contributor installs it.

---

## License

- The repository is dedicated to the public domain under [CC0 1.0 Universal](LICENSE). [`LEGAL.md`](LEGAL.md) explains what this covers.
- It contains no third-party code ([`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)) and nothing proprietary: no game data, no SDK code or headers, no toolchain.
- *Sly Cooper* is a trademark of Sony Interactive Entertainment. Sucker Punch Productions developed the game. This is an unofficial fan project, not affiliated with or endorsed by either company.
