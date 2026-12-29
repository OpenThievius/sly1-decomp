# Names

Retail is stripped. Every name in this repository is ours, chosen from what the code does
(AGENTS.md, "Our own names and types"). This page says how names are given, written and
recorded, so that each is chosen once and can be checked.

## The names are the symbols

Every named function and global is defined, declared and called by its readable name in `src/`
and `include/`: that is the symbol the compiler writes and the linker sees. The evidence for each
name is kept with the matching build, which needs the original's address for every symbol
(below).

## What has no readable name, and why

Every global and every field has been read for a role, and none is named by its address or offset.
A field the code gives no role is called `reserved` or `unused`, with what is known of it
(`unusedProperty`), and `matching/config/unnamed.tsv` lists each word and method slot of that kind
with the reason `no reader` (written, loaded or defined but never read) and what was seen. The
table leaves out `u8 reserved` and `u8 reserved[N]`, the bytes between or after fields that no code
touches; the names that say what an unread field holds (`unusedRailLength`); the reserved bits and
words of the hardware's registers and the kernel's settings (`DmaChannel`, `SystemConfig`); and
`src/asm/`, whose records are our own. A type whose name holds a number
keeps it with the reason `kept: the number is a size or standard` (`Quad16`, `Mat4A`). Name one
when its role turns up, and take its row out.

## Where the evidence is

| File | What it is |
| --- | --- |
| `matching/config/names/` | the tables: one row per named symbol, with its address name, its readable name, and the evidence for the name. A function's row is in the table of the source file that holds it (`matching/config/names/game/script_value.tsv` for `src/game/script_value.cpp`), a global's in `matching/config/names/data.tsv` |
| `matching/include/names.h` | generated from the tables by `python3 matching/tools/names.py header`: one `#define` from each readable name to its address name, force-included by the matching build so that it compiles against the original's addresses |
| `matching/tools/names.py` | `header` writes `names.h`, moves each row to its table and sorts each table; `check` checks the rules, each row's table, and that `names.h` agrees with the tables; `apply` writes the readable names in declarations and definitions |

No name is read from symbol files or another decompilation: every name here is one we gave.
Comments that cite an address on purpose stay as they are. The near misses keep address file
names (`matching/nonmatching/`).

The functions and globals only PAL has are named the same way, with their rows in the table of
the file that defines them: a shared file, under `VERSION_EU`, or a whole file only PAL links
(`matching/config/names/eu/only/`). Where a PAL-only function is PAL's version of something US
does another way, its evidence says so. Only PAL's own data takes such a row: a datum PAL has as
a copy of a US global is written under the US global's name, its type laying it out per version
(`g_locationCaption.announcing`). Where PAL keeps a table of another kind in place of a US one
(text ids where US has records), the PAL table has its own name and its evidence names the US
table. matching/AGENTS.md has the rules `check` applies to these rows.

### Writing the readable name everywhere

`python3 matching/tools/names.py apply [--dry-run] [FILE ...]` rewrites the address name of every
named symbol to its readable name in the source and the headers (or in the files given):
definitions, prototypes, extern declarations, bodies, function-pointer initializers and `#define`
bodies. It leaves comments, string literals and `#include` and `#undef` lines alone. A name that
the file also uses as another identifier (a field read through `.` or `->`, or a type, field,
local or parameter declared with it) is reported and left alone in that file. Running it again
changes nothing.

## Types, fields and locals

Types, fields, parameters and locals are already ours, so they are renamed in place. The
header that holds a type is named after it in `snake_case` (`include/button_code.h` for
`ButtonCode`). A field line has no offset comment: the compiler lays the type out. Only a block of
the hardware's registers keeps its offsets (`include/dma_channel.h`), which the hardware fixes.

## How a name is written

| What | Style | Example |
| --- | --- | --- |
| a function | `PascalCase`, a verb first | `RegisterButtonCodes`, `AdvanceButtonCodes` |
| a global | `g_` and `camelCase` | `g_buttonCodes` |
| a type | `PascalCase`, a noun | `ButtonCode`, `PadRecord` |
| a field, a parameter, a local | `camelCase` | `length`, `pos`, `next` |
| a function-pointer type | the type it serves and `Fn` | `ButtonCodeFn` |
| a constant | `SCREAMING_SNAKE_CASE`, an enumerator of the type it is a value of, prefixed with that type's name | `PAUSE_MENU_PAGE_GAME_OVER`, `BUTTON_CODE_FLAG_INFINITE_CHARMS` |

A number with a meaning shown by the code (a menu page, a flag bit, an object's state) is written
as a named constant where the meaning is known: an `enum` named for what the values are, in the
header of the type or family they belong to (`include/pause_menu_page.h`,
`include/button_code.h`), each enumerator with a comment where its name does not say enough. The compiler gives
the same code for the enumerator as for the number. A value whose meaning is not known stays a
number.

No name takes a Hungarian prefix: no `p` for a pointer, `a` for an array, `c` for a count, `grf`
for flags, `f` for a flag. The original developers wrote their identifiers that way, so a
Hungarian name here would look like theirs. `python3 matching/tools/names.py check` rejects a prefix of that kind.

Names use American spelling, like the rest of the repository: `Color`, `Center`, `Gray`,
`Initializer`, `Normalize`, `Neighbor`, `Quantizer`, not `Colour`, `Centre`, `Grey`,
`Initialiser`, `Normalise`, `Neighbour`, `Quantiser`.

## Where a name comes from

A name says what the code is seen to do: what a function changes, what a type holds, how a field
is read and written. Its row in `matching/config/names/` gives that evidence in a sentence: the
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
behavior alone says so in its evidence (`[inference]`). The mark belongs in the evidence tables and
the docs; a comment in the source uses plain words ("probably"). This never extends to internal names:
nothing from the prototype, another decompilation or port, or memory of the original source's
symbols, types, fields or files.

One kind of name is retail's own: the type-name strings the C++ runtime's type information keeps
in `.rodata` (`9bad_alloc`, `13bad_exception`, `9exception`: a length, then the class's name).
GCC writes that string from the class's name, so a file that defines the class
holds retail's `.rodata` only under that name. Such a name is allowed only where retail's bytes
spell it and a source file needs it, and the mangled names that follow from it
(`_vt$9bad_alloc`, `__tf9bad_alloc`) go into the matching build's tables with it. It is read from
retail's data, never remembered, and it opens no door to any other name.

## Workflow

1. Give a family its names: its types and fields in place (they are ours), its functions and
   globals as rows in `matching/config/names/`, each with its evidence. A row may go in any
   table: `header` moves it to its own.
2. Run `python3 matching/tools/names.py header`, then write the readable names in the source
   (`python3 matching/tools/names.py apply`).
3. Check: `python3 matching/tools/names.py check` and `make check`.
