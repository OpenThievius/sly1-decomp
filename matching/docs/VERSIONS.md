# The versions

| Key | Disc | Executable | Disc date | Role |
|---|---|---|---|---|
| `us` | NTSC-U v1.00 | `SCUS_971.98` | 2002-08-24 | primary target |
| `eu` | PAL v1.00, *Sly Raccoon* (En, Fr, De, Es, It) | `SCES_509.17` | 2002-11-27 | second target |
| `may19` | E3 build 5-19D, prototype | `SCUS_971.98` | 2002-05-19 | recognized only: nothing is taken from it ([PROTOTYPE.md](../../docs/PROTOTYPE.md)) |

Every checksum is in [`config/versions.json`](../../config/versions.json). The US
target is primary because it is the original release.

## The executables

Both retail executables are ELF32 MIPS (`0x20924001`: noreorder, eabi64, 5900, mips3) with
entry point `0x100008`. Their main sections:

| Section | US address | US size | PAL address | PAL size |
|---|---|---:|---|---:|
| `.text` | `0x100000` | `0x111E0C` | `0x100000` | `0x1132CC` |
| `.vutext` | `0x211E10` | `0x5550` | `0x2132D0` | `0x5550` |
| `.rodata` | `0x217380` | `0x391BB` | `0x218880` | `0x38FDB` |
| `.data` | `0x250580` | `0x2AC34` | `0x251880` | `0x330F4` |
| `.gcc_except_table` | `0x27B200` | `0x94` | `0x284980` | `0x94` |
| `.sbss` | `0x27B300` | `0x2C` | `0x284A80` | `0x2C` |
| `.bss` | `0x27B380` | `0x3B1304` | `0x284B00` | `0x3B1304` |

Each also has 13 `.DVP.overlay..*` sections (VU microcode), `.reginfo`, a
`.stack` and the `.DVP.ovlytab` tables. Both are stripped: no symbols and no
debug information, so every name in this project is our own.

Notes:

- PAL's `.text` is 0x14C0 bytes longer than US's, so PAL needs its own map.
  Code that is the same is one source, checked against both.
- The function tables list 4,807 functions in US's `.text` and 4,832 in PAL's
  (`layout/<version>/functions.tsv`, `matching/tools/inventory.py`).

## PAL's own C

Every function has one C source, its file in `src/`, checked against both versions
(`matching/tools/version_check.py`, `matching/config/eu/c_status.tsv`). PAL's unit for a file is
the file with `#define VERSION_EU 1` before it (`tools/version_units.py`, which
`matching/tools/version_src.py` writes the units with), built with the file's flags: PAL never
builds a function with options or a context its object did not have. Where PAL's bytes differ and
one text cannot give both, the file says so under `VERSION_EU`, at the smallest unit that holds
the difference:

1. **A type.** A struct PAL lays out differently has `#ifdef VERSION_EU` fields in its header, the
   `#else` branch US's text unchanged, so that one body builds each version's offsets
   (`ScreenElement`, `BinocucomScreen`, `PortraitArc` in include/screen_element.h; PAL's fourth
   word of `TextBoxLayout`). A PAL view of a US type (a `Pal` struct of the older form below) goes
   once no definition reads it. PAL's own types that view no US type (`PalTextReader`,
   `PalTextLines`) stay.
2. **A constant.** A value that differs gets one name, defined per version: at the top of the file
   (`ARC_POINT_COUNT`, `ARC_RADIUS` in portrait_arc.cpp), or in the header that owns the quantity
   (PAL's screen, 468.6 units and 256 lines a field, in include/screen_to_gs.h: `SCREEN_HEIGHT`,
   `SCREEN_CENTER_Y`, `GS_FIELD_TOP`, `GS_LINES_PER_UNIT`, `GS_FIELD_HEIGHT`,
   `SCREEN_TO_PROJECTION_Y`). A constant moves into a header only where every function that reads
   it in PAL's units already builds PAL's value (it is a PAL definition, or the use is under
   `VERSION_EU`), which `matching/tools/verify.py --version eu` proves; and while files move in
   parallel, only the change that owns the header in the migration plan moves one there: anyone
   else defines it at the top of their own file. A literal becomes an expression of such a name
   (`LENS_BOTTOM_Y`, `SCREEN_HEIGHT - 212.0f`, in binocucom.cpp) only where each version's value
   folds to exactly the literal's float; an EXACT in both versions proves it.
