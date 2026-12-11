# Roadmap

Where the project stands and what is left. Everything is derived by this project from the retail
executable: no code, names, maps or splits are taken from other projects or from the prototype
([PROTOTYPE.md](PROTOTYPE.md)).

## Done

- **The game builds from the repository.** `make` builds the NTSC-U executable and
  `make VERSION=eu` the PAL one, from the source and your compiler alone, with no disc
  ([BUILDING.md](BUILDING.md)). Both boot and play in PCSX2 with their discs.
- **Every function is source.** Every function of both versions is C or C++ in `src/`, but the
  ones retail wrote in assembly, which `src/asm/` replaces, and the linker's leftovers of
  stripped functions, which the build leaves out. PAL's own functions and data are written in the
  shared files under `VERSION_EU` (the per-function files of `src/eu/` are being moved there).
- **The VU microprograms are our own** (`src/vu/`, [VU_MICROCODE.md](VU_MICROCODE.md)).
- **Source files.** The code and data are split into 198 source files named by role
  (`layout/us/files.tsv`).
- **Declarations** agree with their functions' definitions in parameters and return type, so
  the source links with a normal linker.
- **Names.** Every C function has a readable name, but the linker's leftovers, which have no role
  and keep their address names. 6,868 functions and globals are named in `config/names/`
  ([NAMING.md](NAMING.md)). Every global and field the source uses has been read for a role, the
  libraries' per-function views of an object are one type per object, and class-id and size
  names are replaced by role names.
- **The disc's data.** How the game finds its data, and the formats of a level's textures,
  objects, geometry, collision, animations and events, of the sound banks and of PAL's data, each
  from the code that reads it ([DISC.md](DISC.md)); what every object class and event kind is in
  the game ([OBJECTS.md](OBJECTS.md)).
- **Pointer-sized integers.** Where the code keeps an address in an integer, the integer is
  `sptr` or `uptr` ([PORTING.md](PORTING.md)).

## Next

1. **Names and types.** Left:
   - 59 globals still named by address, each with its reason in `config/unnamed.tsv`: 48 never
     read, 8 whose role the code does not show, 3 whose only role is their value;
   - 124 fields still named by offset, 67 of `include/` and 57 of the sources' local types,
     listed the same way: 92 never read, 31 whose role the code does not show, 1 whose only role
     is its value;
   - types still defined locally in a source file rather than shared in `include/`, in game code
     and in PAL's own definitions (`src/eu/`), among them views of a class kept for a stated
     reason;
   - fields of `include/` still typed `void*`: method slots; unions and generic arguments that
     hold several kinds; fields that a function serving several kinds fills through a `void**`
     (FindOrBuildMemberGroup, ReadMeshTables); fields seen only through a local view type; a few
     whose stores and reads disagree; and fields no code reads.
2. **The disc's data.** Left: the roles the code does not show, and the sound banks' fields only
   the IOP's sound driver uses. Then OpenThievius's extractor, written from these formats.
3. **A 64-bit port** ([PORTING.md](PORTING.md)). Left for the port itself: the script values'
   handles, the hardware layers (graphics, DMA, the IOP and its sound driver), and the
   structures' size checks, which assume 4-byte pointers.

## Open decisions

None at present.
