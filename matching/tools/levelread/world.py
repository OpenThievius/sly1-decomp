# SPDX-License-Identifier: CC0-1.0
"""The world's load (LoadWorld, src/game/world.cpp): everything a level's stream holds before and
after its objects, and the object lists (ReadSlotObjects) every loader with children uses.

read_level(data, level) reads one unpacked level (US, or one PAL language's copy) front to back and
checks that the objects end exactly where the texture data must start for the file to end as it
does (docs/DISC.md, "Levels").
"""

import struct

from . import common, anim, classes_a, classes_b, classes_c, props  # noqa: F401 (loaders register)
from . import registry
from .model import Obj
from .stream import Stream

CLASS_WORLD = 0x6C

# value.cpp: ReadScriptValueChain
SCRIPT_STREAM_END = 0xFF
SCRIPT_STREAM_HAS_NEXT = 0x80
SCRIPT_STREAM_TAG_MASK = 0x7F
SCRIPT_TAG_INT = 0x14
SCRIPT_TAG_FLOAT = 0x15
SCRIPT_TAG_VECTOR = 0x16
SCRIPT_TAG_MATRIX = 0x17
SCRIPT_TAG_QUADRATIC = 0x18
SCRIPT_TAG_FLOAT_PAIR = 0x19
SCRIPT_TAG_FLOAT_TRIPLE = 0x1A
SCRIPT_TAG_BOOL = 0x1B
SCRIPT_TAG_SYMBOL = 0x1C
SCRIPT_TAG_BUILTIN = 0x1D
SCRIPT_TAG_LIST = 0x1E
SCRIPT_TAG_OBJECT = 0x20
# Payload words (floats or words, 4 bytes each) per tag; tags 0-19 and the others carry none.
_SCRIPT_PAYLOAD_WORDS = {
    SCRIPT_TAG_INT: 1, SCRIPT_TAG_FLOAT: 1, SCRIPT_TAG_BOOL: 1, SCRIPT_TAG_OBJECT: 1,
    SCRIPT_TAG_SYMBOL: 1, SCRIPT_TAG_BUILTIN: 1, SCRIPT_TAG_VECTOR: 3, SCRIPT_TAG_MATRIX: 16,
    SCRIPT_TAG_QUADRATIC: 3, SCRIPT_TAG_FLOAT_PAIR: 2, SCRIPT_TAG_FLOAT_TRIPLE: 3,
}

# anim_record.cpp
PALETTE_RECORD_STREAM_SIZE = 12
IMAGE_RECORD_STREAM_SIZE = 0x14
ANIM_RECORD_STREAM_SIZE = 0x14
TEXTURE_TABLE_STREAM_SIZE = 6
# font.cpp
FONT_HEADER_SIZE = 16
FONT_GLYPH_SIZE = 8

# The never-read tail after the texture data repeats the bytes 0x1FFF before it (26 to 747 bytes on
# US, up to 902 on PAL); its length only has to fit within that distance.
TAIL_MIN, TAIL_MAX = 1, 0x1FFF
TAIL_COPY_DISTANCE = 0x1FFF


class LevelEndError(Exception):
    pass


class Context:
    """What the loaders of one level share: the level, the world object, and the stream's state
    LoadWorld sets (g_scriptStreamHasDebugInfo, the texture table counts)."""

    def __init__(self, level):
        self.level = level
        self.version = level.version  # "us" or "eu": PAL reads its text as text tables and ids
        self.world = None
        self.script_extras = 0       # g_scriptStreamHasDebugInfo
        self.image_count_a = 0       # g_imageRecordCountA
        self.image_count_b = 0       # g_imageRecordCountB


def read_level_file_header(s):
    """ReadLevelFileHeader: the size of the texture data and the time stamp (key)."""
    return s.s32(), s.s32()


