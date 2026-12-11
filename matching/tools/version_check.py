# SPDX-License-Identifier: CC0-1.0
"""Check every C function of src/ at its PAL counterpart.

    python3 matching/tools/version_check.py [--check]

Each file of src/ is compiled once, as PAL's unit for it (tools/version_units.py), and each
function it defines is compared with PAL's at its counterpart (layout/eu/map.tsv), every address
translated as matching/tools/check.py does. A function written for PAL alone, under VERSION_EU in
its shared file or in a PAL definition file of its own (src/eu/), is noted `version-specific`. A
function only PAL has is noted `only in PAL`: defined in a shared file's unit, or in a whole file
only PAL links (src/eu/only/, matching/config/eu/files_only.tsv), built as its own unit.
The results go to matching/config/eu/c_status.tsv, one row per C function: `match`,
`differs` (PAL's bytes are not what this C builds), `absent` (PAL has no
counterpart) or `error` (the check could not place it). matching/tools/progress.py
counts PAL's finished functions from it. The globals C defines are checked the same way
(matching/tools/data_check.py, matching/config/eu/c_data_status.tsv).

--check needs no toolchain: it fails when a C function of src/ has no row, or
a row names a function src/ no longer defines, or a file PAL links still
defines in PAL's view a function PAL does not have (lacked_problems), or a
whole file only PAL links disagrees with its table (version_src.only_problems)
(CI runs it through matching/tools/progress.py --check).
"""

import argparse
import sys
import tempfile
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import version_src  # noqa: E402
import version_units  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
STATUS = paths.table("eu", "c_status.tsv")
HEADER = "us_name\teu_name\tstatus\tnote"


def read_status():
    if not STATUS.exists():
        return {}
    rows = {}
    for line in STATUS.read_text().splitlines()[1:]:
        us, eu, status, note = (line.split("\t") + [""])[:4]
        rows[us] = (eu, status, note)
    return rows


def defined_in_src():
    """{function name: source file} for every function src/ defines for US or the compiler makes
    for it."""
    import todo
    out = dict(todo.generated())
    for path in versions.sources():
        for m in version_units.definitions(path.read_text(), versions.primary()):
            out[m.group(1)] = path
    return out


def eu_names():
    out = {}
    for line in (paths.table("eu", "map.tsv")).read_text().splitlines()[1:]:
        eu_name, eu_addr, size, us_name, us_addr, how = line.split("\t")
        if us_name != "-":
            out[us_name] = eu_name
    return out


def only_eu():
    """{func_eu_XXXXXXXX: file} for the functions only PAL has that src/ defines: in a shared
    file (under VERSION_EU, or in a PAL definition file of src/eu/ built in its unit), or in a
    whole file only PAL links."""
    own = {n: p for n, p in version_units.own_definitions("eu").items() if version_units.OWN_NAME.match(n)}
    own.update(version_src.only_definitions("eu"))
    return own


def run():
    import check
    import compile as cc
    import elf
    defined = defined_in_src()
    names = eu_names()
    resolver = check.Resolver("eu")
    image = check.retail_image("eu")
    rows = {}
    by_file = {}
    for name, path in defined.items():
        by_file.setdefault(path, []).append(name)
    for name, path in only_eu().items():
        # Functions only PAL has: no US name; their PAL name is their address name. Each is built
        # in its shared file's unit, or in a whole file only PAL links, as that file's own unit.
        by_file.setdefault(path if version_units.only_of(path) else version_units.unit_of(path), []).append(name)
        names[name] = "func_" + name[len("func_eu_"):]
    for path, funcs in sorted(by_file.items()):
        with tempfile.TemporaryDirectory(prefix="sly1-vc-") as tmp:
            obj_path = Path(tmp) / "unit.o"
            if version_units.only_of(path):
                version_src.compile_only(path, "eu", obj_path)
                own = set(funcs)
            else:
                own = version_src.compile_unit(path, "eu", obj_path)
            obj = elf.Elf(obj_path.read_bytes())
        for name in sorted(funcs):
            if name not in names:
                rows[name] = ("-", "absent", "")
                continue
            try:
                r = check.check_function(obj, name, "eu", resolver, image)
            except KeyError as e:
                rows[name] = (names[name], "error", str(e).strip("'\""))
                continue
            status = {"EXACT": "match", "DIFFER": "differs"}.get(r["status"], "error")
            mark = "only in PAL" if version_units.OWN_NAME.match(name) else "version-specific" if name in own else ""
            note = ", ".join(n for n in (mark, r.get("note", "")) if n)
            rows[name] = (names[name], status, note)
    text = HEADER + "\n" + "".join("%s\t%s\t%s\t%s\n" % (n, *rows[n]) for n in sorted(rows))
    STATUS.write_text(text)
    counts = {}
    for _, status, _ in rows.values():
        counts[status] = counts.get(status, 0) + 1
    print("wrote %s: %s" % (STATUS.relative_to(ROOT), ", ".join("%d %s" % (v, k) for k, v in sorted(counts.items()))))
    import data_check
    return data_check.run()   # the globals C defines: matching/config/eu/c_data_status.tsv


def lacked_problems():
    """A function PAL does not have (no row of layout/eu/map.tsv pairs it) that PAL's view of a
    shared file it links still defines: the file writes it under `#ifndef VERSION_EU`, keeping its
    declaration outside where PAL's code still calls the function by that name (the function PAL
    has in its place, layout/eu/names.tsv). A class's method or constructor counts by its symbol
    (layout/us/generated.tsv)."""
    import layout_tables
    address, _before = version_units.version_layout("eu")
    us = layout_tables.read_functions(layout_tables.layout_dir(versions.primary()) / "functions.tsv")
    problems = []
    for path in version_units.linked_sources("eu"):
        seen = version_units.view(path.read_text(), "eu")
        names = {m.group(1) for m in version_units.definitions(seen)}
        # a method or constructor with one definition here: overloads of one name are not told apart
        names |= {n for n, member in version_units.members().items()
                  if len(version_units.member_spans(seen, member)) == 1}
        problems += ["PAL lacks %s, but %s does not leave it out under #ifndef VERSION_EU"
                     % (n, path.relative_to(ROOT) if ROOT in path.parents else path)
                     for n in sorted(names) if n in us and n not in address]
    return problems


def check_current():
    own_files = version_src.own_files("eu")
    defined = set(defined_in_src()) | set(only_eu())
    rows = set(read_status())
    problems = ["%s has no row in matching/config/eu/c_status.tsv (run matching/tools/version_check.py)" % n for n in sorted(defined - rows)]
    problems += ["matching/config/eu/c_status.tsv has %s, which src/ no longer defines" % n for n in sorted(rows - defined)]
    problems += ["%s defines %s, which its shared file does not" % (p.relative_to(ROOT), n)
                 for n, p in version_units.overrides("eu").items() if n not in defined and n not in version_units.data_overrides("eu")]
    problems += ["%s defines %s, which is not where PAL has a function of its own" % (p.relative_to(ROOT), n)
                 for n, p in only_eu().items()
                 if not version_units.only_of(p) and version_units.unit_of(p) not in own_files.get(n, ())]
    problems += lacked_problems()
    problems += version_src.only_problems("eu")
    for p in problems:
        print("stale: " + p)
    import data_check
    return 1 if problems or data_check.check_current() else 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    return check_current() if args.check else run()


if __name__ == "__main__":
    sys.exit(main())
