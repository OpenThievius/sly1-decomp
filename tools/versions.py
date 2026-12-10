# SPDX-License-Identifier: CC0-1.0
"""The game versions this repository knows, from config/versions.json.

Every tool takes its paths from here: a version's boot executable lives at
baserom/<version>/<boot name>, its splat configuration at
config/splat/<version>.yaml, and its generated assembly under asm/<version>/.
"""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = ROOT / "config" / "versions.json"
BASEROM = ROOT / "baserom"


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
# The hand-written files of src/asm/ and the shared file each completes (docs/CLEAN_BUILD.md).
ASM_FILES = ROOT / "config" / "asm_files.tsv"


def sources():
    """The shared C of src/ (SHARED), every version's: src/versions/ holds what one version builds
    instead, and src/asm/ what the build defines in place of the original assembly (asm_files)."""
    return sorted(p for d in SHARED for p in (ROOT / "src" / d).rglob("*") if p.suffix in (".cpp", ".c"))


def asm_files():
    """[(file, shared file)] of config/asm_files.tsv, in link order: each file of src/asm/ (C, C++
    or assembly) defines the original assembly functions its shared file marks ASM_FUNC. Raises
    ValueError when a file of src/asm/ has no row or a row names a file that does not exist."""
    rows = []
    for line in ASM_FILES.read_text().splitlines():
        if line and not line.startswith(("#", "file\t")):
            path, shared = line.split("\t")
            rows.append((ROOT / path, ROOT / shared))
    missing = [str(p.relative_to(ROOT)) for row in rows for p in row if not p.is_file()]
    listed = {p for p, _ in rows}
    unlisted = sorted(str(p.relative_to(ROOT)) for p in (ROOT / "src" / "asm").iterdir() if p not in listed)
    if missing or unlisted:
        raise ValueError("config/asm_files.tsv " + "; ".join(
            (["names %s, which does not exist" % ", ".join(missing)] if missing else []) +
            (["has no row for %s" % ", ".join(unlisted)] if unlisted else [])))
    return rows


def boot_path(key):
    return BASEROM / key / get(key)["boot"]["name"]


def splat_config(key):
    return ROOT / "config" / "splat" / ("%s.yaml" % key)


def identify_boot(name, sha1):
    """The version whose boot executable has this name and SHA-1, or None."""
    for key, v in versions().items():
        if v["boot"]["name"] == name and v["boot"]["sha1"] == sha1:
            return key
    return None
