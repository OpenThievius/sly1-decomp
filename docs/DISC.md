# The retail disc

What the retail discs hold and where, measured by this project on both of them. It is the
starting point for the asset research in OpenThievius. Every format here is documented from
retail's own code, never from other projects or the prototype ([PROTOTYPE.md](../matching/docs/PROTOTYPE.md)).

## The file system

The ISO 9660 file system lists only what the console needs to boot:

| File | US sector | PAL sector | |
| --- | ---: | ---: | --- |
| `SYSTEM.CNF` | 275 | 277 | boot configuration |
| `SCUS_971.98` / `SCES_509.17` | 276 | 278 | the executable |
| `IOPRP243.IMG` | 1113 | 1134 | IOP replacement modules |
| `SIO2MAN`, `PADMAN`, `MCMAN`, `MCSERV`, `LIBSD`, `989SND` `.IRX` | 1237– | 1258– | IOP modules |
| `USBD.IRX`, `IOP.IRX` | | 1346, 1364 | PAL only |

The listed files end at sector 1401 on US and 1448 on PAL. Everything the
game loads besides them, levels, models, textures and sound, is **outside the
file system**: unlisted sectors from **12345** to the end of the disc, on both
versions (1,368,320 sectors on US, 1,427,648 on PAL). The first of them is a
VAG sound header.

## What is known about that data

- **No names.** The executable holds no file names for it: its only device
  strings are `cdrom0:`, the IOP modules and `ioprp243.img`. The data is found
  by sector, through records the executable holds (below).
- **The start sector is not a constant.** 12345 (`0x3039`) appears once in
  the code, as the increment of a random number generator in the libraries
  (NextRandom), so the base comes from the index or from data, not from an
  immediate.
- **Data only.** Measured over the whole data area: no MIPS function returns
  (`jr $ra`) at a rate above chance, where the executable's `.text` has about
  4,500 per MiB. Levels carry no code of their own: all the game's code is in the
  executable.

## How the game finds its data

There is no index on the disc. Every piece of data the game loads is named by a 32-byte
record in the executable's read-only data, in which the start sector and the size are
hidden with XOR:

| Words (u32) | |
| --- | --- |
| 0 ^ 5 | start sector |
| 1 ^ 7 | size in bytes; 0 means no entry |
| 2 ^ 6 | identifier: records are compared on it |
| 3, 4 | never read |

The records are grouped in tables (US names):

| Table | Entries | What | Format on the disc |
| --- | ---: | --- | --- |
| `g_levelDefinitions` | 46 × 0x2C | levels: record, level code (world × 0x100 + level), name, goal flags | LZ-compressed |
| `g_logoMovieKey` | 17 × 0x20 | videos | MPEG program streams |
| `g_soundBankKeys` | 7 × 0x20 | sound banks, loaded by the IOP sound driver | see Sound banks |
| `g_levelBonuses` | 33 × 0x2C | music, by level code | VAG |
| `g_carmelitaBarkKeys`, `g_hideoutEpisodeLines` (from its second record) | 7, 6 × 0x20 | sounds | VAG |
| `g_memoryCardIconKey` | 1 | a file copied to the memory card | |

PAL has the same scheme in its own tables (see PAL).

A level's goal flags (0, 2 or 0xE) say which goals it offers, each kept done or not in
the bit of the same value in the level's save word, whose bit 0x1 says it has been
entered: 0x2 the level's treasure key, set when its key (class 0x59) is collected
(SetTreasureKeyState), 0x4 its vault (OpenVault) and 0x8 its Master Thief Sprint
(SetSprintCaptionState). The 28 levels that offer 0x2 are exactly the 28 whose object lists hold a
treasure key. These three functions and the entering of a level are the only writes to the save
word; no script property reaches it. The completion percentage and the unlocks count these bits
over every level that offers them (ComputeCompletionPercent, ComputeCompletedGoals).

Reading goes through the CD library's sector read (ReadDiscSectors), called by a blocking retry
wrapper (StartLowLevelDiscReadUntilAccepted). Levels are read by a ring-buffered stream (RefillBufferedStreamFromSectors) and decompressed
as they arrive (UnpackBufferedStream): LZSS over an 8 KiB window, a flag byte for eight items, a
reference of two bytes (13-bit position, 3-bit length + 3). Videos have their own
double-buffered stream (StartChunkRead). Sound banks are loaded by the sound driver from a
sector the game sends it. After the tray has been opened, the game checks the disc by the
CRC-32 of sector 1,368,303 (US).

