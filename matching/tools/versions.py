# SPDX-License-Identifier: CC0-1.0
"""The matching build's paths, and the game versions it knows (matching/config/versions.json).

The shared source is src/: the game (src/game/), Sony's libraries and the compiler's runtime
(src/sdk/), the math library (src/libm/). The matching build compiles each of its files as a whole
file of retail (matching/layout/us/files.tsv), with its assembly markers back in place
(matching/tools/markers.py). A few of retail's files hold nothing but original assembly: their
units are matching/src/, under the path src/ would give them (source_file). The game's own code in
src/ that retail has no file for (the replacements of src/asm/, matching/config/asm_files.tsv) is
never compiled here.
"""

import functools
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MATCHING = ROOT / "matching"
CONFIG = MATCHING / "config" / "versions.json"
# Retail's link layout: what the matching build needs to place each part where retail has it.
LAYOUT = MATCHING / "layout" / "us"
# The matching build's own units, for files of retail whose code src/ does not hold.
OWN_SOURCES = MATCHING / "src"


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
ASM_FILES = MATCHING / "config" / "asm_files.tsv"
# The kinds of source file src/asm/ holds.
ASM_SUFFIXES = (".c", ".cpp", ".s")


def own_sources():
    """The matching build's own units (matching/src/), each under the path src/ would give it."""
    return sorted(ROOT / "src" / p.relative_to(OWN_SOURCES)
                  for p in OWN_SOURCES.rglob("*") if p.suffix in (".cpp", ".c"))


def sources():
    """The shared C of retail's files, every version's: src/ (SHARED) and the matching build's own
    units."""
    own = set(own_sources())
    found = {p for d in SHARED for p in (ROOT / "src" / d).rglob("*") if p.suffix in (".cpp", ".c")}
    return sorted(found | own)


def source_file(path):
    """The file a source of sources() is read from: matching/src/ for the matching build's own
    units, the path itself otherwise."""
    path = Path(path)
    try:
        rel = path.resolve().relative_to(ROOT / "src")
    except ValueError:
        return path
    own = OWN_SOURCES / rel
    return own if own.exists() else path


def source_text(path, **kw):
    return source_file(path).read_text(**kw)


def asm_rows():
    """[(file, shared file, whole)] of matching/config/asm_files.tsv, as asm_files() and
    replaced_files() give them."""
    rows = []
    for line in ASM_FILES.read_text().splitlines():
        if line and not line.startswith(("#", "file\t")):
            path, shared, *whole = line.split("\t")
            if whole not in ([], ["whole"]):
                raise ValueError("matching/config/asm_files.tsv: %s: the third column is `whole` or left out" % path)
            rows.append((ROOT / path, ROOT / shared, bool(whole)))
    return rows


def replaced_files():
    """The shared files the game's build does not link: a file of src/asm/ stands in for the whole
    of each (asm_files.tsv, the column `whole`)."""
    return [shared for _, shared, whole in asm_rows() if whole]


def asm_files():
    """[(file, shared file)] of matching/config/asm_files.tsv, in link order: each file of src/asm/
    (C, C++ or assembly) defines the original assembly functions its shared file holds. Raises
    ValueError when a source file of src/asm/ has no row or a row names a file that does not exist
    (anything else there, a dotfile or an editor's backup, is not the build's)."""
    rows = [(path, shared) for path, shared, _ in asm_rows()]
    missing = [str(p.relative_to(ROOT)) for row in rows for p in row if not source_file(p).is_file()]
    listed = {p for p, _ in rows}
    unlisted = sorted(str(p.relative_to(ROOT)) for p in (ROOT / "src" / "asm").iterdir()
                      if p.suffix in ASM_SUFFIXES and not p.name.startswith(".") and p.is_file() and p not in listed)
    if missing or unlisted:
        raise ValueError("matching/config/asm_files.tsv " + "; ".join(
            (["names %s, which does not exist" % ", ".join(missing)] if missing else []) +
            (["has no row for %s" % ", ".join(unlisted)] if unlisted else [])))
    return rows