3. **A few lines.** `#ifdef VERSION_EU` / `#else` / `#endif` inside the body, around whole
   statements (a loop, an `if` with its block), PAL's lines first: SetupBinocucomScreen's compass
   loop, SetArcTarget's call. A statement that differs between the versions the same way at many
   sites may instead be a function-like macro defined once per version, which expands to exactly
   that version's statement (iop_commands.cpp's `PRINT_IOP_DEBUG`: PAL prints only while its debug
   prints are on): never a loop, a block or a `do`-`while`, and no `else` may follow a use, since
   the unbraced `if` of PAL's expansion would take it.
4. **A whole function.** Where the two differ throughout (other locals, other calls every few
   lines): `#ifdef VERSION_EU`, PAL's definition, `#else`, US's, `#endif`. The comment saying what
   the function does stays above the conditional; PAL's comment, saying what differs, and the
   helpers only PAL's text uses go inside its branch, before it. PAL's text keeps its statements;
   a cast that the folded types make a cast to the expression's own type
   (`((PauseMenu*)&g_pauseMenuElement)->page`, `(CopiedTextCaption*)&g_copiedTextCaption`) is
   dropped as the text moves. The declarations of functions PAL's code calls that only PAL has go
   in one `VERSION_EU` block after the file's includes, once each: a function only PAL has is
   declared in its own file's header under `#ifdef VERSION_EU` (`tools/headers.py`) once that file
   defines it in the shared form, and until then (its definition still a file of `src/eu/`) by its
   callers, in that block. This is the one exception to "a file declares no other file's
   functions" (AGENTS.md), and such a declaration must agree with the definition, return and
   parameter types alike (a call passes what the definition takes, with a cast where PAL's code
   holds the value in another type); when the defining file moves to the shared form, its callers
   drop their own declaration and include its header.
5. **One version only.** A function or global only PAL has (`func_eu_X`, `D_eu_X`) is written
   under `#ifdef VERSION_EU` where PAL has it among the file's code, one only US has under
   `#ifndef VERSION_EU`. Where PAL's code still calls a function it lacks by its US name (the
   function that takes its place, `layout/eu/names.tsv`), the declaration stays outside the
   conditional. That works only from a file that does not define the replacement (other files'
   code, the method tables): in the defining file, PAL's code calls the replacement by its PAL
   name, since the build would rename both names to the same symbol (SetElementModeFollowingFade
   and InitPromptElement in screen_element.cpp).
6. **Another order.** Where PAL orders a run of functions differently, the run is written in each
   version's order: `#ifdef VERSION_EU`, PAL's run, `#else`, US's, `#endif`. GCC writes a
   function's literals as it compiles it, so PAL's `.rodata` follows its code only then. One run
   differs (three functions of pause_menu.cpp); until that file moves, its PAL definitions rely on
   the older form's reorder.

A version conditional tests the macro alone (`#ifdef VERSION_EU`, `#ifndef VERSION_EU`,
`#if defined(VERSION_EU)`, `#if !defined(VERSION_EU)`) on one line, with an optional `#else`;
a directive inside a `/* */` comment is none.
`version_units.active` reads each version's view of a file through them (the other version's lines
blanked, at the same offsets) and refuses `#elif` or a compound test; every tool finds a definition
in the view of the version it works on, the US build's tools in US's, PAL's unit and checks in
PAL's. The US build and `matching/tools/todo.py` see US's view only. The game's build of PAL
(`make VERSION=eu`, docs/BUILDING.md "The PAL version") builds every file PAL links as PAL's
unit, whether or not its text names `VERSION_EU` (a type or a constant of a header may differ),
and links them in PAL's layout; so do the matching build, the data check, `modern_check.py` and
`params.py --version eu`.

The older form, retired file by file, gives a function whose bytes differ a definition of its own:

    src/eu/<path of the shared file without .cpp>/<function>.cpp

holding that function alone, under its US name, with any declaration only it needs. It is built
in the shared file's unit, in place of the definition PAL's view holds. Both forms can be in one
unit, so files move one commit at a time while the rest keep building; a file moved has no folder
left under `src/eu/`. What the tools still do for the older form alone (the order of a run, the
place of a function only PAL has, a function PAL lacks) is described below.

