# SPDX-License-Identifier: CC0-1.0
"""A version's translation units: each shared file of src/ compiled with the version's macro
defined (docs/BUILDING.md, "The PAL version").

Every function has one C source for every version, its file in src/. Where a version's bytes
differ, the shared file says so under the version's macro, at the smallest unit that differs: a
type's fields in its header, a constant, a few lines of a body, or a whole definition
(`#ifdef VERSION_EU` / `#else` / `#endif`, the version's text first). A function or a global only
the version has is written at its place in the file under `#ifdef VERSION_EU`, one only the
primary has under `#ifndef VERSION_EU`. The version's unit for such a file is the file itself, with
`#define VERSION_<KEY> 1` before it; the tools read either version's view of it with active().

The older form, being retired file by file, gives a function or global whose bytes differ a
definition file of its own:

    src/<version>/<path of the shared file without .cpp>/<function>.cpp

holding the function alone (with any declaration only it needs), under its US name. It is built in
the shared file's translation unit, in place of the shared definition, with the shared file's
flags (unit_text): the version never builds a function with options or a context its object did
not have. A global the version holds differently is defined the same way (D_XXXXXXXX.cpp). The US
build never sees these files (versions.sources()). Both forms may be in one unit while a file
moves from the one to the other.

Code and data only a version has are named with its key, func_eu_XXXXXXXX and D_eu_XXXXXXXX. A
function only the version has, in the older form, is defined in the shared file whose code it sits
among; having no shared definition to replace, it goes after the function the version puts before
it.

A whole object only one version links (a library the other does not) is a source file of its own:

    src/<version>/only/<path>.c (or .cpp)

built as its own unit (only_text). Both builds read this module: the build of the game composes
each unit of a version from it (tools/build.py --version), and the matching build checks each
definition against that version's retail executable.
"""

import re
from pathlib import Path

import layout_tables
import symbols
import versions

ROOT = versions.ROOT
# A version's own definitions: src/<version>/.
VERSIONS = ROOT / "src"
OWN_NAME = re.compile(r"^func_([a-z]+)_([0-9A-F]{8})$")  # a function only that version has: func_eu_001387C8
DATA_NAME = re.compile(r"^D_[0-9A-F]{8}$")  # a global both versions have: the version's own definition of it
OWN_DATA = re.compile(r"^D_([a-z]+)_([0-9A-F]{8})$")  # a global only that version has: D_eu_00263710
ONLY = "only"   # src/<version>/only/: the whole files only that version links
MARKER = re.compile(r"^(INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?)\((\w+)\);", re.M)


class VersionSourceError(Exception):
    pass


def version_keys():
    """The versions that can have definitions of their own: every one but the primary."""
    return [k for k in versions.versions() if k != versions.primary()]


def built_keys():
    """The versions other than the primary that have a layout of their own (layout/<key>/), and so a
    build: PAL, not the prototype."""
    return [k for k in version_keys() if (layout_tables.layout_dir(k) / "files.tsv").exists()]


def linked(source, key):
    """Whether the version links a shared file of src/: a whole file of the primary's that the
    version's files.tsv lists too, or a file with data alone (no row in either). Every such file is
    built as the version's unit (unit_text), whether or not its text names the version: a type or a
    constant of a header may differ."""
    rel = str(Path(source).resolve().relative_to(ROOT))
    primary = layout_tables.read_whole_files(layout_tables.layout_dir(versions.primary()) / "files.tsv")
    return rel not in primary or rel in layout_tables.read_whole_files(layout_tables.layout_dir(key) / "files.tsv")


def linked_sources(key):
    """The shared files of src/ the version links (linked())."""
    return [s for s in versions.sources() if linked(s, key)]


def overrides(key):
    """{function: its definition file} for the version (the whole files only it links aside)."""
    base = VERSIONS / key
    if not base.exists():
        return {}
    return {p.stem: p for p in sorted(base.rglob("*.cpp")) if (base / ONLY) not in p.parents}


def version_of(path):
    """(version key, shared file) for a definition of src/<version>/, or None for any other file (a
    shared file, or a whole file only one version links: only_of())."""
    path = Path(path).resolve()
    if VERSIONS not in path.parents or only_of(path):
        return None
    rel = path.relative_to(VERSIONS)
    if rel.parts[0] not in version_keys():
        return None
    if len(rel.parts) < 3:
        raise VersionSourceError("%s is not src/<version>/<shared file>/<function>.cpp" % path)
    return rel.parts[0], ROOT / "src" / Path(*rel.parts[1:-1]).with_suffix(".cpp")


