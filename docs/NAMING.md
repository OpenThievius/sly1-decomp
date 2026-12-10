# Names

Retail is stripped. Every name in this repository is ours, chosen from what the code does
(AGENTS.md, "Our own names and types"). This file says how names are given, written and
recorded, so each one is chosen once and can be checked.

## What keeps its address name

Every function and global keeps its address name: `func_XXXXXXXX` for code and `D_XXXXXXXX` for
data. The build, the symbol map and every tool read the address out of that name. It is what
declarations and definitions use, what `INCLUDE_ASM` names, and what the linker sees.

## What has no readable name, and why

Every global the sources use and every field has been read for a role (2026-11-14). The ones
the code gives no role keep their address or offset name, and `config/unnamed.tsv` lists each
with the reason: `role not shown` (used, but the code does not say what it is; the third column
says what was seen), `no reader` (written or defined but never read), `value only` (a constant
whose only role is its value). Name one when its role turns up, and take its row out.

## Readable names sit on top, as macros

| File | What it is |
| --- | --- |
| `config/names/` | the tables: one row per named symbol, with the symbol, its name, and the evidence for the name. A function's row is in the table of the source file that holds it (`config/names/game/value.tsv` for `src/game/value.cpp`), a global's in `config/names/data.tsv` |
| `include/names.h` | generated from the tables by `tools/names.py header`: `#define RegisterButtonCodes func_0016F588` for each row |
| `tools/names.py` | `header` writes `names.h`, moves each row to its table and sorts each table; `check` checks the rules, each row's table, and that `names.h` agrees with the tables; `apply` writes the readable names in declarations and definitions |
| `tools/symbols.py` | the shared helper: a name to its address name and back, for the tools that read source text |

Function bodies, declarations, prototypes and definitions may all use the readable name. The
preprocessor turns it back into the address name, so the objects are byte for byte the same either
way. A source may mix the two while a family is being named. The tools find a symbol under either
name: `tools/symbols.py` reads the tables once and maps a name to its address name and back
(`canonical`, `readable`, `normalize`, `find_definition`). `matching/tools/check.py`, `permute.py`,
`permuter_setup.py`, `permute_night.py` and `regdiff.py` take either name as FUNC, and `todo.py`,
`decls.py`, `version_check.py` and `version_src.py` read a definition written either way. No
name is read from symbol files or another decompilation. Every name here is a name we gave.

Three things keep the address name always. The markers `INCLUDE_ASM`, `ASM_FUNC`, `LINKER_REMNANT`,
`LINKER_REMNANT_AFTER_INIT`, `INCLUDE_RODATA` and `INCLUDE_DATA` name the disassembly file they
include, and the build checks them against `layout/us/original_asm.tsv`. Comments that cite an
address on purpose stay as they are. File names (`matching/src/eu/.../func_00142F10.cpp`,
`matching/nonmatching/func_X.cpp`) stay address names too.

The functions only PAL has (`func_eu_XXXXXXXX`, matching/docs/VERSIONS.md) are named the same way. Their
row is in the table of the shared file their own definition under `matching/src/eu/` is built in
(`func_eu_0015DF58`, defined in `matching/src/eu/game/font/`, in `config/names/game/font.tsv`), or,
for one with no definition of its own, in the table of the file that holds the closest function
before it that both versions have. `check` requires the symbol to be a row of `matching/config/eu/map.tsv`
without a US name, and the name follows every other rule (one symbol per name, no Hungarian
prefix). `header` writes its macro into `include/names.h` with the others, and `apply` writes
the readable name in the definitions under `matching/src/eu/`, whose file names stay address
names. Where a PAL-only function is PAL's version of something US does another way, its evidence
says so. The leftovers of stripped functions (`remnant` in `layout/us/original_asm.tsv` and
`matching/config/eu/original_asm.tsv`) have no role and keep their address names, in both versions.

The globals only PAL has (`D_eu_XXXXXXXX`, matching/docs/VERSIONS.md) are named the same way too, in
`config/names/data.tsv` with the other globals (`D_eu_00263710` is `g_languageIndex`). `check` requires
the version in the symbol to be one paired with US (`matching/config/<version>/map.tsv`), and the name follows
every rule of a global. Only PAL's own data takes such a row: a datum PAL has as a copy of a US
global is written under the US global's name (or as a field of a PAL view of a US object,
`((PalCopiedTextCaption*)&g_copiedTextCaption)->announce`), and where the tools do not pair its PAL
address, `matching/config/eu/data_map.tsv` pairs it by hand (matching/docs/VERSIONS.md). Where PAL keeps a table of
another kind in place of a US one (text ids where US has records), the PAL table has its own name
and its evidence names the US table. A PAL global written but never read keeps its address name and
its `config/unnamed.tsv` row (`D_eu_00263624`).

### Writing the readable name everywhere