These tables cover 60% of the unlisted sectors. The levels hold the rest of the records
(see Levels), bringing it to every sector but 13 empty ones.

## Levels

A level is one LZ-compressed file. Decompressed, it is read front to back by the
world's loader (LoadWorld, called from the level load, RunPendingWorldLoad) through a stream of
little-endian reads:

| Part | Format | Reader |
| --- | --- | --- |
| header | s32 size of the texture data at the end; u32 time stamp | ReadLevelFileHeader |
| flags | u8 debug-data flag (0 on retail); s16 sound bank (index into `g_soundBankKeys`); u32 count of debug blocks | LoadWorld, SkipDebugStrings |
| script entries | u32 entry count, u32 count of the script's names and u32 count of further debug blocks, then each entry's program: a chain of tagged nodes (a u8 tag, bit 7 set when another node follows, 0xFF for an empty chain; the payload the tag needs); see Scripts | LoadScriptEntryTable, ReadScriptList |
| world properties | s16 indices into the 1,179 property descriptors (`g_objectPropertyDescriptors`), ended by a negative one, each with its value | ReadPropertyRecords |
| commentary | an optional disc record, the level's commentary voice, and a string, the credits text the sprint caption shows with it; when empty, as on US, the level entry's own are used (InitSprintCaption) | ReadOptionalDiscFileKey, ReadStreamString |
| level music | a disc record of the level's music bank, loaded in the background; its sound 0 starts once every object has started | ReadOptionalDiscFileKey, LoadLevelMusic, StartLevelMusic |
| textures | palettes (CLUTs), images, materials and fonts, each counted by a u16 | LoadGraphics |
| objects | an s16 count, then per object its class, id and script entry and the class's own data; objects hold their children the same way | LoadChildObjects |
| texture data | at the next multiple of 16: CLUT colors and pixels, addressed by offset from the texture tables | ReadLevelImageData |

The texture data starts at the multiple of 16 after the objects; the file ends with 26 to
747 bytes, a copy of the bytes 0x1FFF before them, that the game never reads. When the same
level is loaded again from the disc, its texture data is still in memory and the stream stops
before it (ReadLevelFileHeader); only a level read from a file or from memory compares the time
stamp to decide this. Every byte of every US level is read by retail's loaders (see Objects).

The debug-data flag, when set, makes the loaders read and skip blocks the game never uses:
count − 1 length-prefixed blocks after the flags (SkipDebugStrings), three per script entry and
the two counts' worth after the script entries (LoadScriptEntryTable), and five u16 per script node
(ReadScriptList). It is 0 in every retail level, so none of these blocks is there and the count
is read and ignored.

The time stamps read as Unix times on 25 August 2002, within 32 minutes; the code only
compares them.

A level holds disc records of its own. The level music record names one of the 45 level
sound banks, the files that start `01 00 00 00`, one per level except the splash screen; the
s16 sound bank of the flags picks one of the global banks of `g_soundBankKeys`. Three object
classes read records: lists of steps (ReadSequenceSteps) and of events
(ReadAnimationEvents) name 1,362 VAG sounds and 13 videos (see Events). With them, the records name
every unlisted sector but 13 empty ones (the 64-sector VAG at 454,000 is named by the
record `g_autosaveNoticeLine`, which BuildPauseMenuPage reads).

The loader runs code while it reads (LoadWorld, RunPendingWorldLoad, which makes the world with
id 3):

1. Every script entry is evaluated once as soon as the table is read, before any object
   exists (see Scripts).
2. Each object is created and attached to its parent before its load method reads its data, so
   it is already in the world's lists. A class's load method may look objects up by id
   (ResolveObjectLinks); one it finds is started and taken out of the tree there and then.
