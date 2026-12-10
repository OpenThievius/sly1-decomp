# Roadmap

What is set up, what comes next, and what is still to decide. Everything is
derived by this project from the retail executable: no code, names, maps or
splits are taken from other projects or from the prototype
([PROTOTYPE.md](PROTOTYPE.md)).

## Done

- [x] Disc recognition and executable extraction (`matching/tools/setup.py`, `matching/tools/disc.py`)
- [x] Both executables split by splat and built byte for byte from assembly (`matching/tools/rebuild.py`)
- [x] Every function of each version, and PAL's pairing with US (`matching/tools/inventory.py`)
- [x] The compiler qualified: SN GCC 2.95.3, C++, `-O2 -G0 -fno-exceptions` ([TOOLCHAIN.md](TOOLCHAIN.md))
- [x] The per-function checker, on US and on PAL (`matching/tools/check.py`)
- [x] C linked into the US build at each function's address (`tools/c_layout.py`)
- [x] The ByteMatch reports and their CI (`matching/tools/progress.py`, `.github/workflows/progress.yml`):
  units for game code, libraries and data sections, each in its category (`layout/<version>/layout.tsv`)
- [x] The coordination issue and the matching workflow ([AGENT_WORKFLOW.md](../matching/docs/AGENT_WORKFLOW.md))
- [x] Repository checks and CI that need no game data, with a scan for proprietary material
- [x] **Matching** (2026-11-13): every function of both versions. US 4,807 of 4,807 (4,498
  exact C, 311 original assembly), PAL 4,831 of 4,831 (4,520 exact C, 311 original assembly), no
  C with inline assembly left to match. `matching/nonmatching/` holds no near misses.
- [x] **Original assembly**: the 311 functions not made from C, and the linker's leftovers,
  classified in `layout/us/original_asm.tsv` and `matching/config/eu/original_asm.tsv`
  ([ASM_CLASSIFICATION.md](../matching/docs/ASM_CLASSIFICATION.md)).
- [x] **File boundaries**: every byte of code, 0x100000 to 0x211E0C, in one of 195 proved
  source files named by role (`layout/us/files.tsv`); where an edge is not proved by retail, the
  file's head says so and gives the range it could lie in.
- [x] **PAL's own code**: every function only PAL has defined under `src/eu/`, and every
  C function checked at its PAL counterpart (`matching/tools/version_check.py`: 4,520 match, 24 have none).
- [x] **The PAL executable from the repository** (2026-12-10): `make VERSION=eu` builds
  `build/eu/SCES_509.17` from the shared C, PAL's own definitions (`src/eu/`) and its layout
  (`layout/eu/`), as `make` builds US's ([BUILDING.md](BUILDING.md), "The PAL version").
- [x] **Declarations** (2026-11-14, #148): declarations agree with their functions' C
  definitions in parameters and return type (`matching/tools/params.py`, `matching/tools/decls.py`), so the source
  links with a normal linker; what is left, and the places a 64-bit port must change, are listed
  in #148.

## Next

What is still open, on 2026-12-06 (the README's table and `matching/tools/progress.py` have the counts):

1. **Data from C.** US: 99.97% of data counts (430,959 of 431,059 bytes). PAL: its data is checked at its counterparts
   (`matching/tools/version_check.py`, `matching/tools/data_check.py`, `matching/config/eu/c_data_status.tsv`): 232 of the
   273 globals match (85.8% of PAL's data counts), 25 are absent (`.bss`, no bytes in the file) and 16 differ, each for a cause
   matching/docs/VERSIONS.md lists (a PAL function with no C, a global C++ cannot write, tables PAL grew past
   US's labels, included labels, the hash tables of `global_tables.cpp`).
2. **Names and types.** Ours, from what the code does (docs/NAMING.md). Done: every C function has
   a readable name (the 151 left with their address names are the linker's leftovers of stripped
   functions, which have no role and keep them by rule; `ScriptValue`'s constructors, destructor
   and assignment are C++ members); 6,874 symbols are named in `config/names/`, PAL's own globals
   among them (`D_eu_XXXXXXXX`); every global and field the sources use has been read for a role;
   the libraries' per-function views made into one type per object (the MPEG decoder, the IOP
   clients, the exception runtime, `include/mpeg_decoder.h`, `include/mpeg_bit_reader.h`); class-id
   and size names replaced by role names, and views folded into their classes.
   Left:
   - 59 globals still named by address, each with its reason in `config/unnamed.tsv`: 48 never
     read, 8 whose role the code does not show, 3 whose only role is their value;
   - 67 fields of `include/` and 57 of the sources' local types still named by offset, listed the
     same way (92 never read, 31 whose role the code does not show, 1 whose only role is its
     value);
   - types still defined locally rather than shared in `include/`: 524 in game code and 25 PAL
     per-function copies (`src/eu/`), among them views of a class kept for a stated
     reason;
   - 136 fields of `include/` still typed `void*`: method slots; unions and generic arguments that
     hold several kinds; fields a function serving several kinds fills through a `void**`
     (FindOrBuildMemberGroup, ReadMeshTables); fields seen only through a local view type; a few
     whose stores and reads disagree; and fields no code reads. The casts to byte pointers left
     in the sources are the lists' link arithmetic, DMA packets, strings, memory copies and
     strided records, not fields reached by offset.
3. **The disc's data**, each format from the code that reads it ([DISC.md](DISC.md)). How the
   game finds its data is described, and a level's textures, objects, geometry, collision,
   animations and events, PAL's data, and since 2026-11-14 (#150) every level field's role
   where the code shows one and the sound banks, measured from the disc's bytes and the
   calls the game sends the IOP's sound driver. What every object class and event kind
   is in the game, from the code that loads and runs it, is in [OBJECTS.md](OBJECTS.md). Left:
   the roles the code does not show, the sound banks' fields only the driver uses; then
   OpenThievius's extractor, written from these readers.
4. **A 64-bit port** ([PORTING.md](PORTING.md)). The addresses the code keeps in integers are
   pointer-sized (`sptr`, `uptr`, #151). Left for the port itself: the script values' handles,
   the hardware layers (graphics, DMA, the IOP and its sound driver), and the structures'
   size checks, which assume 4-byte pointers.

## Decided

- **The assembly macros** (2026-11-11). `include/macro.inc` is the project's own: the label
  macros the listings use (`glabel`, `endlabel`, `alabel`, `jlabel`, `dlabel`, `enddlabel`, and
  `nonmatching`, which emits nothing), for GNU as. splat's generated copies are off
  (`generate_asm_macros_files: False` in `matching/config/splat/`). The toolchain's own 1999 assembler
  never reads them: `matching/tools/asm_func.py` writes the macros out for the functions a whole file
  includes.

## Open decisions

None at present.
