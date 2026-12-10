# SPDX-License-Identifier: CC0-1.0
"""A version's own C: the functions whose bytes differ there from the shared C.

    python3 matching/tools/version_src.py unit matching/src/eu/game/00134000/func_001365A8.cpp
    python3 matching/tools/version_src.py list [--version eu]

Every function has one C source for every version, its file in src/. Where a version's
bytes differ (a field offset, a constant, another callee, a byte read unsigned), that
version gets a definition of its own:

    matching/src/<version>/<path of the shared file without .cpp>/<function>.cpp

holding the function alone (with any declaration only it needs), under its US name. It is
built in the shared file's translation unit, in place of the shared definition, with the
shared file's flags: the version never builds a function with options or a context its
object did not have. The US build never sees these files (versions.sources()).

Code and data only a version has are named with its key, func_eu_XXXXXXXX and
D_eu_XXXXXXXX, and reach that address in that version alone (matching/tools/check.py). A
function only the version has is defined the same way, in the shared file whose
code it sits among (`todo` names it: the file of the closest function before it
that both versions have); having no shared definition to replace, it is added at
the end of that file's unit.

A whole object only one version links (a library the other does not) is a source
file of its own, not a definition of a shared file:

    matching/src/<version>/only/<path>.c (or .cpp)

listed in matching/config/<version>/files_only.tsv with its sections' addresses in that
version, as layout/us/files.tsv lists a US file. Its functions and globals are
named as the version's own (func_eu_XXXXXXXX, D_eu_XXXXXXXX); it is built as its
own unit with its own config/cflags.tsv row (only_unit), and the US build never
sees it. The folder `only` holds no shared file's definitions (no file of src/ is
src/only/), so overrides() and version_of() leave it out.
"""

import argparse
import re
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import layout_tables  # noqa: E402
import asm_func  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
VERSIONS = paths.VERSION_SRC
OWN_NAME = re.compile(r"^func_([a-z]+)_([0-9A-F]{8})$")  # a function only that version has: func_eu_001387C8
DATA_NAME = re.compile(r"^D_[0-9A-F]{8}$")  # a global both versions have: the version's own definition of it
ONLY = "only"   # matching/src/<version>/only/: the whole files only that version links
ONLY_COLUMNS = ("text", "end", "rodata", "data", "bss", "except")
# The sections of a file only one version links, by the column of matching/config/<version>/files_only.tsv.
ONLY_SECTIONS = {".rodata": "rodata", ".data": "data", ".bss": "bss", ".gcc_except_table": "except"}
MARKER = re.compile(r"^(INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?)\((\w+)\);", re.M)


class VersionSourceError(Exception):
    pass


def overrides(key):
    """{function: its definition file} for the version (the whole files only it links aside)."""
    base = VERSIONS / key
    if not base.exists():
        return {}
    return {p.stem: p for p in sorted(base.rglob("*.cpp")) if (base / ONLY) not in p.parents}


def version_of(path):
    """(version key, shared file) for a definition of matching/src/, or None for any other file (a
    whole file only one version links among them: only_of())."""
    path = Path(path).resolve()
    if VERSIONS not in path.parents or only_of(path):
        return None
    rel = path.relative_to(VERSIONS)
    if len(rel.parts) < 3:
        raise VersionSourceError("%s is not matching/src/<version>/<shared file>/<function>.cpp" % path)
    return rel.parts[0], ROOT / "src" / Path(*rel.parts[1:-1]).with_suffix(".cpp")


def only_of(path):
    """The version key of a whole file only that version links (matching/src/<key>/only/), or None."""
    path = Path(path).resolve()
    if VERSIONS not in path.parents:
        return None
    rel = path.relative_to(VERSIONS)
    return rel.parts[0] if len(rel.parts) > 2 and rel.parts[1] == ONLY else None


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
    import todo
    out = {}
    for f in only_files(key):
        path = ROOT / f
        if path.exists():
            out.update({m.group(1): path for m in todo.definitions(path.read_text())})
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
    base = VERSIONS / key / ONLY
    found = {str(p.relative_to(ROOT)) for p in base.rglob("*") if p.suffix in (".c", ".cpp")} if base.exists() else set()
    rel = only_table(key).relative_to(ROOT)
    problems = ["%s is not listed in %s" % (f, rel) for f in sorted(found - set(table))]
    problems += ["%s lists %s, which is not a file of matching/src/%s/%s/" % (rel, f, key, ONLY)
                 for f in sorted(set(table) - found)]
    funcs = todo.functions(key)
    assembly = classify_asm.read_table(paths.table(key, "original_asm.tsv"))
    for f in sorted(set(table) & found):
        row, text = table[f], (ROOT / f).read_text()
        # the version's own name of each function of the range: its address name there
        inside = {"func_%s_%08X" % (key, a): n for n, a, *_ in funcs if row["text"] <= a < row["end"]}
        defined = {m.group(1) for m in todo.definitions(text)}
        marked = {name: kind for kind, name in MARKER.findall(text)}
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


