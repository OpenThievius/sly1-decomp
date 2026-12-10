# SPDX-License-Identifier: CC0-1.0
"""The progress reports ByteMatch reads, and the README's table.

    python3 matching/tools/progress.py           # writes progress/<version>/report.json and the README table
    python3 matching/tools/progress.py --check   # fails when either is out of date (CI)

One report per version, in objdiff's report format, so that
https://bytematch.dev/OpenThievius/sly1-decomp shows it: CI uploads
progress/us/report.json as the artifact SCUS_971.98_report and
progress/eu/report.json as SCES_509.17_report.

Everything comes from committed tables, so CI can regenerate it with no disc
and no compiler: the functions of each version (matching/config/<version>/functions.tsv),
what src/ defines (a US function is finished when src/ defines it and the build
links it), and PAL's check of that C (matching/config/eu/c_status.tsv, from
matching/tools/version_check.py), what each part of the executable is
(matching/config/<version>/layout.tsv), and which functions are original assembly
(layout/us/original_asm.tsv, matching/tools/classify_asm.py).

A function that is original assembly counts as finished too: it was not made from C, so
there is nothing to match, and the build keeps its bytes from the disassembly. The exact C
matches are counted apart (exact_c() and the README table). A PAL function
is original assembly when its US counterpart (matching/config/eu/map.tsv) is.

Units follow that layout. Code units are the source files: each proved file of
layout/us/files.tsv (game/player, lib/cdvd...), and a 16 KiB window
(game/<window>, lib/<window>) for code no proved file holds yet; PAL's functions
take their US counterpart's file. A unit is complete when every function in it is.
Data units are the sections with bytes (data/<section>): they measure data, which comes from
the disassembly until C can place it (docs/ROADMAP.md). The US build's matched data is the
globals C defines (matching/config/us/c_data.tsv); PAL's is those of them whose bytes, with every
pointer translated, equal PAL's at their PAL address (matching/config/eu/c_data_status.tsv, from
matching/tools/data_check.py). PAL links no C, so none of it is complete data. Data that is original
assembly counts as matched too, as original-assembly functions do: the sections no compiler made
(matching/config/<version>/original_data.tsv, by hand; the .vutext section of VU microprograms).
So does the US build's alignment padding between the data it credits: zeros the assembler or
the linker put before a C section or global up to its alignment (matching/config/us/padding.tsv, and
matching/config/eu/padding.tsv between the data PAL matches, from matching/tools/padding.py, which says the rule).
Each unit is in one category, game, lib or data, and every category has its
own measures.
"""

import argparse
import json
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import classify_asm  # noqa: E402
import nonmatching  # noqa: E402
import todo  # noqa: E402
import version_check  # noqa: E402
import versions  # noqa: E402
import symbols  # noqa: E402


def us_counterparts():
    """PAL's functions by name, each to its US counterpart's (matching/config/eu/map.tsv)."""
    out = {}
    for line in (paths.table("eu", "map.tsv")).read_text().splitlines()[1:]:
        eu_name, _, _, us_name, _, _ = line.split("\t")
        if us_name != "-":
            out[eu_name] = us_name
    return out


def function_metadata(name, address, counterparts=None):
    """A function's metadata in the report: its address, and the readable name config/names/ gives
    it (docs/NAMING.md; a PAL function takes its US counterpart's) as the name to show. The
    function keeps its address name as its identity."""
    meta = {"virtual_address": str(address)}
    shown = symbols.readable((counterparts or {}).get(name, name))
    if shown and not shown.startswith("func_"):
        meta["demangled_name"] = shown
    return meta

ROOT = versions.ROOT
README = ROOT / "README.md"
BEGIN, END = "<!-- progress:begin (matching/tools/progress.py) -->", "<!-- progress:end -->"


def functions(key):
    rows = []
    for line in (paths.table(key, "functions.tsv")).read_text().splitlines()[1:]:
        name, addr, size, kind, _ = line.split("\t")
        rows.append((name, int(addr, 16), int(size)))
    return rows


def exact_c(key):
    """Names of the version's functions whose C builds the retail bytes."""
    done = set(version_check.defined_in_src())
    if key == "us":
        return done
    status = version_check.read_status()
    done |= set(version_check.only_eu())    # functions only PAL has, defined in matching/src/eu/
    return {eu for us, (eu, s, _) in status.items() if s == "match" and us in done}