def unit_of(path):
    """The shared file a version's own definition is built in: its own file's shared file (src/<key>/),
    or the file itself where the shared file writes it (own_inline)."""
    own = version_of(path)
    return own[1] if own else Path(path).resolve()


def only_of(path):
    """The version key of a whole file only that version links (src/<key>/only/), or None."""
    path = Path(path).resolve()
    if VERSIONS not in path.parents:
        return None
    rel = path.relative_to(VERSIONS)
    return rel.parts[0] if len(rel.parts) > 2 and rel.parts[0] in version_keys() and rel.parts[1] == ONLY else None


def only_sources(key):
    """The whole files only the version links (src/<key>/only/)."""
    base = VERSIONS / key / ONLY
    return sorted(p for p in base.rglob("*") if p.suffix in (".c", ".cpp")) if base.exists() else []


def only_text(path, key, markers=False):
    """The translation unit of a whole file only the version links: its text with VERSION_<KEY>
    defined and its markers left out (as unit_text leaves them out: the version's assembly is not
    linked with the C), or kept (markers: the matching build's unit, which includes them)."""
    text = Path(path).read_text()
    return "#define VERSION_%s 1\n" % key.upper() + (text if markers else MARKER.sub("", text))


# A preprocessor conditional, and the macro a version's code is written under (VERSION_EU).
DIRECTIVE = re.compile(r"^[ \t]*#[ \t]*(ifdef|ifndef|if|elif|else|endif)\b([^\n]*)")
VERSION_MACRO = re.compile(r"^VERSION_[A-Z0-9_]+$")


def version_condition(kind, rest):
    """(macro, whether the branch is taken when it is defined) of a directive that tests a version's
    macro alone (`#ifdef VERSION_EU`, `#ifndef VERSION_EU`, `#if defined(VERSION_EU)`, `#if
    !defined VERSION_EU`), or None for any other."""
    rest = re.sub(r"//.*|/\*.*?\*/", "", rest).strip()
    if kind in ("ifdef", "ifndef"):
        return (rest, kind == "ifdef") if VERSION_MACRO.match(rest) else None
    m = re.match(r"^(!?)\s*defined\s*(?:\(\s*(\w+)\s*\)|(\w+))$", rest)
    if kind == "if" and m and VERSION_MACRO.match(m.group(2) or m.group(3)):
        return m.group(2) or m.group(3), not m.group(1)
    return None


def comment_after(line, inside):
    """Whether a `/* */` comment is open at the end of `line`, given whether one was at its start
    (strings, characters and `//` comments skipped)."""
    i = 0
    while i < len(line):
        if inside:
            end = line.find("*/", i)
            if end < 0:
                return True
            inside, i = False, end + 2
        elif line.startswith("//", i):
            return False
        elif line.startswith("/*", i):
            inside, i = True, i + 2
        elif line[i] in "\"'":
            j = i + 1
            while j < len(line) and line[j] not in (line[i], "\n"):
                j += 2 if line[j] == "\\" else 1
            i = j + 1
        else:
            i += 1
    return inside