3. After the image data: the pickup drop pool's copies (FillPickupDropPool), then the queued
   calls (the object pools' copies, the handlers of script event 4, registered), then every
   object's postLoad, the queued calls again, every object's start (which applies the
   start-removal lists), and the queued calls a third time (the handlers of event 0, started).
4. The camera, the lights and the music.

### Textures

The texture tables (LoadGraphics) say what the texture data at the end of the level holds and
how the GS draws it. Each table is counted by a u16:

| Table | Format | Reader |
| --- | --- | --- |
| CLUTs | 12 bytes: u32 load class; u16 color count; u16 GS blocks; u32 offset in the data | ReadPalette |
| images | 20 bytes: u16 width, height; u32 load class; u8 PSM; u8 buffer width (TBW); u16 GS blocks; u32 byte size; u32 offset in the data | ReadImage |
| materials | a u16 count of animated ones, then per material 20 bytes (u8 kind 0–10 (`MaterialKind`), u8 flags, s16 key, two RGBA colors, u32 load class, s16 key of the material whose textures a lit material's third pass takes, u8 never read, u8 set count), a texture animation (ReadAnimator) and its texture sets: u16 never read, u16 clamp bits, u8 image count, u8 CLUT count, then u16 image and CLUT indices | LoadGraphics, ReadTextureSet |
| fonts | 16 bytes: u16 image, u16 CLUT, u8 never read, u8 advance of a character the font lacks, u8 line height, u8 slot, f32 scale, u16 glyph count; per glyph u16 character, x, y, width | LoadFont |

Images are 4-bit (PSMT4, 11,003), 8-bit (PSMT8, 2,570) or 32-bit (41), of powers of two
from 8 to 1,024 texels, their pixels in GS rows, low nibble first. A CLUT holds RGBA
colors with alpha up to 0x80; up to 16 colors serve a 4-bit image, more an 8-bit one,
stored in the GS's CSM1 order. The code builds each TEX0 from these fields (TBW, PSM,
TW and TH as log2, CBP and TBP0 from its own GS memory allocator, CPSM 32-bit, CLD 1),
and a material's pass ORs the image's TEX0 with its CLUT's. Lit materials (kind 0), most of them,
draw one image three times with three CLUTs, the last two added.

The load class chooses when a texture goes to GS memory: 0x10000000 at level load, from
block 0x1E00; zone bits 0–27 on request (SwitchActiveImageMask); 0x40000000 with one of six group bits (the
warp pages) and 0x20000000 (the sky) into a swap area from 0x1400; 0x80000000 the fonts. The texture data holds every CLUT, then every
image, in table order at multiples of 16, ending exactly at its size; it stays in memory
and is sent in place, each texture as BITBLTBUF, TRXPOS, TRXREG and TRXDIR writes, an
IMAGE GIFtag and a DMA reference to its bytes.

A standalone parser written from this reads the texture tables of the 46 US levels
(215,790 reads) exactly as retail's loader does, read for read; every index lies within
its CLUT's colors, every offset and size within the data, every glyph within its image.

### Objects

The objects are a tree. A list is an s16 count, then per object an s16 class (an index
into the 149 entries of `g_classDescriptorTable`, of which 0x01–0x91 are classes; the loader
checks neither range nor kind), an s16 id and an s16 script entry (-1 for none, see Scripts);
the object is created and its class's load method (its descriptor's `load`) reads the rest. 56
classes have their own load method; the others inherit their parent's. Most objects end with
the common block (LoadPlacedObject):