def only_unit(path, key):
    """The translation unit of a whole file only the version links: its text with VERSION_<KEY>
    defined and its markers left out (as unit_text leaves them out: the version's assembly is not
    linked with the C), written under build/<key>/only/."""
    path = Path(path).resolve()
    out = paths.BUILD / key / ONLY / path.relative_to(VERSIONS / key / ONLY)
    out.parent.mkdir(parents=True, exist_ok=True)
    text = "#define VERSION_%s 1\n" % key.upper() + MARKER.sub("", path.read_text())
    if not out.exists() or out.read_text() != text:
        out.write_text(text)
    return out


def only_object(path, key):
    """Where the data check keeps the whole object of a file only the version links: next to its unit.
    matching/tools/padding.py reads its sections' alignment there, as it reads the US build's objects."""
    path = Path(path).resolve()
    return (paths.BUILD / key / ONLY / path.relative_to(VERSIONS / key / ONLY)).with_suffix(".o")


def compile_only(path, key, obj, whole=False):
    """Compile a whole file only the version links to `obj`, as its own unit with its own flags
    (config/cflags.tsv's row for the file). whole: as the data check builds it, without
    -ffunction-sections and -fdata-sections."""
    asm_func.compile_file(only_unit(path, key), obj, source=path, whole=whole)


def skip(text, i):
    """The index after a comment, string or character literal that starts at i, or i."""
    if text.startswith("//", i):
        end = text.find("\n", i)
        return len(text) if end < 0 else end
    if text.startswith("/*", i):
        end = text.find("*/", i + 2)
        return len(text) if end < 0 else end + 2
    if text[i] in "\"'":
        j = i + 1
        while j < len(text) and text[j] != text[i]:
            j += 2 if text[j] == "\\" else 1
        return j + 1
    return i


def data_span(text, name):
    """(start, end) of the definition of the global `name` in a file's text: its first line to its
    closing `;`. A declaration (`extern` with no initial value) is not one, and neither is anything
    indented: only a definition at the file's top level, written under either of the global's names
    (`extern const char D_X[4] = "ab";` defines it, as C++ says)."""
    import symbols
    names = {name, symbols.canonical(name), symbols.readable(name)}
    pattern = re.compile(r"^(?!//|#|\s|/\*)(extern\b)?[^\n;(){}=]*?[\s*&](?:%s)\s*(?:\[[^\]\n]*\]\s*)*(=|;)"
                         % "|".join(re.escape(n) for n in sorted(names)), re.M)
    for m in pattern.finditer(text):
        if m.group(1) and m.group(2) == ";":
            continue        # a declaration
        i, depth = m.start(), 0
        while i < len(text):
            j = skip(text, i)
            if j != i:
                i = j
                continue
            if text[i] in "{[(":
                depth += 1
            elif text[i] in "}])":
                depth -= 1
            elif text[i] == ";" and depth == 0:
                return m.start(), i + 1
            i += 1
    raise VersionSourceError("no definition of the global %s" % name)


# A class's method or constructor as GCC 2.95 names it: Width__4Fonti is Font::Width,
# __10TextReaderPcP4Font a constructor of TextReader (the method's name, then the class's length
# and name, then the parameters).
MEMBER_SYMBOL = re.compile(r"^(\w*?)__(\d+)([A-Za-z_]\w*)$")


def member_of(name):
    """(class, method) of a function that layout/us/generated.tsv names by the compiler's symbol
    of a class's method or constructor (a constructor's method is its class), or None."""
    for sym, func in layout_tables.generated_functions().items():
        m = MEMBER_SYMBOL.match(sym)
        if func != name or not m or len(m.group(3)) < int(m.group(2)):
            continue
        cls = m.group(3)[:int(m.group(2))]
        return cls, m.group(1) or cls
    return None


def body_end(text, start):
    """The index after the closing brace of the body of the definition that starts at `start`,
    or None if a `;` comes first (a declaration)."""
    i, depth = start, 0
    while i < len(text):
        j = skip(text, i)
        if j != i:
            i = j
            continue
        if text[i] == ";" and depth == 0:
            return None
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return None


