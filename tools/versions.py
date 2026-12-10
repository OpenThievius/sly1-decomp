# SPDX-License-Identifier: CC0-1.0
"""The repository's paths, and the game versions it knows (config/versions.json).

The shared source is src/: the game (src/game/), Sony's libraries and the compiler's runtime
(src/sdk/), the math library (src/libm/), the hand-written parts (src/asm/, config/asm_files.tsv)
and the VU microprograms (src/vu/). What the build knows of retail's link layout is in
layout/us/ (LAYOUT). The build reads nothing else of the repository but include/ and config/.
"""

import functools
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = ROOT / "config" / "versions.json"
# Retail's link layout: what the build needs to place each part where retail has it.
LAYOUT = ROOT / "layout" / "us"


@functools.lru_cache(maxsize=None)
def load():
    with open(CONFIG, encoding="utf-8") as f:
        return json.load(f)


def versions():
    return load()["versions"]


def primary():
    return load()["primary"]


def get(key):
    table = versions()
    if key not in table:
        raise KeyError("unknown version %r (known: %s)" % (key, ", ".join(table)))
    return table[key]


# The shared source, every version's: the game's C++, Sony's libraries and the compiler's
# runtime, and the math library.
SHARED = ("game", "sdk", "libm")
# The hand-written files of src/asm/ and the shared file each completes (docs/BUILDING.md).
ASM_FILES = ROOT / "config" / "asm_files.tsv"
# The kinds of source file src/asm/ holds.
ASM_SUFFIXES = (".c", ".cpp", ".s")


def sources():
    """The shared C of src/ (SHARED), every version's: src/asm/ holds what the build defines in
    place of the original assembly (asm_files)."""
    return sorted(p for d in SHARED for p in (ROOT / "src" / d).rglob("*") if p.suffix in (".cpp", ".c"))


def asm_files():
    """[(file, shared file)] of config/asm_files.tsv, in link order: each file of src/asm/ (C, C++
    or assembly) defines the original assembly functions its shared file marks ASM_FUNC. Raises
    ValueError when a source file of src/asm/ has no row or a row names a file that does not exist
    (anything else there, a dotfile or an editor's backup, is not the build's)."""
    rows = []
    for line in ASM_FILES.read_text().splitlines():
        if line and not line.startswith(("#", "file\t")):
            path, shared = line.split("\t")
            rows.append((ROOT / path, ROOT / shared))
    missing = [str(p.relative_to(ROOT)) for row in rows for p in row if not p.is_file()]
    listed = {p for p, _ in rows}
    unlisted = sorted(str(p.relative_to(ROOT)) for p in (ROOT / "src" / "asm").iterdir()
                      if p.suffix in ASM_SUFFIXES and not p.name.startswith(".") and p.is_file() and p not in listed)
    if missing or unlisted:
        raise ValueError("config/asm_files.tsv " + "; ".join(
            (["names %s, which does not exist" % ", ".join(missing)] if missing else []) +
            (["has no row for %s" % ", ".join(unlisted)] if unlisted else [])))
    return rows