The matching build of PAL (`matching/tools/verify.py --version eu`) links those units too, with
the whole files only PAL links, in PAL's retail layout with what is left of PAL's disassembly,
and prints `MATCH` with the number of functions from C (matching/tools/rebuild.py,
`VersionDisassembly`). Each unit is compiled with `SLY1_MATCHING=eu`: its assembly markers
include PAL's own functions, which matching/tools/asm_func.py writes to `matching/build/eu/asm_func/`
from PAL's listing under the marker's name, with every function and global the listing names
written by its US name (or as `func_eu_XXXXXXXX`, `D_eu_XXXXXXXX` where US has none), so that the
object is renamed to PAL's addresses like the rest of the unit. A marker whose function PAL does
not have (no row of `layout/eu/map.tsv` pairs it) is left out. A linker's leftover only PAL has
(`matching/config/eu/original_asm.tsv`) may be written in the shared file, where PAL has it,
under `#ifdef VERSION_EU` (`LINKER_REMNANT(func_eu_00138840);` after PAL's own
ReadBufferedWideString in buffered_stream.cpp); each one not yet written so gets a
`LINKER_REMNANT` where PAL's own functions go (`tools/version_units.py`, `unit_text`), after the
function both versions have before it. The sections PAL starts further on than their object asks
are in `matching/config/eu/link_align.tsv`.

    python3 matching/tools/check.py src/game/binocucom.cpp DrawBinocucomScreen --version eu   # in PAL's unit
    python3 matching/tools/check.py src/game/game_clock.cpp AdvanceGameClock --version eu    # one text, its constants per version
    python3 matching/tools/version_check.py      # c_status.tsv notes PAL's own text `version-specific`

`check.py` builds any file it is given in PAL's unit of the file that holds the function (a
worker's copy, a near miss: `version_units.candidate_text`), and so do `permute.py`, `tsearch.py`
and `sitesearch.py --eu` with their candidates.

`version-specific` marks a function whose definition holds a line of a version conditional
(`version_units.own_inline`), or that still has a definition file of its own; a function whose
one text builds both versions (its types and constants defined per version) has no note.

What makes PAL differ, from the first `differs` rows read one by one:

- **50 Hz.** Times and rates: func_00142F10 clamps the frame step to 1/50 to 1/25 of a second,
  where US has 1/60 to 1/30.
- **Field offsets.** Some objects are laid out differently (a field at 0x590 where US has it at
  0x304): the type's header lays it out per version.
- **Unsigned bytes.** PAL's string and character functions read `u8` where US reads `s8`.
  Where that changes a function's type, not only its body, the shared file declares the type
  for both: `#ifdef VERSION_EU` / `typedef u8 GlyphChar;` / `#else` / `typedef s8 ...` / `#endif`
  (src/game/screen_element.cpp, func_001AEA08). A struct whose layout differs is declared the same way:
  `MovieStream` (src/game/movie_player.cpp) is a word longer in PAL, which the static initializer
  GCC generates for that file needs.
- **Other calls and arguments.** A call to a function only PAL has, or one more argument.

PAL's data is checked the same way (`matching/tools/data_check.py`, run by `matching/tools/version_check.py`,
`matching/config/eu/c_data_status.tsv`). Each global of `matching/config/us/c_data.tsv` is built (a whole file's
section, which is one row) and its bytes, with every relocated word resolved to the PAL address of
its target, are compared with PAL's retail bytes at the global's PAL address. A row is `match`,
`differs` or `absent` (`.bss`, which no file holds, or no PAL address). Nothing is masked: a table
whose pointers reach something PAL does not have, or whose bytes PAL changed, is `differs`; the
row's note says where the bytes first differ and what the words that differ are (text, pointers,
other data). Today every row matches but the 26 `absent` ones, all `.bss`.

PAL's data is credited as US's is: on `MATCH`, `matching/tools/verify.py --version eu` writes the
globals PAL's build links from C, under their PAL names and addresses
(`matching/config/eu/c_data.tsv`, PAL's own `D_eu_` sections among them), and the padding between
them by the US rule (matching/tools/padding.py, `matching/config/eu/padding.tsv`).
`matching/tools/progress.py` counts those, the `.vutext` microprograms and the padding as complete
data: all 464,563 bytes of PAL's data.

### PAL's own data

The class descriptors (`D_00217380`, one row for the whole of src/game/class_descriptors.cpp) match
through two tables written per version under `VERSION_EU`: `g_buttonHintElementMethods`, whose
slot 8 holds PAL's `SetScreenElementWideText` (func_eu_001AB2B0; US's `SetCaptionTextAndSize` is
absent from PAL, as is `SetScreenElementText`, which the pairing already sends to the same
function), and `g_promptElementMethods`, whose slot 16 holds the generic `SetScreenElementMode`
where US has `SetElementModeRebuildingText`.