def definition_span(text, name):
    """(start, end) of the definition of `name` in a file's text: a function's first line to its
    closing brace, a global's (D_XXXXXXXX) to its `;`. A class's method or constructor, which the
    compiler names (layout/us/generated.tsv), is found as `Class::Method(` at a line's start."""
    import symbols
    import todo
    if DATA_NAME.match(symbols.canonical(name)):
        return data_span(text, name)
    name = symbols.canonical(name)      # the definition may be written by either name
    for m in todo.definitions(text):
        if m.group(1) != name:
            continue
        end = body_end(text, m.start())
        if end is not None:
            return m.start(), end
    member = member_of(name)
    if member is not None:
        pattern = re.compile(r"^(?!\s|//|#)[^;\n{}]*?\b%s::%s\s*\(" % tuple(re.escape(n) for n in member), re.M)
        spans = [(m.start(), body_end(text, m.start())) for m in pattern.finditer(text)]
        spans = [s for s in spans if s[1] is not None]
        if len(spans) == 1:
            return spans[0]
        if len(spans) > 1:
            raise VersionSourceError("%s::%s (%s) has more than one definition" % (member + (name,)))
    raise VersionSourceError("no definition of %s" % name)


def version_layout(key):
    """({function: its address in the version}, {own function: the shared function just before it}).

    Both from matching/config/<key>/map.tsv: a function both versions have under its US name, one only the
    version has under its own name (func_eu_XXXXXXXX), with the closest function before it that both
    versions have."""
    if key in _LAYOUTS:
        return _LAYOUTS[key]
    path = paths.table(key, "map.tsv")
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l] if path.exists() else []
    address, before, last = {}, {}, None
    for _name, addr, _size, us_name, *_rest in sorted(rows, key=lambda r: int(r[1], 16)):
        a = int(addr, 16)
        if us_name != "-":
            address[us_name] = a
            last = us_name
        else:
            own = "func_%s_%08X" % (key, a)
            address[own] = a
            before[own] = last
    _LAYOUTS[key] = address, before
    return _LAYOUTS[key]


_LAYOUTS = {}


def only_comments(text):
    """Whether text holds nothing but whitespace and comments."""
    i = 0
    while i < len(text):
        j = skip(text, i)
        if j != i and text[i] == "/":
            i = j
        elif text[i].isspace():
            i += 1
        else:
            return False
    return True


def unit_text(shared, definitions, key="eu", keep_data=False, lines_root=None):
    """The shared file's text with each function or global of `definitions` ({name: file}) defined by its file.

    The version's code decides the order of its functions where it differs from the shared file's:
    a run of definitions the version replaces, with nothing else between them, holds them in the
    order of their addresses in the version, and a function only the version has (OWN_NAME), which
    replaces nothing, goes right after the shared function just before it in the version
    (matching/config/<key>/map.tsv; several there in address order), or at the end when that function is
    not in this file. GCC writes a function's literals in the order it compiles them, so the
    version's .rodata follows its code only if its unit does.
    The unit starts by defining VERSION_EU (VERSION_<KEY>), so that a declaration whose type differs
    between the versions can say so (matching/docs/VERSIONS.md); it changes nothing else.

    lines_root: a directory the files lie in; when given, `#line` directives name each part's own
    file (relative to it) and line, so a compiler's messages point at the files (tools/modern_check.py).
    The units the build compiles have none.
    """
    def mark(path, line):
        return '#line %d "%s"\n' % (line, Path(path).relative_to(lines_root).as_posix()) if lines_root else ""

    text = "#define VERSION_%s 1\n" % key.upper() + mark(shared, 1) + Path(shared).read_text()
    # the line of the shared file a position of `text` is on, past the lines added before it
    added = 1 + bool(lines_root)
    address, before = version_layout(key)
    own = sorted(n for n in definitions if OWN_NAME.match(n))
    spans = sorted((definition_span(text, name), name) for name in definitions if name not in own)
    # each run of replaced functions with nothing between them gets its pieces in the version's order
    sources, run = {}, []
    for i, (span, name) in enumerate(spans + [((None, None), None)]):
        joined = run and name is not None and not DATA_NAME.match(name) \
            and only_comments(text[spans[i - 1][0][1]:span[0]])
        if not joined:
            names = [n for _s, n in run]
            order = sorted(names, key=lambda n: address.get(n, -1)) \
                if len(names) > 1 and all(n in address for n in names) else names
            sources.update({slot: definitions[n] for slot, n in zip(names, order)})
            run = []
        if name is not None and not DATA_NAME.match(name):
            run.append((span, name))
        elif name is not None:
            sources[name] = definitions[name]
    edits = [(start, end, 0, sources[name], True) for (start, end), name in spans]
    for name in own:
        try:
            at = definition_span(text, before.get(name))[1] if before.get(name) else None
        except VersionSourceError:
            at = None       # the function before it is in another file
        if at is not None:
            edits.append((at, at, address.get(name, 0), definitions[name], False))
    for start, end, _addr, path, replaces in sorted(edits, key=lambda e: (e[0], e[2]), reverse=True):
        piece = Path(path).read_text().rstrip() + "\n"
        if not replaces:
            piece = "\n\n" + mark(path, 1) + piece
            if lines_root:
                piece += mark(shared, text.count("\n", 0, end) + 1 - added)
        elif lines_root:
            piece = ("" if text[start - 1] == "\n" else "\n") + mark(path, 1) + piece \
                + mark(shared, text.count("\n", 0, end) + 1 - added)
        text = text[:start] + piece + text[end:]
    placed = {Path(e[3]) for e in edits if not e[4]}
    for name in own:
        if Path(definitions[name]) not in placed:
            text = text.rstrip("\n") + "\n\n" + mark(definitions[name], 1) + Path(definitions[name]).read_text().rstrip() + "\n"
    # A whole file includes US assembly (include/asm_func.h); the version's unit leaves it out, so
    # its C reaches those functions and data by name, at the version's addresses. A unit built to
    # check the version's data (keep_data) keeps the data it includes, which is part of the
    # sections it builds and is compared with the version's bytes like the C's own.
    kinds = "INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?"
    if not keep_data:
        kinds = "INCLUDE_(?:ASM|RODATA|DATA)|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?"
    # with line directives, a line left out stays as an empty line, so the lines after it keep their numbers
    return re.sub(r"^(?:%s)\(\w+\);\n" % kinds, "\n" if lines_root else "", text, flags=re.M)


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