| Part | Format |
| --- | --- |
| placement | 3×3 matrix, 3-float position |
| view and fade | three u8 modes (whether the view mask follows the world's zones, per-part view masks, per-part fades); u32 view mask, the camera's bits the object is drawn in; f32 far and near fade distances (the largest float for the defaults, 10¹⁰ and 2,000); f32 a second radius, read by trigger volumes; f32 bounding radius |
| properties | s16 indices into the property descriptors, ended by a negative one, each with its value; the loader applies any descriptor, whatever the object's class (ReadPropertyRecords) |
| geometry | model entries and meshes (ReadPlacedObjectModel) |
| options | u32 flags, then the matrices, references and values they select (LoadLinkRecord) |
| morph presets | u8 count of {s16 key, one f32 per morph channel}: a script selects one by key and its floats become the channels' weights (SelectMorphPreset) |
| children | an object list, with this object as parent |

Class 0x03 and the classes under it put collision meshes before the common block
(LoadCollider). The first object of every level is class 0x04 (the scenery, 39% of all
object bytes) or 0x86. Classes 0x83 and 0x88 hold lists of events (LoadAnimation) and are
another 21%.

Running retail's own loaders over the 46 US levels reads every object byte: in each
level the objects end exactly where the texture data must start for it to end where the
file's data does. The 26 to 747 bytes after the texture data repeat the bytes 0x1FFF
before them and are never read.

The tree in the file is not the tree the game runs:

- Ids are not unique. A copy keeps its source's id, and its children keep theirs; a lookup
  by id takes the first match in the id's hash bucket.
- Copies are all made during the load: an object group's members (PushCloneBatch), an object
  pool's items (SpawnObjectPoolCopies, at the first queued calls) and the pickup drop pool's
  35 coins and 5 lucky charms.
- The loader takes objects out of the tree: those with ids 12 to 42 (kept in
  `World::keyedObjects`), those a class's links find, every object pool's items, the objects
  on a start-removal list, and pickups that start gone (collected, or the drop pool's spares).
  An object out of the tree is not drawn by the world, updated or collided with; it keeps its
  parent pointer and its local placement but no longer follows the parent. Code finds it by id
  only with `OBJECT_SEARCH_UNATTACHED`; a script's id lookups always pass that flag, and a
  script can put it back (property 0xC, addToParent).
- The game also makes objects the file does not hold: the camera, 10 effect systems and 40
  particle systems, kept out of the tree, the default lights, and the copies above.

### Reading the levels

`matching/tools/levels.py` reads the levels of your US or PAL disc the way retail does. Its package,
`matching/tools/levelread/`, mirrors LoadWorld and every class's load method, read for read, each
Python function naming the retail function it follows: the unpacking (UnpackBufferedStream,
with its 8 KiB window), the header, the script entries, the property records (whose 1,179
descriptors it takes from RegisterObjectProperties in the source), the texture tables, and the
object tree with each object's class, id, placement and properties. `levels.py check` reads all
46 levels and passes only when each one's objects end exactly where its texture data must
start; `levels.py census --class 0x40 --positions` lists where a class is placed. With
`--version eu` it reads PAL's, one language's copies at a time (`--lang 0` to `4`, by
PalLanguageId): PAL's loaders differ only where its text is wide or a text id (LoadTextTable, 14
more file keys after the music, the caption event, step lines and Binocucom labels), and all
230 of its level copies read to their end. It keeps the unpacked levels in
`matching/build/levels/<version>/` and writes nothing into the repository.

The reader gives the tree of the file, not the tree the game runs. It keeps every object where
the file puts it, an object group's copies included, and does not take out what the loader
detaches or make the objects the game adds (see above): a census counts placements and their
copies, not what is drawn. Where it follows a class's links it searches the object's
descendants depth first, which can find an object retail's lookup would not (one already out of
the tree, or a group member behind its group record). Script entries are kept as the nodes the file
holds (see Scripts); a name node (0x1C) is a variable whose value is known only at run time.

### Geometry

The geometry block (ReadPlacedObjectModel) is 52% of all level bytes. It holds a model as a list of
entries, each either an instance of an earlier entry or a set of meshes:

| Part | Format |
| --- | --- |
| header | u8 skinned (drawn on the dynamic, lit path; the loader also sets it for bones or morphs); u8 never read; u8 count of s16 bones; u8 count of f32 morph weights (channels); u16 entry count |
| entry | u16 flags; for 0x1 an s16 entry index and a 4×3 matrix (an instance); the fields the other flags select (below); a bounding sphere; s16 never read; u8 billboard (faces the camera when nonzero); u8 draw kind; u8 lighting mask (the light kinds that reach it) |
| meshes | u16 count; each a bounding sphere, five u8 counts (positions, normals, colors, UVs, vertex records), then at a multiple of 4 the positions (3 f32), normals (3 f32), RGBA colors, UVs (2 f32) and four-byte vertex records; u16 material; u8 a 0–255 value the lit conversion scales to 0x7FA6 in its VIF header; u8 count of bone indices and their weights (f32 per position and bone); with channels, morph target positions and normals and per vertex u16 indices into them |
| line meshes | u16 count; each positions (3 f32), four-byte records of position indices, bones and weights, and morph targets |

