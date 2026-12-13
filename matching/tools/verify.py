# SPDX-License-Identifier: CC0-1.0
"""Build a version's executable and check that it is retail's, byte for byte.

    python3 matching/tools/verify.py [--version us] [-j N]

Rebuilds it (matching/tools/rebuild.py) and compares the executable with your retail
one (matching/config/versions.json). It ends with one line:

    MATCH: matching/build/us/SCUS_971.98 sha1 57dc305db57932ad3f1122966cdb695d2e62a47a with N functions from C

or DIFFER, with the first differing offset, and exits with 1. Notes before it
say where the source no longer has retail's shape (matching/tools/c_layout.py). PAL
(--version eu) links PAL's units of the same C (matching/tools/rebuild.py).
Before building, it checks that each whole file's assembly markers agree with
matching/layout/us/original_asm.tsv. On MATCH it records the C's globals
(matching/config/<version>/c_data.tsv) and the padding between them
(matching/config/<version>/padding.tsv),
which matching/tools/progress.py counts as matched data.
"""

import argparse
import hashlib
import os
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import asm_func  # noqa: E402
import build  # noqa: E402
import rebuild  # noqa: E402
import classify_asm  # noqa: E402
import markers  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT


def included_asm():
    """The functions the whole files (matching/layout/us/files.tsv) include with INCLUDE_ASM."""
    names = set()
    for line in (paths.table("us", "files.tsv")).read_text().splitlines()[1:]:
        names |= set(asm_func.included(markers.text(ROOT / line.split("\t")[0])))
    return names


def asm_functions(key):
    """The functions of the whole files that are not C, under the version's names: the original
    assembly (matching/layout/us/original_asm.tsv, and the version's own) and those included with
    INCLUDE_ASM."""
    if key == versions.primary():
        return set(classify_asm.read_table()) | included_asm()
    import version_units
    address = version_units.version_layout(key)
    return set(rebuild.flow_of(key).original_asm()) | {"func_%08X" % address[n] for n in included_asm() if n in address}


EXPECTED_MARKER = {"handwritten": "ASM_FUNC", "inline": "INCLUDE_ASM", "remnant": "LINKER_REMNANT"}


def marker_errors(files=None, table=None):
    """The inclusions of the whole files whose marker disagrees with matching/layout/us/original_asm.tsv:
    ASM_FUNC for hand-written assembly, LINKER_REMNANT for a linker's leftover, INCLUDE_ASM for a
    function still to match (matching/include/asm_func.h)."""
    table = classify_asm.read_table() if table is None else table
    if files is None:
        files = [(line.split("\t")[0], markers.text(ROOT / line.split("\t")[0]))
                 for line in (paths.table("us", "files.tsv")).read_text().splitlines()[1:]]
    errors = []
    for path, text in files:
        for marker, name in asm_func.markers(text):
            want = EXPECTED_MARKER.get(table.get(name), "INCLUDE_ASM")
            if marker.replace("_AFTER_INIT", "") != want:
                errors.append("%s: %s(%s) should be %s(%s) (matching/layout/us/original_asm.tsv)"
                              % (path, marker, name, want, name))
    return errors


def write_c_data(key, data_placed):
    """matching/config/<key>/c_data.tsv: every global a C file defines, in a build that printed MATCH
    (matching/tools/progress.py counts their bytes as matched data)."""
    rows = ["name\taddress\tsize\tsection\tsource"]
    listings = {}
    for addr, size, obj, section, name in sorted(data_placed):
        rel = Path(obj).relative_to(Path("build") / key)
        # A C++ file, or a C file (the toolchain's runtime, docs/TOOLCHAIN.md).
        source = next((rel.with_suffix(s) for s in (".cpp", ".c") if (ROOT / rel.with_suffix(s)).exists()),
                      rel.with_suffix(".cpp")).as_posix()
        if section in (".rodata", ".data"):
            # A whole file's section: the labels it includes from the disassembly are not C.
            text = markers.text(ROOT / source)
            included = asm_func.included_rodata(text) if section == ".rodata" else asm_func.included_data(text)
            if included:
                name_ = "rodata.rodata.s" if section == ".rodata" else "data.data.s"
                if name_ not in listings:
                    listings[name_] = (paths.ASM / key / "data" / name_).read_text()
                size -= sum(asm_func.label_size(listings[name_], label) for label in included)
        rows.append("%s\t%08X\t%d\t%s\t%s" % (name, addr, size, section, source))
    path = paths.table(key, "c_data.tsv")
    text = "\n".join(rows) + "\n"
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def first_difference(a, b):
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            return i
    return min(len(a), len(b)) if len(a) != len(b) else None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--version", default=versions.primary(), choices=sorted(versions.versions()))
    parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    args = parser.parse_args(argv)

    key = args.version
    v = versions.get(key)
    primary = key == versions.primary()
    if primary:
        errors = marker_errors()
        if errors:
            print("\n".join("error: " + e for e in errors))
            return 1
    try:
        flat, placed, data_placed = rebuild.rebuild(key, args.jobs)
    except build.BuildError as e:
        print("error: %s" % e)
        return 1

    built = flat.read_bytes()
    sha1 = hashlib.sha1(built).hexdigest()
    rel = flat.relative_to(ROOT)
    # A whole file also holds the assembly functions inside its range (matching/include/asm_func.h): the
    # original assembly, and the functions not matched yet. They are placed with it, but not C.
    asm = asm_functions(key)
    from_c = [p for p in placed if p[-1] not in asm]
    linked = (" with %d function%s from C" % (len(from_c), "" if len(from_c) == 1 else "s")) if from_c else ""
    if data_placed:
        linked += " and %d global%s" % (len(data_placed), "" if len(data_placed) == 1 else "s")
    import c_layout
    for text in c_layout.NOTES:
        print("note: %s" % text)
    if sha1 == v["boot"]["sha1"]:
        write_c_data(key, data_placed)
        import padding
        padding.write(key)  # the alignment padding between that data (matching/config/<key>/padding.tsv)
        print("MATCH: %s sha1 %s%s" % (rel, sha1, linked))
        return 0
    retail = paths.boot_path(key).read_bytes()
    at = first_difference(built, retail)
    print("DIFFER: %s sha1 %s, not %s (%d bytes against %d; first difference at file offset 0x%X)"
          % (rel, sha1, v["boot"]["sha1"], len(built), len(retail), at if at is not None else -1))
    return 1


if __name__ == "__main__":
    sys.exit(main())