def data_overrides(key):
    """{global: its definition file} of the version's own data (D_XXXXXXXX.cpp)."""
    return {n: p for n, p in overrides(key).items() if DATA_NAME.match(n)}


def has_own(shared, key):
    """Whether the version builds anything of its own in a shared file's unit: a function or a global
    it defines itself, or a declaration that reads VERSION_EU."""
    shared = Path(shared).resolve()
    return any(version_of(p)[1] == shared for p in overrides(key).values()) \
        or "VERSION_%s" % key.upper() in shared.read_text()


def unit(shared, key, trying=None, keep_data=False):
    """The translation unit the version builds for a shared file: written under build/<version>/versions/.

    trying: {function: file}, definitions kept elsewhere (a worker's folder) that take their place too.
    keep_data: the unit that checks the version's data (matching/tools/data_check.py), which keeps the
    retail data the file includes (unit_text); it is written under data/.
    """
    shared = Path(shared).resolve()
    rel = shared.relative_to(ROOT / "src")
    mine = {n: p for n, p in overrides(key).items() if version_of(p)[1] == shared}
    mine.update(trying or {})
    out = paths.BUILD / key / "versions" / ("try" if trying else "data" if keep_data else "") / rel
    out.parent.mkdir(parents=True, exist_ok=True)
    text = unit_text(shared, mine, key, keep_data)
    if not out.exists() or out.read_text() != text:
        out.write_text(text)
    return out, sorted(mine)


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
    p = sub.add_parser("unit", help="write the unit a version builds for a definition's shared file, "
                                    "or for a whole file only the version links")
    p.add_argument("path")
    p = sub.add_parser("list", help="the version's own definitions, the whole files only it links included")
    p.add_argument("--version", default="eu")
    p = sub.add_parser("data", help="the version's own globals, and the shared file each is defined in")
    p.add_argument("--version", default="eu")
    p = sub.add_parser("todo", help="the functions only the version has, not yet defined, with their tags")
    p.add_argument("--version", default="eu")
    args = parser.parse_args(argv)
    if args.cmd == "unit" and only_of(args.path):
        print(only_unit(args.path, only_of(args.path)).relative_to(ROOT))
    elif args.cmd == "unit":
        key, shared = version_of(args.path)
        out, mine = unit(shared, key)
        print("%s: %s" % (out.relative_to(ROOT), ", ".join(mine)))
    elif args.cmd == "list":
        for name, path in {**overrides(args.version), **only_definitions(args.version)}.items():
            print("%s\t%s" % (name, path.relative_to(ROOT)))
    elif args.cmd == "data":
        for name, path in data_overrides(args.version).items():
            print("%s\t%s" % (name, path.relative_to(ROOT)))
    else:
        import classify_asm
        import todo
        bodies = todo.bodies(args.version)
        done = overrides(args.version)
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