An entry's flags (`ModelPartReadFlag`, include/model_part.h) select, in order: 0x2 a u32 mask of the
camera areas the entry is drawn in; 0x4 an f32 sort depth, stored
squared with its sign (the largest float: the camera distance); 0x8 an f32 fog value; 0x10
and 0x20 the far and near fade distances, used in per-part fade mode; 0x40 a texture
animation; 0x80 a facing axis and cubic (32 bytes) that fade the entry as the camera sees it
edge-on; 0x100 an oscillator that deforms the entry (s16 id, s8 weight mode and, unless that is
none, the weights' four f32 and a 4×4 frame, then three u8: its frame count, and whether it moves
positions and texture coordinates); 0x200 an f32 scale of its radius for
the lights' sphere tests. A draw kind of 3, 4, 7 or 8 becomes 0xD while the object fades,
5 or 9 becomes 0xE.

A vertex record holds the indices of its position, normal, UV (0xFF none) and color
(0x7F none), and in the color byte's top bit the start of a triangle strip. The material's
kind chooses between a lit conversion, which uses the normals, and an unlit one.
Line meshes are drawn as GS lines. Instances (36,578 of 65,446 entries) read nothing
after their sphere and bytes. The file holds plain arrays: the loader builds the VIF
packets itself, copying only a line mesh's positions, records and weights unchanged.

A standalone parser written from this reads every geometry block of the 46 US levels
(23,944 blocks) exactly as retail's loader does, read for read.

### Collision

Class 0x03 and the classes under it read a collision prefix before the common block
(LoadCollider): 22.6% of all level bytes.

