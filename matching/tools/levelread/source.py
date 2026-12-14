# SPDX-License-Identifier: CC0-1.0
"""Where the levels come from: your US disc image (matching/baserom/), the level table
g_levelInfos in its executable, and the unpacked levels, kept in matching/build/levels/us/.

Each LevelInfo (include/level_info.h, 0x2C bytes) starts with the level's key record, whose
words give the packed level's start sector and size (stream.decode_key_record); then the level id
((episode << 8) | level), a pointer to its name and its LevelFlag bits.
"""

import struct
from pathlib import Path

import disc
import paths
import elf
import versions

from . import stream

VERSION = "us"
LEVEL_INFOS = 0x247AF0      # g_levelInfos (matching/config/names/data.tsv)
LEVEL_INFO_SIZE = 0x2C
LEVEL_INFO_COUNT = 46       # LEVEL_INFO_COUNT
CACHE = paths.BUILD / "levels" / VERSION
IMAGE_SUFFIXES = (".iso", ".img", ".bin")


class Level:
    def __init__(self, index, sector, size, level_id, name, flags):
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
        return "Level(%s %s, sector %d, %d bytes)" % (self.code, self.name, self.sector, self.size)


def find_image(path=None):
    """The disc image to read: `path`, or the image in matching/baserom/ that boots the US
    executable."""
    if path:
        return Path(path)
    boot = versions.get(VERSION)["boot"]["name"]
    for p in sorted(paths.BASEROM.iterdir()):
        if p.suffix.lower() in IMAGE_SUFFIXES and p.is_file():
            try:
                with disc.Disc(str(p)) as d:
                    if d.boot_name().upper() == boot.upper():
                        return p
            except disc.DiscError:
                continue
    raise SystemExit("no US disc image in %s (matching/baserom/README.md); give one with --disc" % paths.BASEROM)


def read_levels(exe_path=None):
    """The 46 levels of g_levelInfos, in table order, from the US executable."""
    exe = elf.Elf(Path(exe_path or paths.boot_path(VERSION)).read_bytes())
    table = exe.read_vaddr(LEVEL_INFOS, LEVEL_INFO_SIZE * LEVEL_INFO_COUNT)
    levels = []
    for i in range(LEVEL_INFO_COUNT):
        raw = table[i * LEVEL_INFO_SIZE:(i + 1) * LEVEL_INFO_SIZE]
        record = stream.decode_key_record(raw[:32])
        level_id, name_ptr, flags = struct.unpack_from("<iII", raw, 0x20)
        name = _c_string(exe, name_ptr)
        sector, size = record if record else (0, 0)
        levels.append(Level(i, sector, size, level_id, name, flags))
    return levels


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
    CACHE.mkdir(parents=True, exist_ok=True)
    path = CACHE / ("%04X.bin" % level.id)
    if path.exists():
        return path.read_bytes()
    with disc.Disc(str(image)) as d:
        packed = d.read_extent(level.sector, level.size)
    data = stream.unpack(packed)
    path.write_bytes(data)
    return data