def skip_buffered_blocks(s, ctx):
    """SkipBufferedBlocks."""
    count = s.u32()
    if ctx.script_extras:
        for _ in range(1, count):
            s.skip_block()
    return count


_SCRIPT_PAYLOAD_FORMAT = {
    SCRIPT_TAG_INT: "i", SCRIPT_TAG_FLOAT: "f", SCRIPT_TAG_BOOL: "I", SCRIPT_TAG_OBJECT: "I",
    SCRIPT_TAG_SYMBOL: "I", SCRIPT_TAG_BUILTIN: "I", SCRIPT_TAG_VECTOR: "3f", SCRIPT_TAG_MATRIX: "16f",
    SCRIPT_TAG_QUADRATIC: "3f", SCRIPT_TAG_FLOAT_PAIR: "2f", SCRIPT_TAG_FLOAT_TRIPLE: "3f",
}


def read_script_value_chain(s, ctx):
    """ReadScriptValueChain: gives the chain as a list of (tag, payload) nodes; a list's payload is
    its own chain, a one-word payload a number, and tags 0-19 carry none (None). Iterates along
    the chain (retail recurses on the next node after the payload, which is the same order)."""
    nodes = []
    while True:
        tag_byte = s.u8()
        if tag_byte == SCRIPT_STREAM_END:
            return nodes
        tag = tag_byte & SCRIPT_STREAM_TAG_MASK
        if ctx.script_extras:
            for _ in range(5):
                s.u16()
        if tag == SCRIPT_TAG_LIST:
            payload = read_script_value_chain(s, ctx)
        else:
            fmt = _SCRIPT_PAYLOAD_FORMAT.get(tag)
            if fmt is None:
                payload = None
            else:
                values = struct.unpack("<" + fmt, s.bytes(4 * _SCRIPT_PAYLOAD_WORDS[tag]))
                payload = values[0] if len(values) == 1 else values
        nodes.append((tag, payload))
        if not tag_byte & SCRIPT_STREAM_HAS_NEXT:
            return nodes


def load_script_entry_table(s, ctx):
    """LoadScriptEntryTable (object_properties.cpp): gives the entries' chains and the count of the
    script's names."""
    count = s.u32()
    name_count = s.s32()
    extra_block_count = s.s32()
    chains = []
    for _ in range(count):
        chains.append(read_script_value_chain(s, ctx))
        if ctx.script_extras:
            for _ in range(3):
                s.skip_block()
    if ctx.script_extras:
        for _ in range(max(name_count, 0)):
            s.skip_block()
        for _ in range(max(extra_block_count, 0)):
            s.skip_block()
    return chains, name_count


def read_texture_table(s, ctx):
    """ReadTextureTable: the 6-byte header, entryCount u16 image indices, cellCount u16 CLUT
    indices (0xFFFF none)."""
    head = s.bytes(TEXTURE_TABLE_STREAM_SIZE)
    entry_count, cell_count = head[4], head[5]
    for _ in range(entry_count):
        s.u16()
    for _ in range(cell_count):
        s.u16()
    return entry_count


def load_font(s):
    """LoadFont: the 16-byte header and glyphCount 8-byte glyphs."""
    head = s.bytes(FONT_HEADER_SIZE)
    glyph_count = head[0xC] | head[0xD] << 8
    s.skip(glyph_count * FONT_GLYPH_SIZE)


def load_screen_resources(s, ctx):
    """LoadScreenResources (PAL's too): LoadImageRecordsB, LoadImageRecordsA, the animated image records
    with their animators and texture tables, then LoadFonts. Gives the table counts."""
    ctx.image_count_b = s.u16()
    for _ in range(ctx.image_count_b):
        s.skip(PALETTE_RECORD_STREAM_SIZE)      # ReadImageRecordB
    ctx.image_count_a = s.u16()
    for _ in range(ctx.image_count_a):
        s.skip(IMAGE_RECORD_STREAM_SIZE)        # ReadImageRecordA
    record_count = s.u16()
    animator_count = s.u16()
    for _ in range(record_count):
        record = s.bytes(ANIM_RECORD_STREAM_SIZE)
        common.read_animator(s)
        for _ in range(record[0x13]):           # nelem
            read_texture_table(s, ctx)
    font_count = s.u16()                        # LoadFonts
    for _ in range(font_count):
        load_font(s)
    return {"cluts": ctx.image_count_b, "images": ctx.image_count_a, "shaders": record_count,
            "animated shaders": animator_count, "fonts": font_count}