| Part | Format |
| --- | --- |
| flag | u8: the meshes are used in place (class 0x04, the scenery) or copied per object |
| collision mesh | f32 radius; u16 count of vertices (3 f32); u16 face count; u16 link count; per face three u16 vertex indices (its plane), a bounding sphere (f32 radius, 3 f32 center) and a u8 count of links {u16, u16 the shared edge's two vertices, u16 the other face} |
| its tree | u16 node count, u16 (the same count), per node u16 face, u16 back child, u16 front child (0xFFFF none) |
| mass | f32 mass, 3×3 inertia tensor, 3 f32 offset |
| groups | u16 count of {s16, u16 geometry entry}, runs that each start at an s16 of 0 or more; u32 count (0 or the node count) of s16 node groups, per tree node the run it starts |
| face references | u32 count of {s16 geometry entry, s16 mesh}, then if any an s16 start index per face and one more |
| second mesh | a mesh and its tree, the same format (empty in most objects) |

Faces are planar polygons: the three indices only give the plane, which the loader
computes. Each shared edge is stored once, with the face that owns it. The tree is a BSP
tree over the faces' planes, rooted at node 0, its back child always the next node; a
sphere goes to the front child when wholly in front of the plane, to the back child when
wholly behind, to both otherwise. Node groups fade the scenery between the camera and the
player: the camera's line to the followed object is run through the tree, and each node it
crosses fades its run of geometry entries for 0.1 s (FadeCameraObstructingParts); face references are empty
on US. Objects with no collision mesh often carry a unit-density sphere's mass and inertia.

A standalone parser written from this reads every prefix of the 46 US levels (4,637
objects) exactly as retail's loader does, read for read.

### Animations

Classes 0x83 and 0x88 (20% of all level bytes) are animations. An animation (0x83,
LoadAnimation) holds an s16 object id (its subject), its length (an s16 count of 1/60 s, the
unit of every time below), a u16 count of target object ids, an s8 count of tracks, three
event lists and a property list. A track is an s16 target and s8 flags selecting a
position (0x1), a rotation in Euler angles (0x2), a scale (0x4), the twist of the target's
two-segment chain about the line from its upper joint to the chain's target (0x8) and a u8
count of morph channels (0x10), each a curve whose s8 kind chooses its reader. Flag 0x20
marks the track whose position moves the object itself: the loader keeps it apart from the
others, and the characters' movement reads it.

| Curve | Reader | Format |
| --- | --- | --- |
| Hermite | ReadHermiteScalarCurve | u16 count; per key time, f32 value, s8 never read, s8 mode (5 holds the value to the next key), f32 in and out slopes |
| Bézier | ReadBezierScalarCurve | u16 count; per key time, f32 value, s8 never read, s8 mode (as Hermite), four f32 handle offsets |
| linear | ReadLinearScalarCurve | u16 count; per key time, f32 value |
| per axis | ReadAxisCurves | u8 axis mask, 3-float constant, a u8 kind and a scalar curve per set bit |
| vector | ReadVectorKeys | u16 count; per key time, 3-float value, in and out tangents (Hermite) |

Vector keys are 73% of these bytes. A graph (0x88, LoadStateGraph) holds u8-counted states
{s16 id, s16 next: the state to go on to on arriving, -1 none} and transitions {s8 has an
animation, s16 from, s16 to, s32 flags (0x1 walked both ways, 0x2 cut short when the target
changes), f32 weight in a random choice among equal routes}, a property list, an s16 never
read, then for each transition with an animation the animation, created inline (class, id
and script entry as in an object list); a transition without one is taken at once.

### Events

An animation's three event lists (ReadAnimationEvents) run when it starts, as its time passes
each event (the second list, the only one with times) and when it ends. A list is an s8
count; an event an s8 kind (0x00–0x3B), its time in the timed list, and a payload of 0
to 36 bytes chosen by the kind. Kind 0x00 plays a sound effect at an object, 0x2C a
streamed sound and 0x33 a video, both named by a disc record; the others start, stop
and adjust animations, objects and the world. [OBJECTS.md](OBJECTS.md) lists every kind's
payload and what it does, and every object class.

Class 0x65, the step sequence (include/step_sequence.h: the game's conversations, captions and
in-engine cutscenes; mostly created inline by 0x53) ends with a list of steps (ReadSequenceSteps): an s8
count of steps, each an s8 kind (0–7, `SequenceStepType`) and its
payload; kind 0 plays a streamed sound and kind 7 queues a video from a disc record, kinds 1 and
2 name the left and right speakers (two ids), kind 3 is a line (two floats, two bytes, four ids
and a string), kind 4 a script event (an s16 argument), and kinds 5 and 6 show and hide the
letterbox.

The events and steps name 1,362 VAG sounds and 13 videos, among them the 172,705-sector
video at 593,237. A standalone parser written from this reads every animation, graph and
step list of the 46 US levels (14,753 blocks, 34.9 MB) exactly as retail's loaders do,
read for read.

### Scripts

A script entry's chain of nodes is a program in a small Lisp. Tags 0x14–0x21 are values, with
the payload ReadScriptList reads: 0x14 an s32, 0x15 an f32, 0x16 and 0x18 three f32 (a
vector, a quadratic), 0x17 sixteen (a matrix), 0x19 and 0x1A two and three, 0x1B a u32 bool,
0x1C a u32 name key, 0x1D a u32 index into `g_scriptBuiltins`, 0x1E a nested chain (a list),
0x20 a u32 object pointer; 0x00 is the empty list and 0x1F and 0x21 read nothing.
Tags 1–19 read nothing and mean something only at the head of a list, where they are special
forms (`ScriptFormKind` in include/script_value.h): set, define, assert, if, or, and, cond, else,
case, let, while, lambda, sequence, import, quote, and 0x13 marks a rest parameter. Any other
list is a call: its head a built-in, a function, or an object's method.

The table is evaluated once, while the level is read and before any object exists
(LoadScriptEntryTable, EvalScriptEntry): each entry gets a scope of its own, with no parent,
and only its first node is evaluated. An entry's definitions are what its objects use: an
object's script entry gives it that entry's scope, shared by every object with the same entry
(a copy gets a copy of the scope). A name (0x1C) is looked up through a scope and its parents,
which import (16) adds. A script event N on an object runs the function its scope binds to
name N (TriggerScriptEvent), queued and run at the world's next RunQueuedCalls, with the
object as the first argument. include/base_object.h lists the events: 0 started, 1 each
frame's update, 2 and 3 the class's own activated and deactivated, 4 and 5 registered and
unregistered, 6 and 7 a touch beginning and ending, 9 to 0xB an animation's players.

Scripts reach objects by id through the built-ins 103–106, which find objects out of the tree
too, and by class through 110 (FindScriptObjectsOfClass); they read and write properties
through 99–102, which look an id below 0x495 up in the object's class's list
(FindPropertyDescriptor) and keep higher ids as custom properties of the object
(BaseObject::customProperties). Built-in 97
schedules a call after a delay (RunDueDelayedScriptCalls).

## Sound banks

The game never reads a sound bank itself: it sends the bank's start sector to the IOP's
sound driver and refers to its sounds by number. The layout is measured from the US disc's
bytes and the executable's calls; a parser written from it walks all 52 banks (7 global, 45
level), 3,155,522 checks with none failing. What the fields do is from the disc's own sound
module, run in a simulator. All values are little-endian.

