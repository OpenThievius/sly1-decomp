# Roadmap

Where the project stands and what is left. Everything is derived by this project from the retail
executable: no code, names, maps or splits are taken from other projects or from the prototype
([PROTOTYPE.md](../matching/docs/PROTOTYPE.md)).

## Done

- **The game builds from the repository.** `make` builds the NTSC-U executable and
  `make VERSION=eu` the PAL one, from the source and your compiler alone, with no disc
  ([BUILDING.md](BUILDING.md)). Both boot and play in PCSX2 with their discs.
- **Every function is source.** Every function of both versions is C or C++ in `src/`, but the
  ones retail wrote in assembly, which `src/asm/` replaces, and the linker's leftovers of
  stripped functions, which the build leaves out. PAL's own functions and data are written in the
  shared files under `VERSION_EU`.
- **The VU microprograms are our own** (`src/vu/`, [VU_MICROCODE.md](VU_MICROCODE.md)).
- **Source files.** The code and data are split into 198 source files named by role, linked in
  the order `link/us.txt` and `link/eu.txt` list.
- **Declarations** agree with their functions' definitions in parameters and return type, so
  the source links with a normal linker.
- **Names.** Every function and global the source defines goes by a readable name, its real
  symbol ([NAMING.md](NAMING.md)). Every global and field the source uses has been read for a role, the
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
   - 33 globals still without a role name, each with its reason in `matching/config/unnamed.tsv`: 26 never
     read and 7 whose role the code does not show (the descriptors and property lists of
     classes 0x2B, 0x4F and 0x85, and a disc word nothing writes);
   - 59 fields still named by offset, 32 of `include/` and 27 of the sources' local types,
     listed the same way: 56 never read and 3 whose role the code does not show;
   - 371 types still defined locally in a source file (268 in game code, 100 in the libraries,
     3 in the assembly and PAL's code), down from 779. Every file has been reviewed: each kept
     type is used by its file alone, or is a view whose shared form changes the code (a stack
     slot, a copy width, a store's alignment), and its comment says which;
   - 29 fields of `include/` still typed `void*`, down from 54, each with a comment saying why:
     11 method slots that are 0 in every table and never called; generic lists, callback
     contexts and arguments whose kind the function or a tag chooses (`ObjectList`,
     `ListLink`, `ObjectCallback`, `QueuedCall`, `ScriptValue::p`, `ScriptBoundMethod::self`,
     `HitRequest::context`, `CameraControllerEntry::arg`, `MeshFeature::any`,
     `UnalignedPointer::value`); the library's callback arguments and handler type words; the
     class descriptors' parent, whose two kinds a brace initializer cannot share; a table of zero
     words nothing reads; and code addresses nothing dereferences.
2. **The disc's data.** Left: the roles the code does not show, and the sound banks' fields only
   the IOP's sound driver uses. Then OpenThievius's extractor, written from these formats.
3. **A 64-bit port** ([PORTING.md](PORTING.md)). Left for the port itself: the script values'
   handles, the hardware layers (graphics, DMA, the IOP and its sound driver), and the
   structures' size checks, which assume 4-byte pointers.

The matching build's progress is in [matching/README.md](../matching/README.md).

## Open decisions

None at present.
