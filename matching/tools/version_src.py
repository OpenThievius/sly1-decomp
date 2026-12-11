# SPDX-License-Identifier: CC0-1.0
"""A version's own C: the functions whose bytes differ there from the shared C.

    python3 matching/tools/version_src.py unit src/game/binocucom.cpp
    python3 matching/tools/version_src.py unit src/eu/game/00134000/func_001365A8.cpp
    python3 matching/tools/version_src.py list [--version eu]

How a version's units are built is tools/version_units.py's: each shared file of src/ with the
version's macro defined, which selects the code the file writes for the version, and the version's
own definition files of the older form (src/<version>/<file>/) in place of the shared ones; the
whole files only it links (src/<version>/only/) are units of their own. The build of the game
composes the version's units from it too. This tool writes those units where the matching build
compiles and checks them (matching/build/<version>/versions/), and lists what the version has of
its own: its definitions (written in the shared files or in files of their own), its globals, the
whole files only it links (matching/config/<version>/files_only.tsv, with their sections' addresses
in that version, as layout/us/files.tsv lists a US file), and the functions only it has that are
not defined yet.
"""

import argparse
import re
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import asm_func  # noqa: E402
import version_units  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
ONLY_COLUMNS = ("text", "end", "rodata", "data", "bss", "except")
# The sections of a file only one version links, by the column of matching/config/<version>/files_only.tsv.
ONLY_SECTIONS = {".rodata": "rodata", ".data": "data", ".bss": "bss", ".gcc_except_table": "except"}


def only_table(key):
    return paths.table(key, "files_only.tsv")


def only_files(key):
    """{source path (relative to the root): {"text", "end", "rodata", "data", "bss", "except":
    the version's address or None}} of matching/config/<key>/files_only.tsv, the whole files only the
    version links."""
    path = only_table(key)
    if not path.exists():
        return {}
    out = {}
    for line in path.read_text().splitlines()[1:]:
        if not line.strip():
            continue
        f, *cols = line.split("\t")
        cols += [""] * (len(ONLY_COLUMNS) - len(cols))
        out[f] = dict(zip(ONLY_COLUMNS, (None if c in ("-", "") else int(c, 16) for c in cols)))
    return out


def only_definitions(key):
    """{func_<key>_XXXXXXXX: its file} of the functions the whole files only the version links define."""
    out = {}
    for f in only_files(key):
        path = ROOT / f
        if path.exists():
            out.update({m.group(1): path for m in version_units.definitions(path.read_text())})
    return out


def only_rows(key):
    """[(D_<key>_XXXXXXXX, address, section, source)] of the sections of the whole files only the
    version links: one per section the table gives, named by its start."""
    return [("D_%s_%08X" % (key, at), at, section, f)
            for f, row in sorted(only_files(key).items())
            for section, column in ONLY_SECTIONS.items() if (at := row[column]) is not None]


# The marker a whole file's original assembly takes, by its kind in original_asm.tsv (matching/tools/verify.py's
# rule): any other function of its range still to match is INCLUDE_ASM.
EXPECTED_MARKER = {"handwritten": "ASM_FUNC", "remnant": "LINKER_REMNANT"}