def active(text, key):
    """The text as the version's compiler sees it, at the same offsets: every line of a branch a
    version conditional leaves out for the version, and the conditional's own directives, are
    blanked (each character but the newline turned to a space). The version's macro is defined in
    every version but the primary (VERSION_EU in PAL's units). Any other conditional is kept with
    both its branches, and a line inside a `/* */` comment is no directive. A version conditional
    is written with #ifdef, #ifndef or #if defined() of the macro alone, on one line, and an
    optional #else; anything else naming a version's macro is an error."""
    defined = None if key == versions.primary() else "VERSION_%s" % key.upper()
    out, stack, live, inside = [], [], True, False
    lines = text.splitlines(True)
    for number, line in enumerate(lines, 1):
        m = None if inside else DIRECTIVE.match(line)
        inside = comment_after(line, inside)
        keep = live
        if m:
            kind, rest = m.groups()
            whole, at = line.rstrip("\n"), number
            while whole.endswith("\\") and at < len(lines):
                whole, at = whole[:-1] + lines[at].rstrip("\n"), at + 1
            if at != number and "VERSION_" in whole:
                raise VersionSourceError("line %d: write a version conditional on one line, without a "
                                         "backslash: %s" % (number, line.strip()))
            cond = version_condition(kind, rest) if kind in ("if", "ifdef", "ifndef") else None
            if cond is None and "VERSION_" in re.sub(r"//.*|/\*.*?\*/", "", rest):
                raise VersionSourceError("line %d: test a version's macro alone, with #ifdef, #ifndef or "
                                         "#if defined(), and #else: %s" % (number, line.strip()))
            if kind in ("if", "ifdef", "ifndef"):
                stack.append((cond, live))
                if cond:
                    live = live and (cond[0] == defined) == cond[1]
            elif not stack:
                raise VersionSourceError("line %d: #%s without #if" % (number, kind))
            elif kind == "endif":
                cond, live = stack.pop()
            elif stack[-1][0]:
                if kind == "elif":
                    raise VersionSourceError("line %d: a version conditional takes #else, not #elif" % number)
                cond, outer = stack[-1]
                live = outer and (cond[0] == defined) != cond[1]
            if cond:
                keep = False
        out.append(line if keep else re.sub(r"[^\n]", " ", line))
    if stack:
        raise VersionSourceError("an #if without #endif")
    return "".join(out)


def view(text, key):
    """active(text, key), or the text itself where it holds no version conditional or no key is given."""
    return active(text, key) if key is not None and "VERSION_" in text else text


DEFINITION = re.compile(r"^(?!\s)(?!.*;\s*$)(?:extern \"C\" )?[A-Za-z_][\w \t\*&:<>,]*?\b(\w+)\s*\((?:[^;\n]*$|[^;\n]*\)\s*\{.*$)", re.M)
TYPE_LINE = re.compile(r"(?:struct|union|class|enum|typedef)\b")


class Definition:
    """A DEFINITION match whose group(1) is the function's address name, whether the source wrote it
    that way or by its readable name (tools/symbols.py); everything else is the match's."""

    def __init__(self, match):
        self.match = match
        self.name = symbols.canonical(match.group(1))

    def group(self, *groups):
        return self.name if groups == (1,) else self.match.group(*groups)

    def __getattr__(self, attr):
        return getattr(self.match, attr)


def definitions(text, key=None):
    """The DEFINITION matches of `text` that open a body: a signature that runs over several
    lines is a definition only if a `{` comes before any `;` (else it is a declaration). With a
    version key, only those the version compiles (active())."""
    text = view(text, key)
    for m in DEFINITION.finditer(text):
        d = Definition(m)
        address = d.name.startswith("func_")
        # A class, struct or typedef line is a definition only where it returns a type by an
        # address name (`struct Obj* func_X(...)`), not where it declares the type.
        line = m.group(0).split("\n", 1)[0]
        if TYPE_LINE.match(line) and not re.search(r"\bfunc_", symbols.normalize(line)):
            continue
        brace, semi = text.find("{", m.start()), text.find(";", m.start())
        # A class's own constructor or method (`Node::Node()`) is named by the compiler: a whole
        # file's takes retail's name from layout/us/generated.tsv.
        member = text[:m.start(1)].endswith("::") and not address
        # An inline helper (static inline in a C file such as src/sdk/divide.c, inline in C++) is
        # compiled into its callers only.
        helper = m.group(0).startswith(("static inline ", "static __inline__ ", "inline ")) and not address
        # A template's parameter list (`template <s32 (*Call)(s32)>`) is not a function.
        if line.startswith("template"):
            continue
        # An `extern "C"` routine under the name the compiler calls it by (__dynamic_cast) takes
        # retail's name from layout/us/generated.tsv, as a member does.
        runtime = m.group(0).startswith('extern "C" ') and not address
        if brace >= 0 and (semi < 0 or brace < semi) and not member and not helper and not runtime:
            yield d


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


def data_span(text, name, key=None):
    """(start, end) of the definition of the global `name` in a file's text: its first line to its
    closing `;`. A declaration (`extern` with no initial value) is not one, and neither is anything
    indented: only a definition at the file's top level, written under either of the global's names
    (`extern const char D_X[4] = "ab";` defines it, as C++ says). With a version key, only one the
    version compiles (active())."""
    text = view(text, key)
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


