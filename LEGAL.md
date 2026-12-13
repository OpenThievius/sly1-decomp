# Legal

## What the project is

This is a **decompilation** of the PS2 game *Sly Cooper and the Thievius
Raccoonus* into C++ source, for the NTSC-U release (`SCUS_971.98`) and the PAL
release (`SCES_509.17`). With the original compiler, the source builds a
working executable of each.

## License

All of the repository is dedicated to the public domain under **CC0 1.0
Universal** ([LICENSE](LICENSE)). This includes:

- the tools, tests and build files;
- the configuration and layout tables and the headers;
- the documentation;
- the decompiled source in `src/`, including the hand-written assembly and VU
  microprograms that replace retail's.

Every source file begins with the line `SPDX-License-Identifier: CC0-1.0`.

CC0 only reaches what the contributors wrote. The game itself is not theirs to
give away. Its copyright belongs to Sony Interactive Entertainment, and the
decompiled source reconstructs how that program behaves. The contributors give
up their own rights in that work. They grant no right at all to the original
game, its code or its assets.

`config/`, `layout/` and `matching/config/` hold facts about the retail
executables. These are addresses, sizes, the layout of sections, checksums,
and the names the project chose. No game code is in those tables.

## Our own work only

Contributors write everything here, deriving it from the retail executable of a
disc they own and from public hardware documentation. Nothing is taken from
anyone else's work. One narrow exception: the library archives in the toolchain
each contributor installs to build may be read for their members' source-file
kind (`.S` or `.c`) and, for the compiler's runtime, compared word for word with
retail, to confirm how a library function was built and where one of its files
ends. Nothing from them enters the repository (AGENTS.md, "Rules").

| Source | Allowed? |
|---|---|
| Code from any other project | No. That includes other decompilations and ports of this game. Their code, symbol maps, file splits, names and notes are all off limits. |
| Libraries inside the retail executable (Sony's libraries, the compiler's runtime) | Decompiled from retail, the same as the game's own code. |
| The May 2002 preview disc | Never. The tools recognize it, but no code, data, names, types or file lists come from it ([matching/docs/PROTOTYPE.md](matching/docs/PROTOTYPE.md)). |
| Free tools the project runs (splat, spimdisasm, wibo and others) | Each contributor installs them. They are not in the repository. |

## Never in the repository

None of the following may be committed, even for a moment on a branch:

- a disc image, a boot executable, or any other file from a disc;
- anything generated from those files: `matching/asm/`, `matching/assets/`, `build/`, dumps;
- a compiler, assembler, linker or other SDK binary;
- Sony SDK source, samples or headers, or a recreation of them;
- leaked or NDA material.

CI runs `tests/check_repository.py` on every push to `master` and every pull
request against it. It calls `tools/proprietary.py`, which refuses:

- binaries, disc images and archives;
- game data folders;
- toolchain files and symbolic links;
- Sony SDK headers and banners;
- pasted disassembly and dumps of retail data.

The same holds outside the repository. Game data does not go in an issue, a
pull request or a chat, and that includes files a tool made from your own
disc. Put what you see into words instead.

## Sources you may work from

- the retail executables of a disc you own, studied with disassembly, Ghidra,
  m2c or emulators;
- hardware documentation that is public;
- free tools, within their licenses.

When a function resembles SDK sample code, work it out from the assembly.

## What this means in practice

A clone holds tools and source code. It never holds assets or the retail
executables. Building the game needs a compiler each contributor supplies, and
playing it needs the game's data from a disc the player owns. The matching
build ([matching/README.md](matching/README.md)) reads the retail executable
from that disc too, on the contributor's own machine.

*Sly Cooper* is a trademark of Sony Interactive Entertainment. This fan
project is unofficial. Neither Sucker Punch Productions nor Sony Interactive
Entertainment is affiliated with it or endorses it.