def only_problems(key):
    """What disagrees between the whole files only the version links, their table and the version's
    functions: a file without a row or a row without a file, a definition that is not a function of
    the file's .text range, a function of the range the file neither defines nor marks, a marker
    matching/config/<key>/original_asm.tsv does not classify as it says, a label included from the
    disassembly (its listing is US's: such a file's data is its own C)."""
    import classify_asm
    import todo
    table = only_files(key)
    found = {str(p.relative_to(ROOT)) for p in version_units.only_sources(key)}
    rel = only_table(key).relative_to(ROOT)
    problems = ["%s is not listed in %s" % (f, rel) for f in sorted(found - set(table))]
    problems += ["%s lists %s, which is not a file of src/%s/%s/" % (rel, f, key, version_units.ONLY)
                 for f in sorted(set(table) - found)]
    funcs = todo.functions(key)
    assembly = classify_asm.read_table(paths.table(key, "original_asm.tsv"))
    for f in sorted(set(table) & found):
        row, text = table[f], (ROOT / f).read_text()
        # the version's own name of each function of the range: its address name there
        inside = {"func_%s_%08X" % (key, a): n for n, a, *_ in funcs if row["text"] <= a < row["end"]}
        defined = {m.group(1) for m in version_units.definitions(text)}
        marked = {name: kind for kind, name in version_units.MARKER.findall(text)}
        problems += ["%s defines %s, which is not a function of its .text range in %s" % (f, name, rel)
                     for name in sorted(defined - set(inside))]
        for name, kind in sorted(marked.items()):
            if name not in inside:
                problems.append("%s marks %s, which is not a function of its .text range in %s" % (f, name, rel))
                continue
            want = EXPECTED_MARKER.get(assembly.get(inside[name]), "INCLUDE_ASM")
            if kind.replace("_AFTER_INIT", "") != want:
                problems.append("%s: %s(%s) should be %s(%s) (config/%s/original_asm.tsv)"
                                % (f, kind, name, want, name, key))
        problems += ["%s neither defines nor marks %s, a function of its .text range" % (f, name)
                     for name in sorted(set(inside) - defined - set(marked))]
        problems += ["%s includes %s from the disassembly, which a file only one version links cannot" % (f, label)
                     for label in re.findall(r"^INCLUDE_(?:RO)?DATA\((\w+)\);", text, re.M)]
    return problems


def only_dir(key):
    return version_units.VERSIONS / key / version_units.ONLY


def only_unit(path, key):
    """The translation unit of a whole file only the version links (version_units.only_text),
    written under matching/build/<key>/only/."""
    path = Path(path).resolve()
    out = paths.BUILD / key / version_units.ONLY / path.relative_to(only_dir(key))
    out.parent.mkdir(parents=True, exist_ok=True)
    text = version_units.only_text(path, key)
    if not out.exists() or out.read_text() != text:
        out.write_text(text)
    return out


def only_object(path, key):
    """Where the data check keeps the whole object of a file only the version links: next to its unit.
    matching/tools/padding.py reads its sections' alignment there, as it reads the US build's objects."""
    path = Path(path).resolve()
    return (paths.BUILD / key / version_units.ONLY / path.relative_to(only_dir(key))).with_suffix(".o")


def compile_only(path, key, obj, whole=False):
    """Compile a whole file only the version links to `obj`, as its own unit with its own flags
    (config/cflags.tsv's row for the file). whole: as the data check builds it, without
    -ffunction-sections and -fdata-sections."""
    asm_func.compile_file(only_unit(path, key), obj, source=path, whole=whole)


def only_here(key):
    """[(version's name, address, size, shared file)] of the game-code functions only the version has.

    The shared file is the one that holds the closest function before it that both versions have.
    """
    import todo
    rows = [l.split("\t") for l in (paths.table(key, "map.tsv")).read_text().splitlines()[1:]]
    game = [(r[2], r[3]) for r in todo.layout(key) if r[0] == "code" and r[5] == "src/game"]
    out, before = [], None
    for name, addr, size, us_name, us_addr, how in sorted(rows, key=lambda r: int(r[1], 16)):
        a = int(addr, 16)
        if us_name != "-":
            before = int(us_addr, 16)
        elif before is not None and any(s <= a < e for s, e in game):
            out.append((name, a, int(size), ROOT / todo.source_of(before)))
    return out


def own_files(key):
    """{version's own name: the shared files that may hold it} of every function only the version
    has, the libraries' too: the file of the closest function before it that both versions have,
    or, for one at a file's start, the file of the next such function."""
    import todo
    rows = sorted((l.split("\t") for l in (paths.table(key, "map.tsv")).read_text().splitlines()[1:]),
                  key=lambda r: int(r[1], 16))
    code = [(r[2], r[3]) for r in todo.layout(key) if r[0] == "code"]
    out, before, waiting = {}, None, []
    for name, addr, size, us_name, us_addr, how in rows:
        a = int(addr, 16)
        if us_name != "-":
            after = ROOT / todo.source_of(int(us_addr, 16))
            for own in waiting:
                out[own].add(after)
            waiting, before = [], int(us_addr, 16)
        elif before is not None and any(s <= a < e for s, e in code):
            own = "func_%s_%08X" % (key, a)
            out[own] = {ROOT / todo.source_of(before)}
            waiting.append(own)
    return out


