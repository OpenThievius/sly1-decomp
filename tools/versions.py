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


def sources():
    """The shared C of src/, every version's: src/versions/ holds what one version builds instead,
    and src/clean/ what the clean build defines in place of the original assembly (clean_sources)."""
    src = ROOT / "src"
    if not src.exists():
        return []
    return sorted(p for p in src.rglob("*") if p.suffix in (".cpp", ".c")
                  and (src / "versions") not in p.parents and (src / "clean") not in p.parents)


def clean_sources():
    """The files of src/clean/ (docs/CLEAN_BUILD.md): C, C++ or assembly, each defining the
    original assembly functions of the shared file at the same path under src/."""
    base = ROOT / "src" / "clean"
    return sorted(p for p in base.rglob("*") if p.suffix in (".cpp", ".c", ".s")) if base.exists() else []


def clean_shared(path):
    """The shared file of src/ whose original assembly a file of src/clean/ replaces."""
    rel = Path(path).relative_to(ROOT / "src" / "clean").with_suffix("")
    for suffix in (".cpp", ".c"):
        shared = ROOT / "src" / rel.with_suffix(suffix)
        if shared.exists():
            return shared
    raise ValueError("%s replaces no file of src/" % path)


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