def members():
    """{function: (class, method)} of the functions layout/us/generated.tsv names by the compiler's
    symbol of a class's method or constructor (a constructor's method is its class)."""
    global _MEMBERS
    if _MEMBERS is None:
        _MEMBERS = {}
        rows = layout_tables.read_generated(layout_tables.layout_dir(versions.primary()) / "generated.tsv")
        for _file, sym, func in rows:
            m = MEMBER_SYMBOL.match(sym)
            if m and len(m.group(3)) >= int(m.group(2)) and func not in _MEMBERS:
                cls = m.group(3)[:int(m.group(2))]
                _MEMBERS[func] = cls, m.group(1) or cls
    return _MEMBERS


_MEMBERS = None


def member_of(name):
    """(class, method) of a function that layout/us/generated.tsv names by the compiler's symbol
    of a class's method or constructor (a constructor's method is its class), or None."""
    return members().get(name)


def member_spans(text, member):
    """[(start, end)] of the definitions of a class's method (or constructor) in a file's text,
    `Class::Method(` at a line's start, each overload one."""
    pattern = re.compile(r"^(?!\s|//|#)[^;\n{}]*?\b%s::%s\s*\(" % tuple(re.escape(n) for n in member), re.M)
    spans = [(m.start(), body_end(text, m.start())) for m in pattern.finditer(text)]
    return [s for s in spans if s[1] is not None]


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


def definition_span(text, name, key=None):
    """(start, end) of the definition of `name` in a file's text: a function's first line to its
    closing brace, a global's (D_XXXXXXXX) to its `;`. A class's method or constructor, which the
    compiler names (layout/us/generated.tsv), is found as `Class::Method(` at a line's start.
    With a version key, the definition the version compiles (active(): the offsets are the text's)."""
    text = view(text, key)
    if DATA_NAME.match(symbols.canonical(name)) or OWN_DATA.match(symbols.canonical(name)):
        return data_span(text, name)
    name = symbols.canonical(name)      # the definition may be written by either name
    for m in definitions(text):
        if m.group(1) != name:
            continue
        end = body_end(text, m.start())
        if end is not None:
            return m.start(), end
    member = member_of(name)
    if member is not None:
        spans = member_spans(text, member)
        if len(spans) == 1:
            return spans[0]
        if len(spans) > 1:
            raise VersionSourceError("%s::%s (%s) has more than one definition" % (member + (name,)))
    raise VersionSourceError("no definition of %s" % name)


def version_layout(key):
    """({function: its address in the version}, {own function: the shared function just before it}).

    Both from layout/<key>/map.tsv: a function both versions have under its US name, one only the
    version has under its own name (func_eu_XXXXXXXX), with the closest function before it that both
    versions have."""
    if key in _LAYOUTS:
        return _LAYOUTS[key]
    rows = layout_tables.read_map(layout_tables.layout_dir(key) / "map.tsv")
    address, before, last = {}, {}, None
    for _name, a, _size, us_name, _us_addr, _how in sorted(rows, key=lambda r: r[1]):
        if us_name is not None:
            address[us_name] = a
            last = us_name
        else:
            own = "func_%s_%08X" % (key, a)
            address[own] = a
            before[own] = last
    _LAYOUTS[key] = address, before
    return _LAYOUTS[key]


_LAYOUTS = {}


def body_start(text, start):
    """The index of the `{` that opens the body of the definition starting at `start`."""
    i = start
    while i < len(text):
        j = skip(text, i)
        if j != i:
            i = j
            continue
        if text[i] == "{":
            return i
        i += 1
    raise VersionSourceError("no body after %r" % text[start:start + 40])


def lacked(text, own, key):
    """[(start, end, replacement)] for each function of the shared file the version does not have
    (no row of its map.tsv pairs it, and it defines none of its own in its place): a free function
    is left as its declaration, since the version's code may still call it by that name (the
    function the version has in its place, layout/<key>/names.tsv); a class's method or
    constructor, which its class declares, is left out."""
    address, _before = version_layout(key)
    us = layout_tables.read_functions(layout_tables.layout_dir(versions.primary()) / "functions.tsv")
    free = {m.start(): m.group(1) for m in definitions(text)}
    names = set(free.values())
    names |= {f for _file, _sym, f in layout_tables.read_generated(layout_tables.layout_dir(versions.primary()) / "generated.tsv")
              if member_of(f)}
    out = []
    for name in sorted(names):
        if name not in us or name in address or name in own:
            continue
        try:
            start, end = definition_span(text, name)
        except VersionSourceError:
            continue    # a class's method another file defines
        if free.get(start) == name:
            piece = text[start:body_start(text, start)].rstrip() + ";"
        else:
            piece = ""
        out.append((start, end, piece + "\n" * (text.count("\n", start, end) - piece.count("\n"))))
    return out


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