def original_asm(key):
    """Names of the version's functions that are original assembly: layout/us/original_asm.tsv, and
    for PAL its counterparts of those and matching/config/eu/original_asm.tsv (the functions only PAL has)."""
    listed = classify_asm.read_table()
    if key == "us":
        return set(listed)
    own = set(classify_asm.read_table(classify_asm.EU_TABLE))
    return own | {eu for us, eu in version_check.eu_names().items() if us in listed}


def inline_asm(key):
    """Names of the version's functions that are C with inline assembly (kind `inline` of
    layout/us/original_asm.tsv, and for PAL its counterparts and matching/config/eu/original_asm.tsv's)."""
    kinds = classify_asm.read_table()
    listed = {n for n, k in kinds.items() if k == "inline"}
    if key == "us":
        return listed
    own = {n for n, k in classify_asm.read_table(classify_asm.EU_TABLE).items() if k == "inline"}
    return own | {eu for us, eu in version_check.eu_names().items() if us in listed}


def finished(key):
    """Names of the version's functions that count as matched: exact C, or original assembly."""
    both = set(version_check.defined_in_src()) & set(classify_asm.read_table())
    if both:
        raise SystemExit("error: %s is in layout/us/original_asm.tsv and defined in src/; "
                         "a function is one or the other" % ", ".join(sorted(both)))
    return exact_c(key) | (original_asm(key) - inline_asm(key))


def fuzzy(key):
    """{function name in the version's report: share of retail's bytes} of its staged near misses.

    matching/tools/nonmatching.py writes the verdicts; a near miss stays below 100 and a matched function's
    staged file is left over, not counted.
    """
    names = {us: eu for us, (eu, _, _) in version_check.read_status().items()}
    out = {}
    for (version, func), path in nonmatching.staged().items():
        if version != key or nonmatching.matched(version, func):
            continue
        name = func if key == "us" else (
            "func_" + func[len("func_eu_"):] if func.startswith("func_eu_") else names.get(func))
        if name:
            out[name] = nonmatching.share(path)
    return out


def c_data(key):
    """[(address, size)] of the globals C defines whose bytes are retail's in the version.

    The primary version: every global of matching/config/<key>/c_data.tsv, from the last build that printed
    MATCH. PAL: the globals of that table that matching/tools/data_check.py found equal to PAL's bytes at
    their PAL address, and the sections of the whole files only PAL links that it found equal
    (D_eu_XXXXXXXX, matching/config/eu/files_only.tsv) (matching/config/eu/c_data_status.tsv, `match` rows)."""
    path = paths.table("us", "c_data.tsv")
    if key == versions.primary():
        if not path.exists():
            return []
        rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l]
        return [(int(a, 16), int(s)) for _n, a, s, _sec, _o in rows]
    import data_check
    return [(int(a, 16), size) for a, size, status, _n in data_check.read_status().values()
            if status == "match"] if key == "eu" else []


def original_data(key):
    """[(address, size)] of the data that is original assembly: matching/config/<key>/original_data.tsv."""
    path = paths.table(key, "original_data.tsv")
    if not path.exists():
        return []
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l]
    return [(int(r[1], 16), int(r[2])) for r in rows]


def padding(key):
    """[(address, size)] of the alignment padding between credited data: matching/config/us/padding.tsv
    (matching/tools/padding.py) in the primary version, matching/config/eu/padding.tsv in PAL (between the globals
    it credits at their PAL addresses)."""
    import padding as pad
    return pad.read_table(pad.table_path(key))


def measures(funcs, done, linked, data=0, near=None, data_done=0):
    """objdiff's measures of some functions and some bytes of data (data_done of them matched).

    fuzzy_match_percent also credits each near miss (near: {name: share}) with its share of bytes;
    `_fuzzy_code` carries those bytes to the totals and is not written.
    """
    near = near or {}
    total = sum(s for _, _, s in funcs)
    matched = sum(s for n, _, s in funcs if n in done)
    count = sum(1 for n, _, _ in funcs if n in done)
    close = matched + sum(s * near[n] / 100.0 for n, _, s in funcs if n not in done and n in near)
    pct = lambda a, b: (100.0 * a / b) if b else 100.0
    return {
        "_fuzzy_code": close,
        "fuzzy_match_percent": pct(close, total),
        "total_code": str(total),
        "matched_code": str(matched),
        "matched_code_percent": pct(matched, total),
        "total_data": str(data),
        "matched_data": str(data_done),
        "matched_data_percent": pct(data_done, data),
        "total_functions": len(funcs),
        "matched_functions": count,
        "matched_functions_percent": pct(count, len(funcs)),
        "complete_code": str(matched if linked else 0),
        "complete_code_percent": pct(matched if linked else 0, total),
        "complete_data": str(data_done if linked else 0),
        "complete_data_percent": pct(data_done if linked else 0, data),
    }