`python3 tools/names.py apply [--dry-run] [FILE ...]` rewrites the address name of every named
symbol to its readable name in `src/`, `matching/nonmatching/` and `include/` (or in the files given):
definitions, prototypes, extern declarations, bodies, function-pointer initializers and `#define`
bodies. It leaves markers, comments, string literals, `#include` and `#undef` lines and `names.h`
alone. It changes a file only from the first `#include` that brings in `names.h` (usually
`common.h`), since a readable name used before that would declare a new function; the files and
the names it kept are in its report. A name that the file also uses as another identifier (a field
read through `.` or `->`, or a type, field, local or parameter declared with it) is reported and
left alone in that file, because the macro would rewrite that identifier too. Running it again
changes nothing. After it, run the full build (`MATCH`), `matching/tools/version_check.py` and
`tools/names.py check`.

## Types, fields and locals

Types, fields, parameters and locals are already ours, so they are renamed in place. The
header that holds a type is named after it in `snake_case` (`include/button_code.h` for
`ButtonCode`). Until a family is named, its header and types keep their ids: `cNN`, `tXXXX`,
`vXXXX`, `sXXXXXX`, `gXXXXXX` and `rXXXXXX` (docs/ROADMAP.md, item 6). Every field line keeps its
`// 0xNNN` offset comment.

## How a name is written

| What | Style | Example |
| --- | --- | --- |
| a function | `PascalCase`, a verb first | `RegisterButtonCodes`, `AdvanceButtonCodes` |
| a global | `g_` and `camelCase` | `g_buttonCodes` |
| a type | `PascalCase`, a noun | `ButtonCode`, `ButtonCodeSlot` |
| a field, a parameter, a local | `camelCase` | `length`, `pos`, `next` |
| a function-pointer type | the type it serves and `Fn` | `ButtonCodeFn` |
| a constant | `SCREAMING_SNAKE_CASE`, an enumerator of the type it is a value of, prefixed with that type's name | `PAUSE_MENU_PAGE_GAME_OVER`, `BUTTON_CODE_FLAG_INFINITE_CHARMS` |

A number with a meaning shown by the code (a menu page, a flag bit, an object's state) is written
as a named constant where the meaning is known: an `enum` named for what the values are, in the
header of the type or family they belong to (`include/pause_menu_page.h`,
`include/button_code.h`), each enumerator with the evidence for its meaning. The compiler gives
the same code for the enumerator as for the number. A value whose meaning is not known stays a
number.

No name takes a Hungarian prefix: no `p` for a pointer, `a` for an array, `c` for a count, `grf`
for flags, `f` for a flag. The original developers wrote their identifiers that way, so a
Hungarian name here would look like theirs. `tools/names.py check` rejects a prefix of that kind.

Names use American spelling, like the rest of the repository: `Color`, `Center`, `Gray`,
`Initializer`, `Normalize`, `Neighbor`, `Quantizer`, not `Colour`, `Centre`, `Grey`,
`Initialiser`, `Normalise`, `Neighbour`, `Quantiser`.

## Where a name comes from

A name says what the code is seen to do: what a function changes, what a type holds, how a field
is read and written. Its row in `config/names/` gives that evidence in a sentence: the
functions that read and write it, the values it takes, what calls it.

Never take an internal name from memory of the original game's source, its prototype, another
decompilation or a port of it, whether it is a symbol, a type, a field or a file name. That holds
even when the name seems obviously right. If such a name comes to mind before the evidence does,
choose another word from the code. A name that only restates the address (`Fn16F588`) is better
than one remembered. Reviewers, human and agent, check new names against this before they land.

Names of the game's public content are allowed: its characters, items, levels, moves and modes,
as players know them from the game, its manual or guides (`ClockwerkBoss`, `LuckyCharmPickup`,
`ClueBottle`, `Vault`). Such a name is used only for what the code is shown to be, and its
evidence ties the code to it: what the code does, and where retail shows it (a string such as a
level's title, a debug code, a call such as `MarkBossBeaten`'s episode). A name inferred from
behavior alone says so in its evidence (`[inference]`). This never extends to internal names:
nothing from the prototype, another decompilation or port, or memory of the original source's
symbols, types, fields or files.

One kind of name is retail's own: the type-name strings the C++ runtime's type information keeps
in `.rodata` (`9bad_alloc`, `13bad_exception`, `9exception`: a length, then the class's name).
GCC writes that string from the class's name, so a whole file that defines the class (a proved
file, layout/us/files.tsv) can only match retail's `.rodata` under that name. Such a name is
allowed only where retail's bytes spell it and a proved file needs it, and the mangled names
that follow from it (`_vt$9bad_alloc`, `__tf9bad_alloc`) go into `layout/us/libcalls.tsv` with
it. It is read from retail's data, never remembered, and it opens no door to any other name.

## Workflow

1. Give a family its names: its types and fields in place (they are ours), its functions and
   globals as rows in `config/names/`, each with its evidence. A row may go in any table:
   `header` moves it to its own.
2. Run `python3 tools/names.py header`, then use the readable names (in bodies, or everywhere with
   `python3 tools/names.py apply`).
3. Check that nothing changed: `tools/names.py check`, the full build (`MATCH`) and
   `matching/tools/version_check.py` (the same counts), and `tests/check_repository.py`.