A global PAL holds differently (another value, a string id where US has a pointer, a table with
other rows) is written the way a function is: its whole definition under `#ifdef VERSION_EU` with
US's under `#else` (`g_binocucomCompassPoints`, PAL's string ids; `g_characterFormat`, four bytes
in PAL), or one per-version name for the value that differs (`g_binocucomBottomEdgeParabola`'s
`LENS_BOTTOM_Y`). In the older form it has a definition file of its own:

    src/eu/<path of the shared file without .cpp>/D_XXXXXXXX.cpp

holding that one definition, from its type to its `;`, under its US address name (the shared file
may write the readable name, `config/names/`; the definition is found under either). Either way its
type is the US definition's and its initial values are what PAL's bytes show, as a US global's are
what retail's show: PAL's string ids are `(const char*)0x47`, a word PAL fills where US has a zero
is written there, and where PAL's table has one more row than US's the extra row's words are
written into the globals that follow (the declarations stay US's). A comment says what differs. No
global, padding or type is invented for PAL: every size and value comes from PAL's code and labels.

`version_units.unit_text` puts a definition file in the shared file's unit in place of the shared
definition (`version_units.data_span` finds the definition: a top-level statement, never an
`extern`), so a PAL unit holds its functions and its globals together. The data check builds
PAL's unit of every file, whole as the US build builds it (`layout/us/files.tsv`), as PAL's build
does.
So PAL's rodata is what PAL's own functions and globals make: the string literals and the jump
tables of a function PAL defines itself are PAL's, and a row of such a file can match for the
first time (six did). The comparison is the same as ever: PAL's bytes at the PAL address, every
pointer translated through the same placement, never masked. The shared C stays EXACT in US and
the US build never sees PAL's code.

    python3 matching/tools/version_src.py data      # the globals PAL defines itself, with their files
    python3 matching/tools/data_check.py            # (through matching/tools/version_check.py) c_data_status.tsv
    python3 matching/tools/data_check.py --check    # a definition's file names a global its shared file defines

Data only PAL has (`D_eu_XXXXXXXX`) has no row of its own in `c_data_status.tsv`, which lists US's
globals; it counts as part of the whole file's section it lies in. It is written under
`#ifdef VERSION_EU` where PAL has it: after the US global just before it (in the older form, in
that global's PAL definition file: the pause menu's choice text ids after `g_pauseMenuPages`,
`g_fontEscapeWideKeys` after `g_fontEscapeKeys`, the text tables after `g_wheelAttachRamp` in
world.cpp), before a file's first global, or where US has globals PAL lacks
(`g_systemLanguageCodes`, where US has its level names).

Where PAL lays a type out differently, the shared header says so under `#ifdef VERSION_EU`, its
`#else` branch being US's text unchanged (`include/screen_element.h`: PAL's elements keep 16-bit
text and a line record, 0x310 bytes more; `include/level_info.h`, `include/level_entry.h`,
`include/identity_key.h`: PAL's five keys per level, one per language; `include/key_record.h`:
PAL's choice sounds are key record ids). A shared definition then builds PAL's size in PAL's unit
by itself, and `matching/tools/data_check.py` records the size PAL's C builds: a whole file's section counts
at PAL's size when every byte of it matches (`screen_element_set.cpp`'s `.data`, 66,272 bytes against
US's 32,696; `global_tables.cpp`'s `.rodata`, 20,832 against 15,936), and `matching/tools/padding.py`
credits the padding after it at that size. What US has and PAL lacks (a string, a global, a
function whose data PAL lacks too) is left out of PAL's unit with `#ifndef VERSION_EU` in the
shared file, with a comment saying what PAL has instead: `SetElementModeRebuildingText` and three
other screen element functions, the level names, the pause menu's label tables,
`g_defaultHideoutChoiceSound`. Any other function PAL lacks (no row of `layout/eu/map.tsv` pairs
it) that PAL's view still holds is left out by `version_units.unit_text` itself: a class's method
entirely, a free function as its declaration, since PAL's code may still call by its US name the
function that takes its place (ReadTextCharAnyWidth for ReadTextChar, which `layout/eu/names.tsv`
gives the US name's PAL address). A file moved to the convention writes these under `#ifndef
VERSION_EU` itself (rule 5 above), so the tool leaves them alone.

For the older form, PAL's code decides the order of a unit's functions where it differs from US's
(`version_units.unit_text`): a run of definitions PAL replaces, with only comments between them,
is built in the order of their PAL addresses, and a function only PAL has goes right after the
function PAL puts before it (in PAL's view: inside the `VERSION_EU` branch of that function when
the file writes it so). GCC writes a function's literals as it compiles it, so PAL's `.rodata`
comes out in PAL's order only then (screen_element.cpp, pause_menu.cpp). A shared file declares
what such a function needs before it (a macro, an inline helper) or the PAL file declares it
itself. A file written to the convention puts each function where PAL has it, and none of this
applies.

Every row of `matching/config/eu/c_data_status.tsv` with bytes in PAL matches (255, the two
sections of the library only PAL links among them: its `.rodata`, 76 bytes at 0x251270, and its
`.data`, 40 bytes at 0x284638, "Files only one version links" below; the 26 others are `.bss`), and
with the padding between them they cover all of PAL's data. `matching/tools/data_check.py --check` fails
when two matching rows overlap: a section PAL's unit builds larger than PAL's compares into the next
file's bytes and counts them twice (it caught pad_input.cpp's timer, one word followed by padding,
and commentary_best_time.cpp, whose PAL .data is `g_emptyText` where US has the best-time buffer).
game_progress.cpp's `.data` begins in PAL with the languages it offers (`g_languageIds`,
`g_languageCount`, 0x2636D8) before `g_saveData`, written in a `VERSION_EU` branch: a whole file's
section starts that many bytes before its first US global (`matching/tools/data_check.py`, `section_lead`).
The MPEG library's version string ends mpeg_demultiplexer.cpp's `.data`, and the decoder's starts
on 64 bytes with its quantizer matrices: the 24 zero bytes after the string in PAL (0x284728) are
the linker's alignment, which US, where the string ends on a 64-byte boundary, does not need.

Where a global is in PAL comes from the translation of its US address (`matching/tools/check.py`,
`Resolver`), which pairs, in this order of evidence:

- the addresses paired code names (the same operand of the same instruction in two paired
  functions);
- the start of each section both executables have (`.rodata`, `.data`, `.gcc_except_table`, `.sbss`,
  `.bss`, `.vutext`), from their section headers: PAL's sections grew by different amounts, and a
  datum at a section's start is exactly at its start;
- for a datum with no pair of its own (`Resolver.place`): the start that the paired addresses
  inside it imply, when there are at least two and every one implies the same; otherwise the
  nearest pair below it plus the same offset, when that stays short of the next one. What lies
  between that pair and the datum may have changed size in PAL (a string, a table), which the
  addresses inside the datum do not suffer from.

A pointer into another global the check has placed is resolved through its placement. A whole
file's section (`layout/us/files.tsv`) could also hold labels the file includes from the
disassembly (`INCLUDE_DATA`, `INCLUDE_RODATA`, include/asm_func.h); they would be compared as
US's bytes against PAL's, like the C's own bytes. No file includes any today.

Code and data only PAL has are named `func_eu_XXXXXXXX` and `D_eu_XXXXXXXX`, and reach that PAL
address alone (`matching/tools/check.py`); a `D_eu_` global with a role has a readable name in
`config/names/data.tsv` (docs/NAMING.md; `D_eu_00263710` is `g_languageIndex`). A datum both
versions have is written under its US name in PAL's code too, its type laying it out per version
(`g_binocucomScreen.state`, `g_copiedTextCaption.announce`). Where the tools cannot pair its PAL
address with the US one (no paired
code names both, or it moved against the pairs around it), `matching/config/eu/data_map.tsv` pairs it by
hand: the US address name, the PAL address and the evidence that the two are one datum (the same
bytes, read by the same code). `matching/tools/check.py` adds those pairs to the ones the code gives and
lets them outrank them, so the bytes around a hand pair are placed from it as well.

A function only PAL has (a `layout/eu/map.tsv` row with `-` as its US name) is written under
`#ifdef VERSION_EU` in the shared file whose code it sits among (the file of the closest function
before it that both versions have), where PAL has it: SetTextLayoutVerticalPlacement
(func_eu_001374E0) at the end of binocucom.cpp, after the inline setters g++ writes out there. In
the older form it is `src/eu/<shared file>/func_eu_XXXXXXXX.cpp`, put after the function PAL has
before it, or at the end of the unit. `c_status.tsv` has a row for it under that name, noted
`only in PAL`.