def unit(shared, key, trying=None, keep_data=False):
    """The translation unit the version builds for a shared file: written under build/<version>/versions/.
    Returns its path and the names of the version's own definitions in it: its own files', and what
    the shared file writes for it alone (version_units.own_inline).

    trying: {function: file}, definitions kept elsewhere (a worker's folder) that take their place too.
    keep_data: the unit that checks the version's data (matching/tools/data_check.py), which keeps the
    retail data the file includes (version_units.unit_text); it is written under data/.
    """
    shared = Path(shared).resolve()
    rel = shared.relative_to(ROOT / "src")
    mine = version_units.mine(shared, key)
    mine.update(trying or {})
    out = paths.BUILD / key / "versions" / ("try" if trying else "data" if keep_data else "") / rel
    out.parent.mkdir(parents=True, exist_ok=True)
    text = version_units.unit_text(shared, mine, key, keep_data)
    if not out.exists() or out.read_text() != text:
        out.write_text(text)
    return out, sorted(set(mine) | set(version_units.own_inline(shared, key)))


def compile_unit(shared, key, obj, keep_data=False, whole=False):
    """Compile the version's unit for a shared file to `obj`, with the shared file's flags. Returns its own
    definitions. keep_data and whole build the unit as the data check does: as the file is built whole,
    with the data it includes."""
    path, mine = unit(shared, key, keep_data=keep_data)
    asm_func.compile_file(path, obj, source=shared, whole=whole)
    return mine


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = parser.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("unit", help="write the unit a version builds for a shared file (or for the shared "
                                    "file of a definition of src/<version>/), or for a whole file only the "
                                    "version links")
    p.add_argument("path")
    p.add_argument("--version", default="eu", help="the version of a shared file's unit")
    p = sub.add_parser("list", help="the version's own definitions, the whole files only it links included")
    p.add_argument("--version", default="eu")
    p = sub.add_parser("data", help="the version's own globals, and the shared file each is defined in")
    p.add_argument("--version", default="eu")
    p = sub.add_parser("todo", help="the functions only the version has, not yet defined, with their tags")
    p.add_argument("--version", default="eu")
    args = parser.parse_args(argv)
    if args.cmd == "unit" and version_units.only_of(args.path):
        print(only_unit(args.path, version_units.only_of(args.path)).relative_to(ROOT))
    elif args.cmd == "unit":
        own = version_units.version_of(args.path)
        key = own[0] if own else args.version
        out, mine = unit(version_units.unit_of(args.path), key)
        print("%s: %s" % (out.relative_to(ROOT), ", ".join(mine)))
    elif args.cmd == "list":
        for name, path in {**version_units.own_definitions(args.version), **only_definitions(args.version)}.items():
            print("%s\t%s" % (name, path.relative_to(ROOT)))
    elif args.cmd == "data":
        for name, path in version_units.own_definitions(args.version).items():
            if version_units.DATA_NAME.match(name) or version_units.OWN_DATA.match(name):
                print("%s\t%s" % (name, path.relative_to(ROOT)))
    else:
        import classify_asm
        import todo
        bodies = todo.bodies(args.version)
        done = version_units.own_definitions(args.version)
        assembly = classify_asm.read_table(paths.table(args.version, "original_asm.tsv"))
        for name, addr, size, shared in only_here(args.version):
            own = "func_%s_%08X" % (args.version, addr)
            if own not in done and assembly.get(name) in (None, "inline"):
                tags = todo.tags_of(bodies.get(name, []), "code")
                if assembly.get(name) == "inline":
                    tags.add("inline")  # C with inline assembly: to match with the shared helpers
                tags = ",".join(sorted(tags)) or "none"
                print("%s\t%d\t%s\t%s" % (own, size, tags, shared.relative_to(ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
