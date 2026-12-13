# SPDX-License-Identifier: CC0-1.0
"""The matching build's paths (matching/README.md).

Everything the matching build reads or makes lives under matching/: your discs (baserom/), splat's
output (asm/, assets/), what it builds (build/), its tables (config/) and the near misses
(nonmatching/). It shares the source (src/, PAL's code under VERSION_EU and src/eu/only/ among it), the
headers (include/), the build's configuration (config/) and retail's link layout
(layout/<version>/) with the build of the game, and the shared tools of tools/ (versions.py and
the others), which the matching tools import.
"""

import versions

ROOT = versions.ROOT
MATCHING = ROOT / "matching"
BASEROM = MATCHING / "baserom"
ASM = MATCHING / "asm"
ASSETS = MATCHING / "assets"
BUILD = MATCHING / "build"
CONFIG = MATCHING / "config"
NONMATCHING = MATCHING / "nonmatching"


def table(key, name):
    """A version's table: the link layout's (layout/<key>/, which the build reads too) when it is
    there, else the matching build's own (matching/config/<key>/)."""
    shared = MATCHING / "layout" / key / name
    return shared if shared.exists() else CONFIG / key / name


def boot_path(key):
    """The version's retail executable, as matching/tools/setup.py writes it from your disc."""
    return BASEROM / key / versions.get(key)["boot"]["name"]


def splat_config(key):
    return CONFIG / "splat" / ("%s.yaml" % key)


def identify_boot(name, sha1):
    """The version whose boot executable has this name and SHA-1, or None."""
    for key, v in versions.versions().items():
        if v["boot"]["name"] == name and v["boot"]["sha1"] == sha1:
            return key
    return None