def add(into, m, close):
    """Sums one unit's measures into a total (percentages are recomputed by finish())."""
    for k in ("total_code", "matched_code", "total_data", "matched_data", "complete_code", "complete_data"):
        into[k] = str(int(into.get(k, "0")) + int(m[k]))
    into["_fuzzy_code"] = into.get("_fuzzy_code", 0.0) + close
    for k in ("total_functions", "matched_functions", "total_units", "complete_units"):
        into[k] = into.get(k, 0) + m[k]


def finish(m):
    pct = lambda a, b: (100.0 * int(a) / int(b)) if int(b) else 100.0
    close = m.pop("_fuzzy_code", None)
    m["matched_code_percent"] = pct(m["matched_code"], m["total_code"])
    m["fuzzy_match_percent"] = (100.0 * close / int(m["total_code"]) if int(m["total_code"]) else 100.0) \
        if close is not None else m["matched_code_percent"]
    m["matched_data_percent"] = pct(m["matched_data"], m["total_data"])
    m["matched_functions_percent"] = pct(m["matched_functions"], m["total_functions"])
    m["complete_code_percent"] = pct(m["complete_code"], m["total_code"])
    m["complete_data_percent"] = pct(m["complete_data"], m["total_data"])
    return m


CATEGORIES = {"game": "Game code", "lib": "Libraries", "data": "Data"}


def proved_files():
    """[(start, end, path)] of the proved source files (layout/us/files.tsv), by start address."""
    path = paths.table("us", "files.tsv")
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l] if path.exists() else []
    return sorted((int(r[1], 16), int(r[2], 16), r[0]) for r in rows if int(r[2], 16) > int(r[1], 16))


def unit_of(key):
    """A function's unit: (start, source path) of the proved file that holds it, else its 16 KiB window
    (start, None). PAL's functions take their US counterpart's file (matching/config/eu/map.tsv); one only
    PAL has takes the file of the closest paired function before it, or the whole file only PAL links
    whose range holds it (matching/config/eu/files_only.tsv), placed after that function's file."""
    files = proved_files()
    starts = [f[0] for f in files]
    import bisect
    import version_src

    def by_us(addr):
        i = bisect.bisect_right(starts, addr) - 1
        if i >= 0 and files[i][0] <= addr < files[i][1]:
            return files[i][0], files[i][2]
        return None

    if key == versions.primary():
        return lambda name, addr: by_us(addr) or (todo.window_of(addr), None)
    pair = {}
    for line in (paths.table(key, "map.tsv")).read_text().splitlines()[1:]:
        eu_name, eu_addr, _s, _us_name, us_addr, _how = line.split("\t")
        if us_addr != "-":
            pair[int(eu_addr, 16)] = int(us_addr, 16)
    paired = sorted(pair)
    only = [(r["text"], r["end"], f) for f, r in version_src.only_files(key).items()]

    def lookup(name, addr):
        us = pair.get(addr)
        if us is None:
            i = bisect.bisect_right(paired, addr) - 1
            us = pair[paired[i]] if i >= 0 else None
            own = next((f for s, e, f in only if s <= addr < e), None)
            if own is not None:
                found = by_us(us) if us is not None else None
                return (found[0] if found else us or 0), own
        found = by_us(us) if us is not None else None
        return found or (todo.window_of(addr), None)
    return lookup


