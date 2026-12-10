# The matching build

The game builds from the repository alone (`make`, [README](../README.md)). This folder is the
second, secondary build: it rebuilds each version's **retail executable byte for byte** from the
disassembly of your own disc and the same C of `src/`, and checks it. It is how the source was
matched. Some of what it links cannot be hosted in the repository: the functions written in
assembly and the VU microprograms exist only as retail's own instructions, so this build takes
them from the disassembly of your disc, while the game's build uses non-matching replacements
written for this project (`src/asm/`, `src/vu/`). Every change to `src/` (but `src/asm/` and
`src/vu/`) must still print `MATCH` here. Everything it needs or makes lives under `matching/`; it shares the
source (PAL's own definitions, `src/eu/`, among it), the headers, `config/` and `layout/` with the
game's build, and imports the shared modules of `tools/`. Paths below are relative to the repository's root.

| Path | Contents |
|---|---|
| [`AGENTS.md`](AGENTS.md) | the matching rules, the tables and every command of this build |
| `tools/`, `tests/` | its tools (setup, splat, rebuild and verify, check, the searches, the tables) and their unit tests |
| `config/` | the splat configurations, retail's symbols, the function tables and PAL's pairing, the class and function-pointer maps, the results of the PAL checks |
| `nonmatching/` | near misses, never linked |
| `docs/` | the matching method ([AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md)), the compiler's behavior (`toolchain/`), the original assembly ([ASM_CLASSIFICATION.md](docs/ASM_CLASSIFICATION.md)), the versions ([VERSIONS.md](docs/VERSIONS.md)) |
| `baserom/`, `asm/`, `assets/`, `build/` | your discs and what is made from them; git ignores them |

> [!NOTE]
> Nothing made from your disc is ever committed: not the executables, the disassembly, splat's
> output or a build ([LEGAL.md](../LEGAL.md)).

## Setup

Besides what the game's build needs ([docs/BUILDING.md](../docs/BUILDING.md): Python, GNU
binutils for MIPS, the compiler linked as `toolchain`, wibo), this build needs a disc image you
own: NTSC-U `SCUS-97198`, optionally PAL `SCES-50917`.

1. Register the disc images. Place them in `matching/baserom/` under any name (an `.iso`, or the
   `.img` of a raw CD dump), or pass the folder that contains them. For each recognized version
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

`matching/tools/verify.py` rebuilds the version (`matching/tools/rebuild.py`: the C of `src/`,
compiled with `SLY1_MATCHING` so that each `ASM_FUNC` marker includes its original assembly from
the disassembly, linked in retail's order with what is left of it; PAL's build compiles PAL's unit
of each file, as `make VERSION=eu` does, with the markers including PAL's own assembly) and prints `MATCH` when the
output is identical to the retail executable.

```sh
python3 matching/tools/verify.py                 # MATCH: matching/build/us/SCUS_971.98 sha1 57dc305d... with N functions from C
python3 matching/tools/verify.py --version eu    # PAL only; MATCH: matching/build/eu/SCES_509.17 sha1 f23240fc... with N functions from C
```

- **The check** is `verify.py`'s last line: `MATCH` for retail's bytes, or `DIFFER` with the first
  offset that differs, and exit status 1. Notes before it name the files that no longer have
  retail's shape. Edited source rebuilds too: the link moves what follows an edit along, and the
  game's code checksums are computed again; for retail's source they come out as retail's words.
- **The tables.** Most of `matching/config/` and `layout/us/` is written from the disassembly by a
  tool with a `--check` mode (`inventory.py`, `classify_asm.py`, `layout.py`, `classes.py`,
  `tables.py`, `padding.py`, `data_check.py`, `progress.py`, `nonmatching.py`); `version_check.py`
  checks every C function at its PAL counterpart. [AGENTS.md](AGENTS.md) lists them all.
- **Unit tests**: `python3 -m unittest discover -s matching/tests -t matching/tests` (no disc
  needed; a few run on your disc's executable when it is there).

## The matching rules

Only retail's bytes inside a build that is identical to retail count as a match. Functions are
plain C++, with a short list of named exceptions; [AGENTS.md](AGENTS.md) has the rules in full,
and [docs/AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md) the method, step by step.