A function only PAL has can still be a US function's counterpart that the position pairing missed, because
PAL's own changes (fields moved for its wide text, an extra call) changed its bytes too much.
`matching/tools/inventory.py` has a last step for these (`similar` in `layout/eu/map.tsv`): the unpaired PAL
functions between the PAL copies of a US function's paired neighbors are scored by instruction
similarity and shared callees, and a clear one-to-one match is paired. Such a counterpart is
PAL's own text of the US function, written as any other (PAL's func_eu_001AD800, 780 bytes, is US
DrawSlidingGlyphElement, func_001ACAA8, 760 bytes, with the fields 0x310 further on and
func_eu_001374E0 called on the frame's layout). A function the step still leaves unpaired and that
PAL has no counterpart for stays `func_eu_`.

One gap of the tools, found on 2026-11-08: `version_src.py todo` lists game code only, so the
library functions only PAL has are found from `layout/eu/map.tsv`. A function only PAL has whose
bytes are one of US's original-assembly functions (func_001F7738, US func_00201720's routine linked
a second time) is classified as that by matching/tools/classify_asm.py, as US's is.

    python3 matching/tools/version_src.py todo      # the functions only PAL has, not yet defined: size, tags, file
    python3 matching/tools/check.py src/game/binocucom.cpp func_eu_001374E0 --version eu