**Container.** A u32 kind (3 global, 1 level), a u32 chunk count (2, 3), then an
{u32 offset, u32 size} per chunk; the chunks follow each other and the last ends at the
record's size. Chunk 0 is the sound block, chunk 1 the samples, and a level bank's chunk 2
its sequences.

| Block | Header | Records | Steps or tones |
| --- | --- | --- | --- |
| global, `SBlk` | 0x34 bytes: tag, u32 version 1, u32 flags (4: the driver chooses the samples' place in sound memory); s16 record, step and sample counts at +0x16; offsets of the records (0x34) and steps at +0x1C; the samples' size at +0x28 and +0x2C | a sound, 12 bytes: s8 volume (127 full), s8 volume channel (0 or 3), s16 pan 0, s8 step count, u8 0, u16 flags (1 loops, 4 narrows the pan as the volume falls), s32 offset of the first step from the step table (-0x28 when empty) | a step, 0x28 bytes: u32 type (below), s16 delay before it in ticks of 1/240 s; for type 1, a tone at +8, and for the others their numbers |
| level, `SBv2` | 0x34 bytes: tag, u32 version 2, u32 flags 4, a four-letter bank tag; s16 sound, instrument, tone and sample counts at +0x14; offsets of the sounds (0x34), instruments and tones at +0x1C | the one sound, 28 bytes: u32 kind 5 (a set of sequences), the bank's tag three times (the last names the sequences), s16 volume 127 at +0x10, s8 volume channel 1 at +0x13; then an instrument each, 8 bytes: s8 tone count, s8 volume, s16 pan in degrees, u32 offset of the first tone in the block | a tone, 24 bytes |

**A tone** is the same in both: s8 priority, s8 volume, s8 note the sample was made at
(negative for one made for 48,000 Hz) and its fine part, s16 pan at +4, s8 lowest and highest
note, s8 bend range down and up in semitones, the SPU's ADSR1 and ADSR2 words at +0xA and +0xC,
u16 flags (1 goes to the reverb), the sample's offset in chunk 1 at +0x10 and, in level banks,
its number at +0x14. A global bank's volume and pan below 0 are drawn at random or taken from one
of the sound's four registers. Every tone points at the start of a sample (4,290 of 4,290); 109
global sounds have no steps and 241 instruments no tones.

**A global sound's steps** run one after another, each after its delay. The banks use 13 types:

| Type | Steps | What it does |
| --- | --- | --- |
| 0x01 | 1,429 | plays its tone |
| 0x04 | 74 | sets up an oscillator on the volume, pan or pitch |
| 0x05 | 15 | starts another sound of the bank |
| 0x14 | 28 | nothing; there for its delay |
| 0x15, 0x16 | 19, 19 | the start of a loop, and the jump back to it |
| 0x18 | 1 | ends the sound |
| 0x19 | 218 | plays one of the runs of steps after it, chosen at random: s16 how many runs at +8, s16 steps in each at +0xA |
| 0x1A | 122 | adds a random wait, up to the s16 at +8 in ticks |
| 0x1B, 0x1D | 308, 2 | bends the pitch at random, or by an amount |
| 0x1F | 23 | puts a random number in one of the four registers |
| 0x26 | 3 | waits until none of the sound's tones sounds |

**Samples** are the SPU's ADPCM: 16-byte frames of a shift and filter byte (shift at most
12, filter at most 4), a flags byte and 28 four-bit samples. Each sample starts with a flags
0 frame and ends at the first frame with bit 0 set: a one-shot (flags 1) is followed by a
flags 7 filler frame, a loop (flags 3) has one flags 6 frame inside. The samples tile the
chunk exactly: 3,382 samples, 24,783,936 bytes. The level banks share their samples: 25
distinct sample chunks among the 45.

**Sequences** (level chunk 2): a 0x10-byte header, then `MMID`, a u8 count at +7 and the bank tag,
an offset per sequence at +0x10, and the sequences, each a 0xDC-byte header starting `MID ` (the
first tempo in microseconds for a quarter note at +0x20, 480 pulses for one at +0x24, its own
index at +0x2A) and a MIDI-form event stream: 369 sequences in all. Scripts in the events test the
sound level and the music's parameters, and go from one sequence to another by them.

