# SPDX-License-Identifier: CC0-1.0
"""A version's translation units: each shared file of src/ compiled with the version's macro
defined (docs/BUILDING.md, "The PAL version").

Every function has one C source for every version, its file in src/. Where a version's bytes
differ, the shared file says so under the version's macro, at the smallest unit that differs: a
type's fields in its header, a constant, a few lines of a body, or a whole definition
(`#ifdef VERSION_EU` / `#else` / `#endif`, the version's text first). A function or a global only
the version has is written at its place in the file under `#ifdef VERSION_EU`, one only the
primary has under `#ifndef VERSION_EU`. The version's unit for a file is the file itself, with
`#define VERSION_<KEY> 1` before it, built with the file's flags (unit_text); the tools read either
version's view of it with active(). Code and data only a version has are named with its key,
func_eu_XXXXXXXX and D_eu_XXXXXXXX.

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
# Each version's own files are in src/<version>/: the whole files only it links, under only/.
VERSIONS = ROOT / "src"
OWN_NAME = re.compile(r"^func_([a-z]+)_([0-9A-F]{8})$")  # a function only that version has: func_eu_001387C8
DATA_NAME = re.compile(r"^D_[0-9A-F]{8}$")  # a global both versions have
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


def only_text(path, key, markers=False, text=None):
    """The translation unit of a whole file only the version links: its text (or `text` in its
    place) with VERSION_<KEY> defined and its markers left out (as unit_text leaves them out: the
    version's assembly is not linked with the C), or kept (markers: the matching build's unit,
    which includes them)."""
    text = Path(path).read_text() if text is None else text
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
    """{function: its address in the version}, from layout/<key>/map.tsv: a function both versions
    have under its US name, one only the version has under its own name (func_eu_XXXXXXXX)."""
    if key not in _LAYOUTS:
        rows = layout_tables.read_map(layout_tables.layout_dir(key) / "map.tsv")
        _LAYOUTS[key] = {us_name if us_name is not None else "func_%s_%08X" % (key, a): a
                         for _name, a, _size, us_name, _us_addr, _how in rows}
    return _LAYOUTS[key]


_LAYOUTS = {}


def unit_text(shared, key="eu", keep_data=False, lines_root=None, markers=False, text=None):
    """The version's unit for a shared file: the file with VERSION_<KEY> defined before it (VERSION_EU),
    which selects the version's code where the file writes it under that macro. The text keeps every
    conditional for the compiler.

    text: the text to build in place of the shared file's own (a candidate of a search tool, a
    worker's copy).

    lines_root: a directory the file lies in; when given, a `#line` directive names the file
    (relative to it), so a compiler's messages point at its lines (tools/modern_check.py). The units
    the builds compile have none.

    markers: keep the whole file's assembly markers (include/asm_func.h), for the matching build of
    the version, which includes the version's own assembly (a linker's leftover only the version has
    is a marker the file writes under VERSION_<KEY>, where the version has it).
    """
    mark = '#line 1 "%s"\n' % Path(shared).relative_to(lines_root).as_posix() if lines_root else ""
    text = "#define VERSION_%s 1\n" % key.upper() + mark + (Path(shared).read_text() if text is None else text)
    # A whole file includes US assembly (include/asm_func.h); the version's unit leaves it out, so
    # its C reaches those functions and data by name, at the version's addresses. A unit built to
    # check the version's data (keep_data) keeps the data it includes, which is part of the
    # sections it builds and is compared with the version's bytes like the C's own.
    if markers:
        return text
    kinds = "INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?"
    if not keep_data:
        kinds = "INCLUDE_(?:ASM|RODATA|DATA)|ASM_FUNC|LINKER_REMNANT(?:_AFTER_INIT)?"
    # with a line directive, a line left out stays as an empty line, so the lines after it keep their numbers
    return re.sub(r"^(?:%s)\(\w+\);\n" % kinds, "\n" if lines_root else "", text, flags=re.M)


def candidate_text(text, shared, key):
    """The version's unit of a candidate text of a shared file (a worker's copy, a near miss, a
    search tool's rewrite): unit_text with the candidate in the shared file's place. The primary's
    unit is the text itself."""
    return text if key == versions.primary() else unit_text(shared, key, text=text)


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
    """{name: shared file} of everything the shared files write for the version alone (own_inline())."""
    out = {}
    for shared in versions.sources():
        out.update(own_inline(shared, key))
    return out
