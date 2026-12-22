# SPDX-License-Identifier: CC0-1.0
"""A reader for the US and PAL discs' levels, written from retail's loaders (docs/DISC.md, "Reading
the levels").

Each module mirrors the retail functions it names, read for read, so a level parses exactly as
LoadWorld reads it. matching/tools/levels.py is the command line. The reader keeps what the
loaders read as plain Python values; it renders nothing and writes nothing into the repository.

What it builds is the file's tree, not the one the game runs (docs/DISC.md, "Objects"): every
object stays where the file puts it, an object group's copies included, and nothing is taken out
of the tree or added the way retail's loader does. A link a class's loader follows is searched
depth first among the object's descendants, which can find an object retail's lookup by id would
not. Script entries are kept as the file's nodes, which a script evaluates only at run time.

    stream    the LZSS unpacking (UnpackBufferedStream) and the little-endian reads
    source    the disc image, the level records of g_levelDefinitions, and the unpacked level cache
    model     the object tree the reader builds (Obj)
    registry  which loader each class has (from matching/config/us/classes.tsv) and the Python
              loaders registered under the retail loader's name
    props     the property descriptors (RegisterObjectProperties) and ReadPropertyRecords
    world     LoadWorld: the header, script entries, textures, and the object list
    common    LoadObjectProperties, LoadPlacedObject, LoadCollider and what they read
    anim      animations, state graphs, events and step sequences
    classes_* the classes' own loaders
"""