def unit_text(shared, definitions, key="eu", keep_data=False, lines_root=None, markers=False, remnants=(), text=None):
    """The version's unit for a shared file: the file with VERSION_<KEY> defined before it (VERSION_EU),
    which selects the version's code where the file writes it under that macro, and each function or
    global of `definitions` ({name: file}: the version's files of src/<key>/, the older form) defined
    by its file. The file is scanned as the version compiles it (active()), so a definition it replaces
    or places code after is the version's own, and the text keeps every conditional for the compiler.

    The version's code decides the order of its own definitions where it differs from the shared
    file's: a run of definitions the version replaces, with nothing else between them, holds them in
    the order of their addresses in the version, and a function only the version has (OWN_NAME), which
    replaces nothing, goes right after the shared function just before it in the version
    (layout/<key>/map.tsv; several there in address order), or at the end when that function is
    not in this file. GCC writes a function's literals in the order it compiles them, so the
    version's .rodata follows its code only if its unit does. (A file written for both versions puts
    each function where the version has it, and needs none of this.) A function of the shared file
    the version compiles and does not have is left out (lacked()).

    text: the text to build in place of the shared file's own (a candidate of a search tool, a
    worker's copy), built with the shared file's definitions and checks.

    lines_root: a directory the files lie in; when given, `#line` directives name each part's own
    file (relative to it) and line, so a compiler's messages point at the files (tools/modern_check.py).
    The units the builds compile have none.

    markers: keep the whole file's assembly markers (include/asm_func.h), for the matching build of
    the version, which includes the version's own assembly; and put a marker for each of
    `remnants` (func_eu_XXXXXXXX: the linker's leftovers only the version has) where a function only
    the version has goes, unless the file writes that marker in the version's code itself (under
    VERSION_<KEY>, where the version has it), which places it already.
    """
    def mark(path, line):
        return '#line %d "%s"\n' % (line, Path(path).relative_to(lines_root).as_posix()) if lines_root else ""

    text = "#define VERSION_%s 1\n" % key.upper() + mark(shared, 1) + (Path(shared).read_text() if text is None else text)
    # Every position is found in the version's view, whose offsets are the text's; the edits are
    # made to the text, conditionals and all.
    seen = view(text, key)
    if remnants:
        written = {name for _kind, name in MARKER.findall(seen)}
        remnants = [n for n in remnants if n not in written]
    # the line of the shared file a position of `text` is on, past the lines added before it
    added = 1 + bool(lines_root)
    address, before = version_layout(key)
    pieces = dict(definitions)
    pieces.update({n: "LINKER_REMNANT(%s);" % n for n in remnants})

    def read(source):
        return source if source in remnants_text else Path(source).read_text()
    remnants_text = {pieces[n] for n in remnants}
    own = sorted(n for n in pieces if OWN_NAME.match(n))
    spans = sorted((definition_span(seen, name), name) for name in definitions if name not in own)
    # each run of replaced functions with nothing between them gets its pieces in the version's order
    sources, run = {}, []
    for i, (span, name) in enumerate(spans + [((None, None), None)]):
        joined = run and name is not None and not DATA_NAME.match(name) \
            and only_comments(seen[spans[i - 1][0][1]:span[0]])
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
    # what the version does not have: left out, or left as a declaration
    edits += [(start, end, 0, piece, None) for start, end, piece in lacked(seen, definitions, key)]
    for name in own:
        try:
            at = definition_span(seen, before.get(name))[1] if before.get(name) else None
        except VersionSourceError:
            at = None       # the function before it is in another file
            marker = re.search(r"^(?:INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?)\(%s\);\n"
                               % before[name], seen, re.M) if markers else None
            if marker:
                at = marker.end() - 1   # or a marker of the version's unit
        if at is not None:
            edits.append((at, at, address.get(name, 0), pieces[name], False))
    for start, end, _addr, path, replaces in sorted(edits, key=lambda e: (e[0], e[2]), reverse=True):
        if replaces is None:
            text = text[:start] + path + text[end:]
            continue
        piece = read(path).rstrip() + "\n"
        if not replaces:
            piece = "\n\n" + mark(path, 1) + piece
            if lines_root:
                piece += mark(shared, text.count("\n", 0, end) + 1 - added)
        elif lines_root:
            piece = ("" if text[start - 1] == "\n" else "\n") + mark(path, 1) + piece \
                + mark(shared, text.count("\n", 0, end) + 1 - added)
        text = text[:start] + piece + text[end:]
    placed = {e[3] for e in edits if e[4] is False}
    for name in own:
        if pieces[name] not in placed:
            text = text.rstrip("\n") + "\n\n" + mark(pieces[name], 1) + read(pieces[name]).rstrip() + "\n"
    # A whole file includes US assembly (include/asm_func.h); the version's unit leaves it out, so
    # its C reaches those functions and data by name, at the version's addresses. A unit built to
    # check the version's data (keep_data) keeps the data it includes, which is part of the
    # sections it builds and is compared with the version's bytes like the C's own.
    if markers:
        return text
    kinds = "INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?"
    if not keep_data:
        kinds = "INCLUDE_(?:ASM|RODATA|DATA)|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?"
    # with line directives, a line left out stays as an empty line, so the lines after it keep their numbers
    return re.sub(r"^(?:%s)\(\w+\);\n" % kinds, "\n" if lines_root else "", text, flags=re.M)