def _create(s, parent, ctx):
    start = s.pos
    cls = s.s16()
    obj_id = s.s16()
    script_entry = s.s16()
    obj = Obj(cls, obj_id, script_entry, parent, start)
    if parent is not None:
        parent.children.append(obj)
    registry.load_object(s, obj, ctx)
    obj.end = s.pos
    return obj


def read_object_list(s, parent, ctx):
    """ReadSlotObjects: an s16 count, then per object s16 class, s16 id (key), s16 script entry;
    CreateTypedRecord, then the class's load method. Gives the objects read."""
    count = s.s16()
    return [_create(s, parent, ctx) for _ in range(count)]


def create_inline(s, parent, ctx):
    """One object created inline the way ReadSlotObjects creates each of its list."""
    return _create(s, parent, ctx)


def read_level(data, level):
    """LoadWorld, with ReadLevelFileHeader before it and the end check after: (root Obj, info)."""
    s = Stream(data)
    ctx = Context(level)
    size, stamp = read_level_file_header(s)
    world = Obj(CLASS_WORLD, 3, -1, None, s.pos)  # RunPendingWorldLoad creates the world with id 3
    ctx.world = world
    ctx.script_extras = s.u8()                  # g_scriptStreamHasDebugInfo
    sound_bank = s.s16()
    world.fields["soundBank"] = sound_bank
    skip_buffered_blocks(s, ctx)
    if ctx.version == "eu":
        # PAL: LoadTextTable, a u16 count of wide strings
        world.fields["textTable"] = [s.wide_string() for _ in range(s.u16())]
    scripts, names = load_script_entry_table(s, ctx)
    world.fields["scripts"] = scripts
    props.read_property_records(s, world, ctx)
    world.fields["commentaryRecord"] = s.key_record()
    world.fields["creditsText"] = s.string()
    world.fields["levelMusic"] = s.key_record()
    if ctx.version == "eu":
        # PAL: 14 more key records (g_loadedKeyRecords)
        world.fields["loadedKeyRecords"] = [s.key_record() for _ in range(14)]
    textures = load_screen_resources(s, ctx)
    objects_start = s.pos
    objects = read_object_list(s, world, ctx)
    end = s.pos
    world.end = end

    # ReadLevelImageData: aligned to 16, then the texture data; what follows is never read.
    tex_start = (end + 15) & -16
    tex_end = tex_start + size
    tail = len(data) - tex_end
    if not TAIL_MIN <= tail <= TAIL_MAX or tex_end < TAIL_COPY_DISTANCE or \
            data[tex_end:] != data[tex_end - TAIL_COPY_DISTANCE:tex_end - TAIL_COPY_DISTANCE + tail]:
        raise LevelEndError("objects end at 0x%X: texture data 0x%X-0x%X leaves a tail of %d bytes "
                            "in a file of 0x%X, not a copy of %d-%d bytes"
                            % (end, tex_start, tex_end, tail, len(data), TAIL_MIN, TAIL_MAX))
    info = {
        "header size": size,
        "time stamp": stamp,
        "sound bank": sound_bank,
        "script entries": len(scripts),
        "script names": names,
        "textures": textures,
        "objects": len(objects),
        "objects start": "0x%X" % objects_start,
        "object end": "0x%X" % end,
        "texture start": "0x%X" % tex_start,
        "tail length": tail,
    }
    return world, info