**What the game sends.** A sound is a row of `g_soundEntries` (771 rows of
{bank, record}), which names every record of the seven global banks once. Bank 0 is loaded at
start (InitSoundSystem), the level's global bank (the level's s16, see Levels) on demand
(EnsureSoundBankLoaded); a load sends the start sector (LoadSoundBankAtLocation) and keeps the handle the driver
returns, and the game then asks the driver (TestSoundLoops, IOP command 0x1A) whether each of the
bank's sounds loops. The answer is the keepWhenFar of the PlayingSound: a sound that answers
1 goes on until stopped, and the per-frame update restarts its voice whenever the driver
reports it over. The answer is flag 1 of the global record, which is set for exactly the records
whose samples loop (118 of 119 in the seven global banks); answering 1 for every sound made the game
restart each one-shot effect as it ended. A
sound starts with the bank handle and record number, a volume word (1.0 is 0x400) and a pitch
word (StartSoundVoice, from StartSoundEffect), and the driver returns a voice to adjust and stop. The level
bank (LoadLevelMusic, StartLevelMusic) is linked to its sequences once loaded (LinkIopSoundBanks) and
started once, sound 0 at volume 0x400. The game then steers it by the sound level (SendIopSoundLevel) and
the music's parameters (SetMusicParam), and pauses, resumes and stops it.

## PAL

PAL holds every level five times, once per language, and moves the localized sound into
the levels. Its level table (`g_levelDefinitions`) has 46 records of 0xAC bytes: five disc records, the
level code at +0xA0, at +0xA4 the id of the level's name in the level's string table, and
the flags at +0xA8. The copy read is chosen by a language slot (`g_languageIndex`): at start-up from
the system language (InitGameSession, an entry of the init table; values 1, 2, 4, 3, 5 give slots
0 to 4, anything else slot 0), later from the language menu, which reloads level 0x003. The
copies' strings make the slots English, French, German, Spanish and Italian.

Videos (`g_logoMovieKey`), sound banks (`g_soundBankKeys`), the memory-card file and the disc check (sector
1,427,630) are tables as on US. The music table (`g_levelBonuses`, 33 × 0xC) keeps only the level
code, a float and the credits; the music is named by the level's own record. The sounds the
US tables name (`g_carmelitaBarkKeys`, `g_hideoutEpisodeLines`, `g_autosaveNoticeLine`) become indices into 14 voice records each
level holds.

A PAL level is a US level with two more parts and three changed fields, read by PAL's world
loader (LoadWorld):

| Part | Format | Reader |
| --- | --- | --- |
| strings | after the flags: u16 count; per string a u16 length and that many 16-bit characters (190 in every level, the same in all levels of a language) | LoadTextTable, ReadStreamWideString |
| voices | after the level music: 14 disc records | LoadWorld |
| event kind 0x36 | s16, s16 and a string id, where US has a string | ReadAnimationEvents |
| step kind 3, class 0x82 | the name in 16-bit characters | ReadSequenceSteps, LoadBinocucomLabel |

Everything else is read by the same code as on US. Running retail PAL's loaders over the
230 level copies, the US parsers read every geometry block (119,740) and collision prefix
(23,185) exactly, read for read, and with the changes above every animation, graph and step
list (46,775 blocks); in every copy the objects end exactly where the texture data must
start. The copies of a level differ in their strings, sounds, music and texture data, not in
their objects; PAL English has two objects more than US in levels 0x003, 0x305 and 0x306.

The records of the executable and of the levels name 1,415,288 of PAL's 1,415,303 unlisted
sectors: 230 level copies, 17 + 13 videos, the sound banks, 164 music streams, 190 level
sound banks, 70 voices and 2,625 event and step sounds (525 per language). What remains is
15 empty sectors at the end of the disc.

## Next

1. **The extractor,** written in OpenThievius from these formats. Every level field the
   executable reads has its role above where the code shows one; the rest are marked never read,
   not shown, or described by their shape. How the driver works out a tone's volume and pitch, and
   the events of a sequence, are not described here.
2. **What the data is in the game.** The event kinds and object classes are in
   [OBJECTS.md](OBJECTS.md), each from the code that loads and runs it. Left: the roles the code
   does not show (described there by their mechanics), PAL's language-specific music, and its
   voice index 5.