def report(key):
    funcs = functions(key)
    done = finished(key)
    linked = key == versions.primary()
    near = fuzzy(key)
    globals_ = c_data(key) + original_data(key) + padding(key)
    unit = unit_of(key)
    counterparts = us_counterparts() if key == "eu" else None
    units = []
    for kind, name, start, end, category, folder in todo.layout(key):
        if kind == "data":
            mine = sum(s for a, s in globals_ if start <= a < end)
            m = measures([], done, linked, end - start, data_done=mine)
            m["total_units"], m["complete_units"] = 1, 1 if linked and mine == end - start else 0
            units.append((category, m.pop("_fuzzy_code"), {"name": "data/%s" % name, "measures": m,
                                     "metadata": {"complete": False, "progress_categories": [category]}}))
            continue
        # A unit is a proved source file (layout/us/files.tsv); code no file holds yet keeps its
        # 16 KiB window.
        groups = {}
        for f in funcs:
            if start <= f[1] < end:
                groups.setdefault(unit(f[0], f[1]), []).append(f)
        for ustart, source in sorted(groups, key=lambda g: (g[0], g[1] or "")):
            members = groups[(ustart, source)]
            m = measures(members, done, linked, near=near)
            close = m.pop("_fuzzy_code")
            complete = linked and all(n in done for n, _, _ in members)
            m["total_units"], m["complete_units"] = 1, 1 if complete else 0
            meta = {"complete": complete, "progress_categories": [category]}
            if source is None:
                source = "%s/%08X.cpp" % (folder, ustart)
                label = "%s/%08X" % (name, ustart)
            else:
                label = "%s/%s" % (name, Path(source).stem)
            if (ROOT / source).exists():
                meta["source_path"] = source
            units.append((category, close, {
                "name": label,
                "measures": m,
                "functions": [{"name": n, "size": str(s), "fuzzy_match_percent": 100.0 if n in done else near.get(n, 0.0),
                               "address": str(a - members[0][1]), "metadata": function_metadata(n, a, counterparts)}
                              for n, a, s in members],
                "metadata": meta,
            }))
    placed = sum(len(u.get("functions", [])) for _, _, u in units)
    if placed != len(funcs):
        raise SystemExit("error: config/%s/layout.tsv places %d of %d functions" % (key, placed, len(funcs)))
    top, cats = {}, {c: {} for c in CATEGORIES}
    for category, close, u in units:
        add(top, u["measures"], close)
        add(cats[category], u["measures"], close)
    return {"measures": finish(dict(measures([], done, linked), **top)), "units": [u for _, _, u in units],
            "version": 2,
            "categories": [{"id": c, "name": CATEGORIES[c], "measures": finish(dict(measures([], done, linked), **cats[c]))}
                           for c in CATEGORIES]}


BYTEMATCH = "https://bytematch.dev/OpenThievius/sly1-decomp"


def badge(serial, label, measure):
    return "[![%s](%s.svg?mode=shield&label=%s&measure=%s&version=%s)](%s/%s)" % (
        label, BYTEMATCH, label, measure, serial, BYTEMATCH, serial)


def readme_table(reports):
    """The README's progress table: ByteMatch's live badges, and the numbers of the committed reports."""
    lines = [BEGIN,
             "| Version | Region | Target | Code | Functions | In the committed report |",
             "|---|---|---|---|---|---|"]
    for key, r in reports.items():
        v = versions.get(key)
        m = r["measures"]
        asm = original_asm(key)
        inline = asm & inline_asm(key)
        lines.append("| v1.00 | %s | `%s` | %s | %s | %s of %s functions, %.2f%% of code (%s exact C, %s original assembly; %s C with inline assembly to match) |" % (
            v["region"], v["serial"],
            badge(v["serial"], "Code", "matched_code_percent"), badge(v["serial"], "Functions", "matched_functions"),
            format(m["matched_functions"], ","), format(m["total_functions"], ","), m["matched_code_percent"],
            format(len(exact_c(key)), ","), format(len(asm - inline), ","), format(len(inline), ",")))
    lines.append("")
    lines.append("A US function counts when the build links its C and still prints `MATCH`; a PAL function "
                 "when that same C also builds PAL's bytes at its counterpart (`matching/tools/version_check.py`). "
                 "Original assembly (hand-written code and the linker's leftovers, `matching/docs/ASM_CLASSIFICATION.md`) "
                 "counts as finished too and is shown apart from the exact C. C with inline assembly "
                 "(compiled C around a few instructions the compiler cannot emit) is C still to match, "
                 "with shared helpers (AGENTS.md).")
    lines.append(END)
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)

    problems = 0
    if version_check.check_current():
        problems += 1
    if args.check and nonmatching.check_current():
        problems += 1
    keys = [k for k, v in versions.versions().items() if v["role"] != "reference"]
    reports = {k: report(k) for k in keys}
    for key, r in reports.items():
        path = ROOT / "progress" / key / "report.json"
        text = json.dumps(r, indent=1) + "\n"
        if args.check:
            if not path.exists() or path.read_text() != text:
                print("stale: %s (run python3 matching/tools/progress.py)" % path.relative_to(ROOT))
                problems += 1
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
            m = r["measures"]
            print("%s: %d of %d functions, %.2f%% of code" % (key, m["matched_functions"], m["total_functions"],
                                                              m["matched_code_percent"]))
    readme = README.read_text()
    if BEGIN in readme and END in readme:
        new = readme.split(BEGIN)[0] + readme_table(reports) + readme.split(END, 1)[1]
        if new != readme:
            if args.check:
                print("stale: README.md progress table (run python3 matching/tools/progress.py)")
                problems += 1
            else:
                README.write_text(new)
    elif args.check:
        print("README.md has no progress table markers")
        problems += 1
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