A definition counts only when it is EXACT in PAL, and the shared C stays EXACT in US.

### Files only one version links

Where a version links a whole object the other does not (a library the other's linker never
pulled in), the object is a source file of its own, not definitions spread over a shared file's
unit:

    src/<version>/only/<path>.c (or .cpp)

It is listed in `matching/config/<version>/files_only.tsv` with its sections' addresses in that version,
as `layout/us/files.tsv` lists a US file (file, `.text` start and end, `.rodata`, `.data`, `.bss`,
`.gcc_except_table`), and has its own `config/cflags.tsv` row. Its functions and globals are the
version's own (`func_eu_XXXXXXXX`, `D_eu_XXXXXXXX`). The folder `only` is no shared file's folder
(src/ has no `only/`), so `version_units.overrides()` leaves it out; the US build never sees it
(`versions.sources()` leaves out all of `src/<version>/`). The tools treat it as a whole file of that
version:

- `matching/tools/check.py FILE FUNC` and `matching/tools/version_check.py` build it as its own unit
  (`version_src.only_unit`: `VERSION_EU` defined, the markers left out) and check its functions at
  their PAL addresses; their rows of `c_status.tsv` are noted `only in PAL`;
- `matching/tools/data_check.py` builds it whole and compares each section the table gives with PAL's bytes
  at its address, as one row of `c_data_status.tsv` named by the section's start
  (`D_eu_00251270`); `matching/tools/progress.py` counts the rows that match, and `matching/tools/padding.py` credits
  the padding next to them with the alignment of the object the data check keeps
  (`matching/build/eu/only/`);
- like a US whole file it accounts for its whole `.text` range: every PAL function of the range is
  defined, or marked (`LINKER_REMNANT`, `ASM_FUNC` as `matching/config/eu/original_asm.tsv` classifies it,
  `INCLUDE_ASM` while it is still to match), which `matching/tools/version_check.py --check` checks
  (`version_src.only_problems`); the markers name the functions by their PAL names (`func_eu_XXXXXXXX`) and
  include PAL's disassembly in the matching build. A file of PAL's own includes no labels from the disassembly:
  its data is its own C.

PAL has one: `src/eu/only/sdk/system_configuration.c`, between libm's copy_sign.c and
memory_card_client.cpp in every section, whose identification string reads `PsIIlibscf  2400`. Its
`.text` (0x20A730 to 0x20A8B8) holds ReadRomVersion, IsRomVersionRegionT and GetSystemLanguage,
then func_eu_0020A870, the leftover words (`insn; nop` pairs) of a function the linker stripped,
marked `LINKER_REMNANT`; its `.rodata` (0x251270, 76 bytes) the three strings ReadRomVersion
prints and opens and a table of the days of each month no PAL code reads; its `.data` (0x284638,
40 bytes) the identification string, which fills its 16 bytes with no terminator (only C accepts
that), a word no code reads, g_toolRomLanguage and g_romVersion. It is C built by the cc1 of
2.9-ee-991111, as Sony's other C libraries are: the code matches with it (and with its Linux build,
which the math library uses), not with the game's 2.95.3. Its three functions were defined in
memory_card_client.cpp's unit before (a function only PAL has after a `.c` file's last cannot be
built in that file's unit), which left its data uncounted.

    python3 matching/tools/check.py src/eu/only/sdk/system_configuration.c ReadRomVersion IsRomVersionRegionT GetSystemLanguage