def candidate_text(text, shared, key, funcs=()):
    """The version's unit of a candidate text of a shared file (a worker's copy, a near miss, a
    search tool's rewrite): unit_text with the candidate in the shared file's place and the
    shared file's definition files of src/<key>/, but those of `funcs`, which the candidate holds.
    The primary's unit is the text itself."""
    if key == versions.primary():
        return text
    own = {n: p for n, p in mine(shared, key).items() if n not in funcs}
    return unit_text(shared, own, key, text=text)


def data_overrides(key):
    """{global: its definition file} of the version's own data (D_XXXXXXXX.cpp)."""
    return {n: p for n, p in overrides(key).items() if DATA_NAME.match(n)}


def mine(shared, key):
    """{name: definition file} of the version's own definitions built in a shared file's unit."""
    shared = Path(shared).resolve()
    return {n: p for n, p in overrides(key).items() if version_of(p)[1] == shared}


# A global's address name, one only a version has among them (D_eu_00263710), or a readable one.
GLOBAL_NAME = re.compile(r"\b(?:D_(?:[a-z]+_)?[0-9A-F]{8}|g_[A-Za-z0-9]\w*)\b")


def own_inline(shared, key):
    """{name: shared file} of what a shared file writes for the version alone: each function or global
    the version compiles whose definition holds a line of a version conditional (the version's text,
    or the version's lines inside a shared body), by its address name. A class's method or
    constructor (layout/us/generated.tsv) counts when one of its definitions in the version's view
    does (its overloads are not told apart). A function the two versions compile from the same
    text, whatever their types make of it, is not one."""
    shared = Path(shared).resolve()
    text = shared.read_text()
    if "VERSION_" not in text:
        return {}
    seen, primary = active(text, key), active(text, versions.primary())
    lines = text.split("\n")
    marked = {i for i, (a, b, c) in enumerate(zip(lines, seen.split("\n"), primary.split("\n"))) if not a == b == c}

    def holds(span):
        first = text.count("\n", 0, span[0])
        return any(i in marked for i in range(first, first + text.count("\n", span[0], span[1]) + 1))
    out = {}
    for m in definitions(seen):
        try:
            if holds(definition_span(seen, m.group(1))):
                out[m.group(1)] = shared
        except VersionSourceError:
            continue
    for name, member in members().items():
        if name not in out and any(holds(span) for span in member_spans(seen, member)):
            out[name] = shared
    for name in {symbols.canonical(n) for i in marked for n in GLOBAL_NAME.findall(lines[i])}:
        if not (DATA_NAME.match(name) or OWN_DATA.match(name)):
            continue
        try:
            if holds(data_span(seen, name)):
                out[name] = shared
        except VersionSourceError:
            continue
    return out


def own_definitions(key):
    """{name: file} of everything the version defines for itself in the shared files' units: its own
    files of src/<key>/ (overrides()) and what the shared files write for it alone (own_inline())."""
    out = {}
    for shared in versions.sources():
        out.update(own_inline(shared, key))
    out.update(overrides(key))
    return out
