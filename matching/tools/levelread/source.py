# SPDX-License-Identifier: CC0-1.0
"""Where the levels come from: your disc image (matching/baserom/), the level table
g_levelDefinitions in its executable, and the unpacked levels, kept in matching/build/levels/<version>/.

A US LevelDefinition (include/level_definition.h, 0x2C bytes) starts with the level's key record, whose words
give the packed level's start sector and size (stream.decode_key_record); then the level id
((episode << 8) | level), a pointer to its name and its LevelFlag bits. A PAL LevelDefinition (0xAC
bytes) holds a key record per language (PAL_LANGUAGE_COUNT, by PalLanguageId: each language has
its own copy of every level), then the id, the name's text id and the flags; the reader names PAL's
levels from the US table by id.
"""

import struct
from pathlib import Path

import disc
import elf
import paths
import versions

from . import stream

LEVEL_COUNT = 46       # LEVEL_COUNT
TABLES = {
    # g_levelDefinitions (matching/config/names/data.tsv; PAL's address from matching/layout/eu/names.tsv)
    "us": {"address": 0x247AF0, "size": 0x2C, "keys": 1, "id": 0x20},
    "eu": {"address": 0x2490F0, "size": 0xAC, "keys": 5, "id": 0xA0},
}
LANGUAGES = ("English", "French", "Italian", "German", "Spanish")    # PalLanguageId
IMAGE_SUFFIXES = (".iso", ".img", ".bin")


class Level:
    def __init__(self, version, lang, index, sector, size, level_id, name, flags):
        self.version = version
        self.lang = lang            # the PAL language whose copy this is; 0 on US
        self.index = index
        self.sector = sector
        self.size = size
        self.id = level_id
        self.name = name
        self.flags = flags

    @property
    def code(self):
        """The level id as the docs write it, e.g. 0x0203."""
        return "0x%04X" % self.id

    def __repr__(self):
        return "Level(%s %s %s, sector %d, %d bytes)" % (self.version, self.code, self.name, self.sector, self.size)


def find_image(version="us", path=None):
    """The disc image to read: `path`, or the image in matching/baserom/ that boots the version's
    executable."""
    if path:
        return Path(path)
    boot = versions.get(version)["boot"]["name"]
    for p in sorted(paths.BASEROM.iterdir()):
        if p.suffix.lower() in IMAGE_SUFFIXES and p.is_file():
            try:
                with disc.Disc(str(p)) as d:
                    if d.boot_name().upper() == boot.upper():
                        return p
            except disc.DiscError:
                continue
    raise SystemExit("no %s disc image in %s (matching/baserom/README.md); give one with --disc" % (version, paths.BASEROM))


def read_levels(version="us", exe_path=None, lang=0):
    """The 46 levels of g_levelDefinitions, in table order; on PAL, language `lang`'s copies."""
    table = TABLES[version]
    if not 0 <= lang < table["keys"]:
        raise SystemExit("%s has %d language(s); no language %d" % (version, table["keys"], lang))
    exe = elf.Elf(Path(exe_path or paths.boot_path(version)).read_bytes())
    raw_table = exe.read_vaddr(table["address"], table["size"] * LEVEL_COUNT)
    names = _us_names() if version != "us" else None
    levels = []
    for i in range(LEVEL_COUNT):
        raw = raw_table[i * table["size"]:(i + 1) * table["size"]]
        record = stream.decode_key_record(raw[lang * 0x20:lang * 0x20 + 0x20])
        level_id, name_word, flags = struct.unpack_from("<iII", raw, table["id"])
        name = _c_string(exe, name_word) if names is None else names.get(level_id, "level 0x%04X" % level_id)
        sector, size = record if record else (0, 0)
        levels.append(Level(version, lang, i, sector, size, level_id, name, flags))
    return levels


def _us_names():
    """{level id: name} from the US table, when its executable is there (PAL keeps text ids)."""
    if not paths.boot_path("us").exists():
        return {}
    return {lv.id: lv.name for lv in read_levels("us")}


def _c_string(exe, addr):
    out = bytearray()
    while True:
        chunk = exe.read_vaddr(addr + len(out), 1)
        if chunk == b"\0":
            return out.decode("latin-1")
        out += chunk


def find_level(levels, key):
    """A level by its table index, its id (0x0203 or 515) or a part of its name."""
    if isinstance(key, str):
        k = key.strip()
        try:
            n = int(k, 0)
        except ValueError:
            matches = [lv for lv in levels if k.lower() in lv.name.lower()]
            if len(matches) != 1:
                raise SystemExit("%r matches %d levels" % (key, len(matches)))
            return matches[0]
    else:
        n = key
    for lv in levels:
        if lv.id == n:
            return lv
    if 0 <= n < len(levels):
        return levels[n]
    raise SystemExit("no level %r" % key)


def unpacked(level, image):
    """The level's unpacked bytes, from the cache or unpacked from the disc (and cached)."""
    cache = paths.BUILD / "levels" / level.version
    cache.mkdir(parents=True, exist_ok=True)
    suffix = "" if level.version == "us" else "-%d" % level.lang
    path = cache / ("%04X%s.bin" % (level.id, suffix))
    if path.exists():
        return path.read_bytes()
    with disc.Disc(str(image)) as d:
        packed = d.read_extent(level.sector, level.size)
    data = stream.unpack(packed)
    path.write_bytes(data)
    return data
